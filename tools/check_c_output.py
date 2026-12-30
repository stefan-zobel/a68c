#!/usr/bin/env python3
"""Check that the C back end always generates the same C code.

  python tools/check_c_output.py tests/ga68/execute/*.a68 tests/c/*.a68

compiles every program twice, with different identity hash codes in the Java
virtual machine, and compares the C files, the messages and the exit statuses.
The digest of all results at the end must be the same on every computer.

The programs are named relative to the root of the repository, since the C
files contain the names of the source files.
"""

import argparse
import hashlib
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import run_jvm

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# The default is a random number per thread; 3 is a counter.  With these, maps
# with identity hash codes have different orders.
HASH_CODES = (5, 3)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--java", default=os.path.join(os.environ["JDK25"], "bin", "java") if "JDK25" in os.environ
                    else "java")
    ap.add_argument("--classpath", default=os.path.join(ROOT, "backend", "a68j-backend.jar"))
    ap.add_argument("--list", help="write the digest of every program to this file")
    ap.add_argument("-j", type=int, default=os.cpu_count())
    ap.add_argument("files", nargs="+")
    a = ap.parse_args()
    classpath = os.pathsep.join(os.path.abspath(p) for p in a.classpath.split(os.pathsep))

    def generate(source, out, hash_code):
        """The C code, the messages and the status for SOURCE."""
        p = subprocess.run([a.java, "-XX:TieredStopAtLevel=1", "-XX:+UseSerialGC",
                            "-XX:+UnlockExperimentalVMOptions", f"-XX:hashCode={hash_code}", "-cp", classpath,
                            "a68j.c.Compile"] + run_jvm.opts_for(os.path.join(ROOT, source))
                           + [source, "-o", out], capture_output=True, cwd=ROOT)
        code = b""
        if p.returncode == 0:
            with open(out, "rb") as f:
                code = f.read()
        return code, p.stderr.replace(b"\r\n", b"\n"), p.returncode

    with tempfile.TemporaryDirectory(prefix="a68c-") as work:
        def one(item):
            i, source = item
            results = [generate(source, os.path.join(work, f"{i}-{h}.c"), h) for h in HASH_CODES]
            digest = hashlib.sha256(repr(results[0]).encode()).hexdigest()
            return source, results[0][2], digest, all(r == results[0] for r in results)

        sources = sorted({os.path.relpath(os.path.abspath(f), ROOT).replace(os.sep, "/") for f in a.files})
        with ThreadPoolExecutor(a.j) as ex:
            results = list(ex.map(one, enumerate(sources)))

    different = [source for source, _, _, same in results if not same]
    for source in different:
        print(f"different    {source}")
    lines = "".join(f"{digest} {source}\n" for source, _, digest, _ in results)
    if a.list:
        with open(a.list, "w", encoding="utf-8", newline="\n") as f:
            f.write(lines)
    compiled = sum(status == 0 for _, status, _, _ in results)
    print(f"{len(results)} programs: {compiled} compiled, {len(different)} different")
    print(f"digest: {hashlib.sha256(lines.encode()).hexdigest()}")
    return 1 if different else 0


if __name__ == "__main__":
    sys.exit(main())
