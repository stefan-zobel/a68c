#!/usr/bin/env python3
"""Compile Algol 68 programs with the C back end (a68j.c.Compile), run them, and
compare the results with those of native ga68, as run_jvm.py does for the JVM
back end.  Programs without a native result are compared with the file
NAME.out next to them, the output of the JVM back end (tests/c).

First build the compiler (backend/build.sh) and the runtime (see
runtime/CMakeLists.txt).  Then, for example:

  tools/run_c.py --build build --native tests/ga68/expected -j4 tests/ga68/execute/*.a68
  tools/run_c.py --build build --run examples/binary-trees.a68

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
import subprocess
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor

import run_jvm

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


class Compiler:
    def __init__(self, a):
        self.work, self.modules, self.lock = None, set(), threading.Lock()
        self.java, self.classes, self.build = a.java, a.classpath, os.path.abspath(a.build)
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

    def module(self, name, opt):
        """The object file of the module NAME, which is compiled when a program first needs it."""
        with self.lock:
            obj = os.path.join(self.work, "module-" + name.lower() + ".o")
            if name not in self.modules:
                c = obj[:-2] + ".c"
                opts = ["-fbuilding-libga68"] if name == "STANDARD" else []
                p = self.to_c("lib/" + name.lower() + ".a68", c, opts, os.path.join(ROOT, "backend"))
                if p.returncode == 0:
                    p = subprocess.run(self.options(opt) + ["-c", c, "-o", obj], capture_output=True)
                if p.returncode:
                    sys.exit(f"cannot compile the module {name}:\n" + p.stderr.decode("utf-8", "replace")[:3000])
                self.modules.add(name)
            return obj

    def to_exe(self, src, out, opt="-O2"):
        with open(src, encoding="latin-1") as f:
            modules = re.findall(r"^/\* Uses the module (\w+)\. \*/$", f.read(4096), re.M)
        cmd = self.options(opt) + [src] + [self.module(m, opt) for m in modules] + self.libs + ["-o", out]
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
    ap.add_argument("--java", default=os.path.join(os.environ["JDK25"], "bin", "java") if "JDK25" in os.environ
                    else "java")
    ap.add_argument("--classpath", default=os.path.join(ROOT, "backend", "a68j-backend.jar"))
    ap.add_argument("--native", default=os.path.join(ROOT, "tests", "ga68", "expected"))
    ap.add_argument("--run", action="store_true", help="run one program and show its output")
    ap.add_argument("--gc", action="append", default=[], help="run with these settings; can be repeated")
    ap.add_argument("--default-opts", default="", help="options for programs without a dg-options line")
    ap.add_argument("--repeat", type=int, default=1, help="run every program that often with each setting")
    ap.add_argument("-O", dest="opt", default="2", help="the optimization level of the C compiler")
    ap.add_argument("--keep", help="keep the C files and the programs in this directory")
    ap.add_argument("--timeout", type=float, default=60)
    ap.add_argument("-j", type=int, default=os.cpu_count())
    ap.add_argument("-v", action="store_true", help="print the unsupported programs too")
    ap.add_argument("files", nargs="+")
    a = ap.parse_args()
    run_jvm.DEFAULT_OPTS[:] = a.default_opts.split()
    compiler = Compiler(a)
    tmp = None if a.keep else tempfile.TemporaryDirectory(prefix="a68c-")
    work = a.keep or tmp.name
    os.makedirs(work, exist_ok=True)
    compiler.work = os.path.abspath(work)

    def build(f):
        """The program made from F, or (None, status, reason)."""
        name = os.path.splitext(os.path.basename(f))[0]
        c, exe = os.path.join(work, name + ".c"), os.path.join(work, name + ".exe")
        p = compiler.to_c(f, c, run_jvm.opts_for(f))
        if p.returncode:
            status, reason = run_jvm.classify({}, p.returncode, "", p.stderr.decode("latin-1"))
            return None, status, reason
        p = compiler.to_exe(c, exe, "-O" + a.opt)
        if p.returncode:
            return None, "crash", "C compiler: " + p.stderr.decode("utf-8", "replace").strip()[:600]
        return exe, "", ""

    def execute(exe, gc, **kw):
        env = dict(os.environ)
        if gc:
            env["A68_GC"] = gc
        # The home directory and the name of the program as in the native run.
        env["HOME"] = "/home/test"
        if sys.platform == "win32":
            env["TMPDIR"] = work  # there is no /tmp
        return subprocess.run([os.path.basename(exe)], executable=exe, env=env, stdin=subprocess.DEVNULL,
                              timeout=a.timeout, cwd=work, **kw)

    if a.run:
        exe, status, reason = build(os.path.abspath(a.files[0]))
        if not exe:
            print(status, reason, file=sys.stderr)
            return 1
        return execute(exe, a.gc[0] if a.gc else None).returncode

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
                    native = {"compile": 0, "exit": 0, "stdout": x.read()}
            except FileNotFoundError:
                return None
        if native.get("compile") != 0 or native.get("exit") == "timeout" or native.get("nondeterministic"):
            return None
        exe, status, reason = build(f)
        failed = 0
        for gc in [gc for gc in a.gc or [None] for _ in range(a.repeat)] if exe else []:
            try:
                p = execute(exe, gc, capture_output=True)
                rc, out, err = p.returncode, p.stdout.decode("latin-1"), p.stderr.decode("latin-1")
            except subprocess.TimeoutExpired:
                rc, out, err = "timeout", "", ""
            now, why = run_jvm.classify(native, rc, out, err, os.path.dirname(f))
            if now not in ("pass", "approx"):
                failed += 1
                if failed == 1:
                    # The messages of the collector with assertions are left out.
                    lines = [x for x in err.splitlines() if not x.startswith("DEBUG")]
                    status, reason = now, " | ".join([why + (f" [{gc}]" if gc else "")] + lines[-3:])[:600]
            elif not failed:
                status, reason = now, why
        if failed and a.repeat > 1:
            reason = f"{failed} of {a.repeat * len(a.gc or [None])} runs: {reason}"
        return f, status, reason

    with ThreadPoolExecutor(a.j) as ex:
        results = [r for r in ex.map(one, a.files) if r]
    counts = collections.Counter(status for _, status, _ in results)
    print(f"{len(results)} programs: " + ", ".join(f"{n} {s}" for s, n in counts.most_common()))
    good = ("pass", "approx", "unsupported")
    for f, status, reason in results:
        if status not in good or a.v and status == "unsupported":
            print(f"{status:12s} {os.path.basename(f)}: {reason}")
    missing = collections.Counter(reason for _, s, reason in results if s == "unsupported")
    for what, n in missing.most_common(25):
        print(f"  {n:4d}  {what}")
    return 0 if all(s in good for _, s, _ in results) else 1


if __name__ == "__main__":
    sys.exit(main())
