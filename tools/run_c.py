#!/usr/bin/env python3
"""Compile Algol 68 programs with a68c, run them, and
compare the results with those of native ga68, as run_jvm.py does for the JVM
back end.  Programs without a native result are compared with the file
NAME.out next to them, the output of the JVM back end (tests/c).  A file
NAME.in next to a program is its standard input, and a file NAME.c has the C
functions that it uses (nest C).  The modules that a program needs are compiled
too: those in backend/lib and those named in its { dg-modules } mark.

First build the compiler (compiler/CMakeLists.txt) and the runtime
(runtime/CMakeLists.txt).  Then, for example:

  tools/run_c.py --build build --native tests/ga68/expected -j4 tests/ga68/execute/*.a68
  tools/run_c.py --build build --run examples/binary-trees.a68

The compiler is the program given with --a68c, else the one that the environment
variable A68C names, else the one in the directory build-a68c, else a68c in the
search path.  --java-compiler uses the compiler in Java (backend/build.sh), the
class a68j.c.Compile, instead.

--gc gives the settings of the garbage collector (the environment variable
A68_GC of a compiled program), such as heap-size-policy=fixed,heap-size=2000000.
A small heap makes many collections, which finds objects that the collector
does not see.  Programs with constructs that the back end does not support yet
are counted, but are not failures.
"""

import argparse
import collections
import glob
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor

import modtest
import run_jvm

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# These use what only the compiler in C++ has: structures and rows in formal holes for C.
NOT_IN_JAVA = ("nest-c-structs.a68", "nest-c-rows.a68", "nest-c-row-names.a68", "nest-c-callbacks.a68")


def accept_rounding(f, out, platform=sys.platform):
    """The output OUT of the program F without differences that are no errors.

    The program compares ARG with constants for equality; atan of the C
    library of macOS rounds the last bit of some results in another way."""
    if platform == "darwin" and os.path.basename(f) == "word-compl-1.a68":
        return re.sub(r"(?m)^ARG [<>]$", "ARG =", out)
    return out


def first_difference(expected, actual):
    """The first line that differs, for the report."""
    a, b = expected.splitlines(), actual.splitlines()
    for i in range(max(len(a), len(b))):
        x, y = (s[i][:80] if i < len(s) else "the end" for s in (a, b))
        if x != y:
            return [f"line {i + 1}: {y}, expected {x}"]
    return []


def expected(text):
    """The result in the file NAME.out next to a program.  Those of tests/java have the
    messages after the output, and the exit status in the last line."""
    m = re.search(r"^exit (\d+)\r?\n\Z", text, re.M)
    if not m:
        return {"compile": 0, "exit": 0, "stdout": text}
    return {"compile": 0, "exit": int(m.group(1)), "stdout": text[:m.start()].replace("\r\n", "\n"), "messages": True}


def messages(f, err):
    """The messages ERR of the program F, with the name of its file as in the results."""
    name = os.path.relpath(f, ROOT).replace(os.sep, "/")
    return "".join(line.replace(f, name) + "\n" for line in err.splitlines() if not line.startswith("DEBUG"))


OPTIONS = ("-fassert", "-fformats", "-fgenie", "-fno-assert", "-fstropping=upper")


def options(f):
    """The options of the program F: those of { dg-options } or of { a68j-options }."""
    with open(f, encoding="latin-1") as x:
        m = re.match(r"[{#] a68j-options: (.*) [}#]", x.readline())
    own = [o for o in m.group(1).split() if o in OPTIONS] if m else []
    return run_jvm.opts_for(f) + own


class Failure(Exception):
    """A module cannot be compiled: the status and the reason."""


def frontend_failure(what, p):
    status, reason = run_jvm.classify({}, p.returncode, "", p.stderr.decode("latin-1"))
    return Failure(status, what + reason)


def find_a68c(path=None):
    """The compiler: PATH, or else the place where it is by default."""
    def program(name):
        return next((p for p in (name, name + ".exe") if os.path.isfile(p)), None)

    path = path or os.environ.get("A68C")
    if path:
        found = program(os.path.abspath(path))
        if not found:
            sys.exit(f"there is no compiler {path}")
        return found
    build = os.path.join(ROOT, "build-a68c")
    found = (program(os.path.join(build, "a68c")) or program(os.path.join(build, "Release", "a68c"))
             or shutil.which("a68c"))
    if not found:
        sys.exit("the compiler a68c is not in build-a68c; build it (see README.md) or give --a68c")
    return os.path.abspath(found)


