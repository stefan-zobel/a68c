#!/usr/bin/env python3
"""Compare the compiler in C++ (compiler/, the program a68c) with the one in
Java: both must give the same output, the same messages and the same exit
status for every program.

  python tools/compare_compilers.py --a68c build-a68c/a68c --ref /tmp/ref \\
      --stage tokens tests/extra/*.a68

The stages are the token list (tokens), the syntax tree (syntax), the tree
after the semantic analysis (semantic) and the C code with the export data of
modules (c).  The results of the compiler in Java are kept in the directory
--ref, so that only the first run needs Java (--classpath); without it, the
programs that have no result there are only counted.  --variant upper compares the
programs in UPPER stropping as well, whatever they are written in: the
compilers must agree on the errors too.

The programs are named relative to the root of the repository, since the
outputs contain the names of the source files.  An argument @FILE stands for
the names in FILE.
"""

import argparse
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import modtest
import run_c
import run_jvm

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# The options that the dumps of the tokens and of the syntax tree know.
DUMP_OPTIONS = ("-fstropping=upper", "-fstropping=supper", "-std=algol68", "-std=gnu68", "-fbrackets")
JAVA_CLASS = {"tokens": "a68j.tools.TokenDump", "syntax": "a68j.tools.SyntaxDump", "semantic": "a68j.tools.SyntaxDump",
              "c": "a68j.c.Compile"}
DUMP_FLAG = {"tokens": "--dump-tokens", "syntax": "--dump-syntax", "semantic": "--dump-semantic"}


def options(f, stage, variant):
    """The options of the program F for the stage."""
    opts = run_c.options(f) if stage == "c" else run_jvm.opts_for(f)
    if stage != "c":
        opts = [o for o in opts if o in DUMP_OPTIONS or o.startswith("-I")]
    if stage in ("syntax", "semantic"):
        # The standard prelude: the export data ga68.m68.
        opts.append("-Lbackend/lib")
    if variant == "upper":
        opts = [o for o in opts if not o.startswith("-fstropping")] + ["-fstropping=upper"]
    elif variant == "strict":
        opts = [o for o in opts if not o.startswith("-std=")] + ["-std=algol68"]
    return opts


def run(command, stage, f):
    """The result of a compiler: the exit status, the output and the messages."""
    with tempfile.TemporaryDirectory() as tmp:
        if stage == "c":
            command = command + ["-o", os.path.join(tmp, "out.c"), "-d", tmp]
        try:
            p = subprocess.run(command, cwd=ROOT, capture_output=True, timeout=300)
            status, out, err = p.returncode, p.stdout, p.stderr
        except subprocess.TimeoutExpired:
            status, out, err = -1, b"", b"timeout"
        if stage == "c":
            for name in sorted(os.listdir(tmp)):
                with open(os.path.join(tmp, name), "rb") as x:
                    out += b"\n==== " + name.encode() + b"\n" + x.read()
    return {"status": status, "stdout": out.decode("latin-1").replace("\r\n", "\n"),
            "stderr": err.decode("latin-1").replace("\r\n", "\n")}


def reference(a, f, opts):
    """The result of the compiler in Java for the program F, from the directory --ref if it is there."""
    key = hashlib.sha256(" ".join([a.stage, f] + opts).encode()).hexdigest()[:24]
    path = os.path.join(a.ref, a.stage, key + ".json")
    if os.path.exists(path):
        with open(path, encoding="utf-8") as x:
            return json.load(x)
    if not a.classpath:
        return None
    extra = ["-semantic"] if a.stage == "semantic" else []
    r = run([a.java, "-Xss512m", "-cp", a.classpath, JAVA_CLASS[a.stage]] + extra + opts + [f], a.stage, f)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path + ".tmp", "w", encoding="utf-8") as x:
        json.dump(r, x)
    os.replace(path + ".tmp", path)
    return r


def first_difference(a, b):
    x, y = a.splitlines(), b.splitlines()
    for i in range(max(len(x), len(y))):
        s, t = (v[i][:150] if i < len(v) else "<end>" for v in (x, y))
        if s != t:
            return f"line {i + 1}:\n      java: {s}\n      a68c: {t}"
    return "line ends differ"


def compare(a, f):
    opts = options(f, a.stage, a.variant)
    want = reference(a, f, opts)
    if want is None:
        return f, "missing"
    if a.reference_only:
        return f, None
    flag = [DUMP_FLAG[a.stage]] if a.stage != "c" else []
    got = run([a.a68c] + flag + opts + [f], a.stage, f)
    if "Exception in thread" in want["stderr"] or "\tat a68j." in want["stderr"]:
        return f, "java-crash" if got["status"] != 0 else "java-crash, but a68c gives status 0"
    for part in ("status", "stdout", "stderr"):
        if want[part] != got[part]:
            if part == "status":
                return f, f"status {got['status']}, java {want['status']}: " + got["stderr"][:300]
            return f, part + " " + first_difference(want[part], got[part])
    return f, ""


def relative(f):
    """The program F as named from the root of the repository, if it is on the same drive."""
    try:
        return os.path.relpath(os.path.abspath(f), ROOT).replace(os.sep, "/")
    except ValueError:
        return os.path.abspath(f).replace(os.sep, "/")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--a68c", help="the compiler in C++ (default: as in run_c.py)")
    ap.add_argument("--java", default="java")
    ap.add_argument("--classpath", help="the jars of the compiler in Java, needed for results that --ref lacks")
    ap.add_argument("--ref", required=True, help="the directory with the results of the compiler in Java")
    ap.add_argument("--stage", choices=sorted(JAVA_CLASS), default="c")
    ap.add_argument("--variant", choices=("", "upper", "strict"), default="")
    ap.add_argument("--reference-only", action="store_true", help="only record the results of the compiler in Java")
    ap.add_argument("-j", type=int, default=os.cpu_count() or 1)
    ap.add_argument("-v", action="store_true", help="show every difference, not only the first ten")
    ap.add_argument("files", nargs="+")
    a = ap.parse_args()
    if not a.reference_only:
        a.a68c = run_c.find_a68c(a.a68c)
    a.ref = os.path.join(os.path.abspath(a.ref), a.variant or "default")
    names = []
    for f in a.files:
        if f.startswith("@"):
            with open(f[1:], encoding="utf-8") as x:
                names += [n for n in x.read().splitlines() if n]
        else:
            names.append(f)
    # What only the compiler in C++ has is left out.
    only = [f for f in names if os.path.basename(f) in run_c.NOT_IN_JAVA]
    files = [relative(f) for f in names if f not in only]
    same, crashes, missing, different = 0, [], [], []
    with ThreadPoolExecutor(a.j) as pool:
        for f, result in pool.map(lambda f: compare(a, f), files):
            if result is None or result == "":
                same += 1
            elif result == "java-crash":
                crashes.append(f)
            elif result == "missing":
                missing.append(f)
            else:
                different.append((f, result))
    for f, result in different if a.v else different[:10]:
        print(f"DIFFERENT {f}: {result}")
    if crashes:
        print(f"{len(crashes)} programs end the compiler in Java with an exception: " + " ".join(crashes[:5]))
    if missing:
        print(f"{len(missing)} programs have no result of the compiler in Java (give --classpath): "
              + " ".join(missing[:5]))
    if only:
        print(f"{len(only)} programs are left out, the compiler in Java does not have what they use")
    print(f"{same} of {len(files)} the same, {len(different)} different")
    sys.exit(1 if different else 0)


if __name__ == "__main__":
    main()
