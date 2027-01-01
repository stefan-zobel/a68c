#!/usr/bin/env python3
"""The tests of parallel clauses (tests/par) with the C back end, as
par_tests.sh for the JVM back end: every program is run several times with
-fpar-threads and compared with NAME.out, and once without the option and
compared with NAME.ga68, the output and messages of ga68, which has no
semaphores.

  tools/par_c_tests.py --build build [--gc SETTINGS] [--repeat 20]
"""

import argparse
import glob
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import run_c

ROOT = run_c.ROOT


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", required=True, help="the build directory of the runtime")
    ap.add_argument("--java", default=os.path.join(os.environ["JDK25"], "bin", "java") if "JDK25" in os.environ
                    else "java")
    ap.add_argument("--classpath", default=os.path.join(ROOT, "backend", "a68j-backend.jar"))
    ap.add_argument("--a68c", help="the compiler in C++ (compiler/), used instead of the one in Java")
    ap.add_argument("--gc", action="append", default=[], help="run with these settings; can be repeated")
    ap.add_argument("--repeat", type=int, default=20)
    ap.add_argument("--timeout", type=float, default=60)
    ap.add_argument("-j", type=int, default=os.cpu_count())
    a = ap.parse_args()
    a.classpath = os.pathsep.join(os.path.abspath(p) for p in a.classpath.split(os.pathsep))
    compiler = run_c.Compiler(a)

    def text(p):
        """What the shell script compares: the output and the status."""
        out = (p.stdout + p.stderr).decode("latin-1").replace("\r\n", "\n")
        lines = [x for x in out.splitlines() if not x.startswith(("Picked up", "compilation terminated", "DEBUG"))]
        return "\n".join(lines + [f"exit {p.returncode}"])

    def expected(name):
        with open(os.path.join(ROOT, name), encoding="latin-1") as f:
            return f.read().replace("  jemarch has been lazy", "").rstrip("\n")

    def one(job):
        """The failure of a program with or without threads, or None."""
        src, threads = job
        name = os.path.splitext(src)[0]
        base = os.path.join(work, os.path.basename(name) + ("-threads" if threads else ""))
        want = expected(name + (".out" if threads else ".ga68"))
        # The messages have the name of the file as it is given here.
        p = compiler.to_c(src, base + ".c", ["-fpar-threads"] if threads else [], ROOT)
        runs = 1
        if p.returncode == 0:
            p = compiler.to_exe(base + ".c", base + ".exe", "-O2", {})
            if p.returncode:
                return "C compiler: " + p.stderr.decode("utf-8", "replace")[:600]
            runs = a.repeat if threads else 1
        for gc in a.gc or [None]:
            env = dict(os.environ, **({"A68_GC": gc} if gc else {}))
            for i in range(runs):
                if os.path.exists(base + ".exe"):
                    try:
                        p = subprocess.run([base + ".exe"], capture_output=True, env=env, timeout=a.timeout)
                    except subprocess.TimeoutExpired:
                        return f"run {i + 1}: timeout"
                if text(p) != want:
                    return f"run {i + 1}: " + " | ".join(text(p).splitlines()[-5:])[:600]
        return None

    with tempfile.TemporaryDirectory(prefix="a68c-") as work:
        compiler.work = work
        sources = sorted(os.path.relpath(f, ROOT).replace(os.sep, "/")
                         for f in glob.glob(os.path.join(glob.escape(ROOT), "tests", "par", "*.a68")))
        jobs = [(f, threads) for f in sources for threads in (True, False)]
        with ThreadPoolExecutor(a.j) as ex:
            results = list(ex.map(one, jobs))
    failed = 0
    for (f, threads), failure in zip(jobs, results):
        if failure:
            failed += 1
            print(f"FAIL {f} ({'-fpar-threads' if threads else 'without option'}), {failure}")
    print(f"par tests: {len(jobs) - failed} passed, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