def add_compiler_options(ap):
    """The options that select the compiler."""
    ap.add_argument("--a68c", help="the compiler (default: $A68C, else build-a68c/a68c, else a68c in the search path)")
    ap.add_argument("--java-compiler", action="store_true", help="use the compiler in Java instead")
    ap.add_argument("--java", help="the command java for --java-compiler (default: $JDK25/bin/java, else java)")
    ap.add_argument("--classpath", help="the compiler in Java (default: backend/a68j-backend.jar)")


def check_compiler_options(ap, a):
    """Complete the options of add_compiler_options."""
    if a.java_compiler:
        if a.a68c:
            ap.error("--a68c and --java-compiler exclude each other")
        a.java = a.java or (os.path.join(os.environ["JDK25"], "bin", "java") if "JDK25" in os.environ else "java")
        a.classpath = a.classpath or os.path.join(ROOT, "backend", "a68j-backend.jar")
        # The compiler also runs in other directories.
        a.classpath = os.pathsep.join(os.path.abspath(p) for p in a.classpath.split(os.pathsep))
    else:
        if a.java or a.classpath:
            ap.error("--java and --classpath need --java-compiler")
        a.a68c = find_a68c(a.a68c)


class Compiler:
    """The compiler, the C compiler and the linker.  A has the compiler in
    a68c, or that in Java in java and classpath, and the directory build."""

    def __init__(self, a):
        self.work, self.modules, self.lock = None, {}, threading.RLock()
        self.a68c, self.java, self.classes, self.build = a.a68c, a.java, a.classpath, os.path.abspath(a.build)
        with open(os.path.join(self.build, "config.json"), encoding="utf-8") as f:
            self.config = json.load(f)
        # The runtime must come before the collector that it uses.
        self.libs = []
        for name in ("a68rt", "a68gc"):
            found = [p for pat in (f"lib{name}.a", f"{name}.lib", f"*/{name}.lib")
                     for p in glob.glob(os.path.join(glob.escape(self.build), pat))]
            if not found:
                sys.exit(f"the library {name} is not in {self.build}")
            self.libs.append(found[0])
        self.msvc = self.libs[0].endswith(".lib")
        self.compiler = self.config["compiler"]
        if sys.platform == "darwin" and "SDKROOT" not in os.environ:
            # CMake may name the compiler itself, which does not look for the
            # headers of the system as the command cc does.
            p = subprocess.run(["xcrun", "--show-sdk-path"], capture_output=True, text=True, check=True)
            os.environ["SDKROOT"] = p.stdout.strip()
        if self.msvc:
            # The driver with the options of GCC rather than those of cl.
            self.compiler = self.compiler.replace("clang-cl", "clang")

    def to_c(self, src, out, opts, cwd=None):
        if self.a68c:
            return subprocess.run([self.a68c] + opts + [src, "-o", out], capture_output=True, cwd=cwd)
        return subprocess.run([self.java, "-XX:TieredStopAtLevel=1", "-XX:+UseSerialGC", "-cp", self.classes,
                               "a68j.c.Compile"] + opts + [src, "-o", out], capture_output=True, cwd=cwd)

    def options(self, opt):
        # -ffp-contract=off: no fused multiply-add, which only some processors
        # have by default and which changes results.
        return ([self.compiler, "-std=gnu17", opt, "-w", "-ffp-contract=off", "-fno-strict-aliasing"]
                + (["-fms-runtime-lib=" + self.msvc_runtime()] if self.msvc else [])
                + ["-I" + d for d in self.config["include"]])

    def msvc_runtime(self):
        """The C library of the runtime."""
        return "dll_dbg" if os.path.basename(os.path.dirname(self.libs[0])) == "Debug" else "dll"

    @staticmethod
    def used(c):
        """The modules that the C file C uses."""
        with open(c, encoding="latin-1") as f:
            return re.findall(r"^/\* Uses the module (\w+)\. \*/$", f.read(4096), re.M)

    def objects(self, c, opt, own):
        """The object files of the modules that the C file C uses, and of those that they use."""
        found = {}
        for name in self.used(c):
            for obj in own[name] if name in own else self.module(name, opt):
                found[obj] = True
        return list(found)

    def object(self, c, opt, name):
        obj = c[:-2] + ".o"
        p = subprocess.run(self.options(opt) + ["-c", c, "-o", obj], capture_output=True)
        if p.returncode:
            raise Failure("crash", f"C compiler, module {name}: " + p.stderr.decode("utf-8", "replace").strip()[:600])
        return obj

    def module(self, name, opt):
        """The object files for the bundled module NAME, which is compiled when a program first needs it."""
        with self.lock:
            if name not in self.modules:
                try:
                    c = os.path.join(self.work, "module-" + name.lower() + ".c")
                    opts = ["-fbuilding-libga68"] if name == "STANDARD" else []
                    p = self.to_c("lib/" + name.lower() + ".a68", c, opts, os.path.join(ROOT, "backend"))
                    if p.returncode:
                        raise frontend_failure("", p)
                    self.modules[name] = [self.object(c, opt, name)] + self.objects(c, opt, {})
                except Failure as e:
                    self.modules[name] = e
            if isinstance(self.modules[name], Failure):
                raise self.modules[name]
            return self.modules[name]

    def own_modules(self, f, opt):
        """The modules that the program F brings along ({ dg-modules }): the
        directory with their export data, and the object files by name."""
        names = [m for m in modtest.modules_for(f) if m not in modtest.BUNDLED]
        if not names:
            return None, {}
        path = os.path.join(self.work, os.path.splitext(os.path.basename(f))[0] + ".modules")
        os.makedirs(path, exist_ok=True)
        own = {}
        for m in names:
            src = modtest.module_source(f, m)
            opts = ["-I" + path] + run_jvm.opts_for(src)
            c = os.path.join(path, m + ".c")
            p = self.to_c(src, c, opts + ["-d", path])
            if p.returncode:
                raise frontend_failure(m + ": ", p)
            with open(c, encoding="latin-1") as x:
                name = re.search(r"^void a68m_(\w+)_prelude\(a68_mut \*mut\) \{", x.read(), re.M).group(1)
            own[name] = [self.object(c, opt, name)] + self.objects(c, opt, own)
        return path, own

    def to_exe(self, src, out, opt, own, foreign=()):
        """Compile and link the C file SRC with the C files and the options of the linker in FOREIGN."""
        foreign = list(foreign)
        cmd = self.options(opt) + [src] + foreign + self.objects(src, opt, own) + self.libs + ["-o", out]
        if self.msvc:
            # The linker does not look for the main function in a library
            # unless it knows the subsystem.
            cmd += ["-Xlinker", "/nodefaultlib:libcmt", "-Xlinker", "/subsystem:console"]
        else:
            cmd += ["-lpthread", "-lm"] + (["-static"] if os.name == "nt" else [])
        return subprocess.run(cmd, capture_output=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", required=True, help="the build directory of the runtime")
    add_compiler_options(ap)
    ap.add_argument("--native", default=os.path.join(ROOT, "tests", "ga68", "expected"))
    ap.add_argument("--run", action="store_true", help="run one program and show its output")
    ap.add_argument("--gc", action="append", default=[], help="run with these settings; can be repeated")
    ap.add_argument("--default-opts", default="", help="options for programs without a dg-options line")
    ap.add_argument("--repeat", type=int, default=1, help="run every program that often with each setting")
    ap.add_argument("-O", dest="opt", default="2", help="the optimization level of the C compiler")
    ap.add_argument("--keep", help="keep the C files and the programs in this directory")
    ap.add_argument("--link", action="append", default=[],
                    help="a C file, a library or an option for the C compiler; can be repeated")
    ap.add_argument("--timeout", type=float, default=60)
    ap.add_argument("-j", type=int, default=os.cpu_count())
    ap.add_argument("-v", action="store_true", help="print the unsupported programs too")
    ap.add_argument("files", nargs="+")
    a = ap.parse_args()
    check_compiler_options(ap, a)
    run_jvm.DEFAULT_OPTS[:] = a.default_opts.split()
    compiler = Compiler(a)
    tmp = None if a.keep else tempfile.TemporaryDirectory(prefix="a68c-")
    work = a.keep or tmp.name
    os.makedirs(work, exist_ok=True)
    compiler.work = os.path.abspath(work)

    rejected = {}  # the exit status and the messages of the compiler

    def build(f):
        """The program made from F, or (None, status, reason)."""
        name = os.path.splitext(os.path.basename(f))[0]
        c, exe = os.path.join(work, name + ".c"), os.path.join(work, name + ".exe")
        try:
            path, own = compiler.own_modules(f, "-O" + a.opt)
            p = compiler.to_c(f, c, (["-I" + path] if path else []) + modtest.module_map_opts(f) + options(f))
            if p.returncode:
                rejected[f] = p.returncode, p.stderr.decode("latin-1")
                raise frontend_failure("", p)
            source = os.path.splitext(f)[0] + ".c"
            p = compiler.to_exe(c, exe, "-O" + a.opt, own, ([source] if os.path.exists(source) else []) + a.link)
        except Failure as e:
            return None, *e.args
        if p.returncode:
            return None, "crash", "C compiler: " + p.stderr.decode("utf-8", "replace").strip()[:600]
        return exe, "", ""

    def execute(f, exe, gc, **kw):
        env = dict(os.environ)
        if gc:
            env["A68_GC"] = gc
        # The home directory and the name of the program as in the native run.
        env["HOME"] = "/home/test"
        if sys.platform == "win32":
            env["TMPDIR"] = work  # there is no /tmp
        # These use the directory tests/java/demo.
        java = os.path.dirname(f) == os.path.join(ROOT, "tests", "java")
        cwd = ROOT if java or os.path.basename(f) == "genie-files.a68" else work
        source = os.path.splitext(f)[0] + ".in"
        with open(source if os.path.exists(source) else os.devnull, "rb") as stdin:
            return subprocess.run([os.path.basename(exe)], executable=os.path.abspath(exe), env=env, stdin=stdin,
                                  timeout=a.timeout, cwd=cwd, **kw)

    if a.run:
        exe, status, reason = build(os.path.abspath(a.files[0]))
        if not exe:
            print(status, reason, file=sys.stderr)
            return 1
        return execute(os.path.abspath(a.files[0]), exe, a.gc[0] if a.gc else None).returncode

    def one(f):
        f = os.path.abspath(f)
        try:
            name = os.path.splitext(os.path.basename(f))[0] + ".json"
            # The right result where that of ga68 is wrong (tests/extra/fixed).
            fixed = os.path.join(os.path.dirname(os.path.abspath(a.native)), "fixed", name)
            with open(fixed if os.path.exists(fixed) else os.path.join(a.native, name)) as x:
                native = json.load(x)
        except FileNotFoundError:
            # The programs in tests/c: the output of the JVM back end.
            try:
                with open(os.path.splitext(f)[0] + ".out", encoding="latin-1", newline="") as x:
                    native = expected(x.read())
            except FileNotFoundError:
                return None
        if native.get("compile") != 0 or native.get("exit") == "timeout" or native.get("nondeterministic"):
            return None
        if sys.platform == "win32" and os.path.basename(f) in run_jvm.NOT_ON_WINDOWS:
            return f, "skipped", "not on Windows"
        if compiler.java and os.path.basename(f) in NOT_IN_JAVA:
            return f, "skipped", "not with the compiler in Java"
        exe, status, reason = build(f)
        if native.get("messages") and f in rejected:
            rc, err = rejected[f]
            status, reason = run_jvm.classify(native, rc, messages(f, err), "")
        failed = 0
        for gc in [gc for gc in a.gc or [None] for _ in range(a.repeat)] if exe else []:
            try:
                p = execute(f, exe, gc, capture_output=True)
                rc, out, err = p.returncode, p.stdout.decode("latin-1"), p.stderr.decode("latin-1")
                if native.get("messages"):
                    out += messages(f, err)
                out = accept_rounding(f, out)
            except subprocess.TimeoutExpired:
                rc, out, err = "timeout", "", ""
            now, why = run_jvm.classify(native, rc, out, err, os.path.dirname(f))
            if now not in ("pass", "approx"):
                failed += 1
                if failed == 1:
                    # The messages of the collector with assertions are left out.
                    lines = [x for x in err.splitlines() if not x.startswith("DEBUG")]
                    if rc != "timeout":
                        lines += first_difference(native.get("stdout", ""), out)
                    status, reason = now, " | ".join([why + (f" [{gc}]" if gc else "")] + lines[-4:])[:600]
            elif not failed:
                status, reason = now, why
        if failed and a.repeat > 1:
            reason = f"{failed} of {a.repeat * len(a.gc or [None])} runs: {reason}"
        return f, status, reason

    with ThreadPoolExecutor(a.j) as ex:
        results = [r for r in ex.map(one, a.files) if r]
    counts = collections.Counter(status for _, status, _ in results)
    print(f"{len(results)} programs: " + ", ".join(f"{n} {s}" for s, n in counts.most_common()))
    good = ("pass", "approx", "unsupported", "skipped")
    for f, status, reason in results:
        if status not in good or a.v and status == "unsupported":
            print(f"{status:12s} {os.path.basename(f)}: {reason}")
    missing = collections.Counter(reason for _, s, reason in results if s == "unsupported")
    for what, n in missing.most_common(25):
        print(f"  {n:4d}  {what}")
    return 0 if all(s in good for _, s, _ in results) else 1


if __name__ == "__main__":
    sys.exit(main())
