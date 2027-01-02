#!/usr/bin/env python3
"""Test the command a68c as users call it: it makes programs and object files,
passes C files and libraries on to the C compiler, and reports wrong uses.
The other runners call the C compiler themselves; only this one tests that
a68c does.

  tools/command_tests.py [--a68c PROGRAM] [-j N]

The compiler is found as by tools/run_c.py.  Every test has its own directory,
whose name has a space.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import run_c

ROOT = run_c.ROOT
EXE = ".exe" if os.name == "nt" else ""
HELLO = 'begin puts ("Hello\'n") end\n'
MODULE = """module Counter =
def
   int count := 0;
   pub proc next = int: count +:= 1;
   skip
fed
"""
USER = """access Counter
begin next; puts (whole (next, 0) + "'n") end
"""
LIST = """begin
   mode List = struct (int item, ref List next);
   ref List list := nil;
   for i to 100000 do list := heap List := (i, list) od;
   long int sum := long 0;
   while ref List (list) :/=: ref List (nil)
   do sum +:= LENG item of list; list := next of list od;
   puts (whole (sum, 0) + "'n")
end
"""
NEST = """begin
   proc (int) int twice = nest C "twice";
   puts (whole (twice (21), 0) + "'n")
end
"""
WAITS = """#include <a68c.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
static void nap(void) { Sleep(1); }
#else
#include <time.h>
static void nap(void) { nanosleep(&(struct timespec){0, 1000000}, 0); }
#endif
static atomic_int released;
static void poll(void *data) { while (atomic_load(&released) < *(int *)data) nap(); }
void release(void) { atomic_fetch_add(&released, 1); }
/* Wait for N releases, and then add the characters to *SUM. */
void await(int n, int *sum, uint32_t *s, size_t length, size_t stride) {
  a68_wait(poll, &n);
  for (size_t i = 0; i < length; i++) *sum += (int)*(uint32_t *)((char *)s + i * stride);
}
static void call(void *data) { (*(void (**)(void))data)(); }
void wrong(void (*f)(void)) { a68_wait(call, &f); }
static void again(void *data) { a68_wait(poll, data); }
void nested(int n) { a68_wait(again, &n); }
static void quit(void *data) { _Exit(*(int *)data); }
void leave(int status) { a68_wait(quit, &status); }
"""
WAITING = """begin
   mode List = struct (int item, ref List next);
   proc (int, ref int, string) void await = nest C "await";
   proc void release = nest C "release";
   proc (proc void) void wrong = nest C "wrong";
   proc (int) void nested = nest C "nested", leave = nest C "leave";
   proc garbage = (int lists) void:
      to lists
      do ref List list := nil;
         for i to 10000 do list := heap List := (i, list) od
      od;
   proc waiter = (int releases) int:
      begin
         heap int sum := 0;
         await (releases, sum, "abc" + whole (releases, 0));
         sum
      end;
   proc line = (int n) void: puts (whole (n, 0) + "'n");
   %s
end
"""
CALLS = """#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif
static void (*kept)(void);
void now(void (*f)(void)) { f(); }
void keep(void (*f)(void)) { kept = f; }
void late(void) { kept(); }
void during(void (*f)(void), void (*then)(void)) { kept = f; then(); }
#ifdef _WIN32
static DWORD WINAPI body(void *data) { kept(); return 0; }
void thread(void (*f)(void)) {
  kept = f;
  WaitForSingleObject(CreateThread(0, 0, body, 0, 0, 0), INFINITE);
}
#else
static void *body(void *data) { kept(); return 0; }
void thread(void (*f)(void)) {
  pthread_t t;
  kept = f;
  pthread_create(&t, 0, body, 0);
  pthread_join(t, 0);
}
#endif
"""
CALLER = """begin
   proc (proc void) void now = nest C "now", keep = nest C "keep", thread = nest C "thread";
   proc void late = nest C "late";
   proc (proc void, proc void) void during = nest C "during";
   proc line = (int i) void: puts (whole (i, 0) + "'n");
   proc deep = (int n) void: (n = 0 | line (0) | now (void: deep (n - 1)));
   %s
end
"""
# Collections in all units, and jumps out of one.
UNITS = """mode List = struct (int item, ref List next);
   proc work = (int n) int:
      begin
         ref List list := nil;
         for i to n do list := heap List := (i, list) od;
         int sum := 0;
         while ref List (list) :/=: ref List (nil) do sum +:= 1; list := next of list od;
         sum
      end;
   proc unit = int:
      begin
         int sum := 0;
         for i to 200 do now (void: now (void: sum +:= work (1000))) od;
         sum
      end;
   int a, b, c;
   par (a := unit, b := unit, c := unit);
   line (a + b + c);
   int left := 0;
   for i to 100
   do par (now (void: now (void: (work (10); next))), now (void: work (100)));
      left +:= 1000;
      next: left +:= 1
   od;
   line (left);
   deep (64)"""
TWICE = '#include "twice.h"\nint twice(int n) { return FACTOR * n; }\n'


class Test:
    """One test: a directory with files, and the commands in it."""

    def __init__(self, a68c, work, name):
        self.a68c, self.dir, self.errors = a68c, os.path.join(work, name.replace("_", " ")), []
        os.makedirs(os.path.join(self.dir, "tmp"))

    def write(self, name, text):
        path = os.path.join(self.dir, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="latin-1", newline="\n") as f:
            f.write(text)

    def check(self, ok, message):
        if not ok:
            self.errors.append(message)

    def exists(self, *names):
        for name in names:
            self.check(os.path.isfile(os.path.join(self.dir, name)), f"{name} is missing")

    def compile(self, *args, status=0, error="", messages=False, **env):
        """Call the compiler; ERROR is a part of its messages, which are the result with MESSAGES."""
        tmp = os.path.join(self.dir, "tmp")
        p = subprocess.run([self.a68c, *args], cwd=self.dir, capture_output=True, text=True, encoding="latin-1",
                           env={**os.environ, "TMPDIR": tmp, "TEMP": tmp, "TMP": tmp, **env})
        self.check(p.returncode == status, f"{args}: status {p.returncode}, expected {status}: {p.stderr[:500]}")
        # The linker of Visual Studio writes its messages to the standard output.
        self.check(error in p.stderr + p.stdout if error else not p.stderr, f"{args}: messages: {p.stderr[:500]}")
        self.check(not os.listdir(tmp), f"{args}: temporary files are left: {os.listdir(tmp)}")
        return p.stderr if messages else p.stdout

    def run(self, name, expected, status=0, error=""):
        try:
            p = subprocess.run([os.path.join(self.dir, name + EXE)], cwd=self.dir, capture_output=True, text=True,
                               encoding="latin-1", stdin=subprocess.DEVNULL, timeout=60)
        except OSError as e:
            return self.check(False, f"cannot run {name}: {e}")
        self.check((p.returncode, p.stdout) == (status, expected),
                   f"{name}: status {p.returncode}, output {p.stdout[:300]!r}")
        self.check(error in p.stderr if error else not p.stderr, f"{name}: messages: {p.stderr[:300]}")


def program(t):
    t.write("hello.a68", HELLO)
    t.compile("hello.a68", "-o", "greet")
    t.run("greet", "Hello\n")
    t.compile("hello.a68")
    t.run("hello", "Hello\n")


def levels(t):
    t.write("hello.a68", HELLO)
    for level in "0123":
        t.compile("-O" + level, "hello.a68", "-o", "o" + level)
        t.run("o" + level, "Hello\n")


def c_code(t):
    t.write("hello.a68", HELLO)
    t.compile("hello.a68", "-o", "hello.c")
    t.exists("hello.c")
    t.check(not os.path.exists(os.path.join(t.dir, "hello" + EXE)), "a program is made")
    t.compile("hello.a68", "-o", "hello", "--keep-c=kept.c")
    t.run("hello", "Hello\n")
    t.exists("kept.c")
    with open(os.path.join(t.dir, "hello.c")) as a, open(os.path.join(t.dir, "kept.c")) as b:
        t.check(a.read() == b.read(), "the C code is different")


def c_files(t):
    t.write("nest.a68", NEST)
    t.write("nest.c", TWICE)
    t.write("include/twice.h", "#define FACTOR 2\n")
    t.compile("-Iinclude", "nest.a68", "nest.c", "-o", "nest")
    t.run("nest", "42\n")
    # An object file, and a library.
    cc = [line.split(" ", 1)[1].strip() for line in config(t.a68c) if line.startswith("compiler ")][0]
    flags = ["-fms-runtime-lib=dll"] if any("ms-runtime-lib" in line for line in config(t.a68c)) else []
    p = subprocess.run([cc, *flags, "-c", "-Iinclude", "nest.c", "-o", "twice.o"], cwd=t.dir, capture_output=True,
                       text=True, env=environment(cc))
    t.check(p.returncode == 0, p.stderr)
    t.compile("nest.a68", "twice.o", "-o", "object")
    t.run("object", "42\n")
    ar = shutil.which("ar")
    if ar and not flags:
        subprocess.run([ar, "rcs", "libtwice.a", "twice.o"], cwd=t.dir, check=True, capture_output=True)
        t.compile("nest.a68", "-L.", "-ltwice", "-o", "library")
        t.run("library", "42\n")
    t.compile("nest.a68", "-o", "undefined", status=1, error="twice")


def own_module(t):
    t.write("counter.a68", MODULE)
    t.write("user.a68", USER)
    t.compile("-c", "counter.a68")
    t.exists("counter.o", "counter.m68")
    t.compile("user.a68", "counter.o", "-o", "user")
    t.run("user", "2\n")
    # In another directory.
    os.makedirs(os.path.join(t.dir, "out"))
    t.compile("-c", "counter.a68", "-o", "out/c.o")
    t.exists("out/c.o", "out/counter.m68")
    os.remove(os.path.join(t.dir, "counter.m68"))
    t.compile("-Iout", "user.a68", "out/c.o", "-o", "user2")
    t.run("user2", "2\n")


def collectors(t):
    """The variants of the garbage collector, and a module for another one."""
    names = [line.split()[1] for line in config(t.a68c) if line.startswith("collector ")]
    t.write("list.a68", LIST)
    t.write("counter.a68", MODULE)
    t.write("user.a68", USER)
    t.compile("list.a68", "-o", "default")
    t.run("default", "5000050000\n")
    for name in names:
        t.compile("--gc=" + name, "list.a68", "-o", name)
        t.run(name, "5000050000\n")
        t.compile("--gc=" + name, "-c", "counter.a68", "-o", name + ".o")
        for other in names:
            if other == name:
                t.compile("--gc=" + name, "user.a68", name + ".o", "-o", "user-" + name)
                t.run("user-" + name, "2\n")
            else:
                t.compile("--gc=" + other, "user.a68", name + ".o", "-o", "wrong", status=1,
                          error=f"'{name}.o' is for the garbage collector '{name}', but the program uses '{other}'")
    t.compile("user.a68", names[0] + ".o", "-o", "user")
    t.run("user", "2\n")
    t.compile("--gc=none", "list.a68", status=1, error="unknown garbage collector 'none'; there are: " + names[0])


def nested_module(t):
    """A bundled module that only a module uses."""
    t.write("words.a68", "module Words = access Texts def pub proc shout = (string s) string: UPPER s; skip fed\n")
    t.write("user.a68", 'access Words begin puts (shout ("abc") + "\'n") end\n')
    t.compile("-c", "words.a68")
    t.compile("user.a68", "words.o", "-o", "user")
    t.run("user", "ABC\n")


def bundled_modules(t):
    for name in ("hashmaps.a68", "lists.a68"):
        source = os.path.join(ROOT, "examples", name)
        if os.path.exists(source):
            t.compile(source, "-o", name[:-4])
            p = subprocess.run([os.path.join(t.dir, name[:-4] + EXE)], capture_output=True, timeout=60)
            t.check(p.returncode == 0 and p.stdout, f"{name}: status {p.returncode}")


def genie(t):
    t.write("genie.a68", 'BEGIN printf (($g(0), x, d.ddl$, 42, arctan2 (1, 1))) END\n')
    t.compile("-fgenie", "genie.a68", "-o", "genie")
    t.run("genie", "42 0.79\n")


def par_threads(t):
    t.write("par.a68", 'begin int a, b; par (a := 1, b := 2); puts (whole (a + b, 0) + "\'n") end\n')
    t.compile("-fpar-threads", "par.a68", "-o", "par")
    t.run("par", "3\n")


def callbacks(t):
    """C functions that call procedures: wrong uses, and parallel clauses."""
    t.write("calls.c", CALLS)
    for name, text, expected, status, error in (
            ("deep", "deep (64)", "0\n", 0, ""),
            ("deeper", "line (1); deep (65)", "1\n", 134,
             "deeper.a68:2: runtime error: too many procedures for C functions at a time"),
            ("late", "keep (void: line (1)); now (void: line (2)); late", "2\n", 134,
             "C code called a procedure after the function that got it had returned"),
            ("thread", "line (1); thread (void: line (2))", "1\n", 134,
             "thread.a68:2: runtime error: C code called a procedure in a thread of its own"),
            ("shared", "int n := 0; during (void: n +:= 1, void: par (late, skip)); line (n)", "1\n", 0, ""),
            ("stopped", "now (void: (line (1); stop)); line (2)", "1\n", 0, ""),
            ("units", UNITS, "600000\n100\n0\n", 0, "")):
        t.write(name + ".a68", CALLER % text)
        t.compile("-fpar-threads", name + ".a68", "calls.c", "-o", name)
        t.run(name, expected, status, error)


def waiting(t):
    """C functions that wait while other units need the garbage collector."""
    t.write("waits.c", WAITS)
    for name, text, expected, status, error in (
            ("one", "int a, b; par (a := waiter (1), (garbage (600); release; garbage (100)), nested (1));"
                    " line (a)", "343\n", 0, ""),
            ("two", "int a, b; par (a := waiter (2), b := waiter (1), (garbage (300); release; garbage (300); release));"
                    " line (a); line (b)", "344\n343\n", 0, ""),
            ("output", "line (1); leave (0)", "1\n", 0, ""),
            ("none", "release; line (waiter (1))", "343\n", 0, ""),
            ("wrong", "line (1); wrong (void: line (2))", "1\n", 134,
             "wrong.a68:5: runtime error: C code called a procedure in a68_wait"),
            ("wrong-unit", "line (1); par (wrong (void: line (2)), skip)", "1\n", 134,
             "wrong-unit.a68:5: runtime error: C code called a procedure in a68_wait")):
        t.write(name + ".a68", WAITING % text)
        t.compile("-fpar-threads", name + ".a68", "waits.c", "-o", name)
        t.run(name, expected, status, error)
    # Without the option there is one thread.
    t.compile("none.a68", "waits.c", "-o", "single")
    t.run("single", "343\n")


def errors(t):
    t.write("hello.a68", HELLO)
    t.write("bad.a68", "begin int i := true; skip end\n")
    t.write("big.a68", 'access Bigints begin puts ("x") end\n')
    t.write("helper.c", "syntax error\n")
    t.compile(status=2, error="usage: a68c")
    t.compile("helper.c", status=2, error="usage: a68c")
    t.compile("bad.a68", "-o", "bad", status=1, error="bad.a68:1:")
    t.check(not os.path.exists(os.path.join(t.dir, "bad" + EXE)), "a program with an error is made")
    t.compile("big.a68", "-o", "big", status=1, error="the module 'BIGINTS' is not supported yet")
    # An operator without operands: one message, also where it is used.
    t.write("operands.a68", "begin op NONE = real: 2.5; real x := NONE 1.0; skip end\n")
    out = t.compile("operands.a68", "-o", "operands", status=1, error="incorrect number of operands for NONE",
                    messages=True)
    t.check(out.count("error:") == 1, f"operands.a68: {out[:300]}")
    # The pragmat [| ... |].
    for i, (text, message) in enumerate(PRAGMATS):
        t.write(f"pragmat{i}.a68", text + "\n")
        t.compile(f"pragmat{i}.a68", "-o", f"pragmat{i}", status=1, error=message, messages=True)
    t.compile("hello.a68", "bad.a68", status=1, error="more than one Algol 68 file")
    t.compile("hello.a68", "-o", "hello.a68", *(["--keep-c=hello.a68"] if EXE else []), status=1,
              error="would replace the input file")
    t.compile("hello.a68", "helper.c", "--keep-c=helper.c", status=1, error="would replace the input file")
    t.compile("hello.a68", "helper.c", "-o", "hello", status=1, error="the C compiler could not make")
    t.compile("-c", "hello.a68", "helper.c", status=1, error="is only used when a program is made")
    t.compile("-O9", "hello.a68", status=1, error="unrecognized command-line option '-O9'")
    t.compile("hello.a68", "--cc=no-such-compiler", status=1, error="cannot run the C compiler 'no-such-compiler'")
    t.compile("hello.a68", status=1, error="cannot run the C compiler 'no-such-compiler'", A68C_CC="no-such-compiler")
    with open(os.path.join(t.dir, "hello.a68")) as f:
        t.check(f.read() == HELLO, "the source is changed")


# Wrong uses of the pragmat [| ... |], and a part of the message.
PRAGMATS = (
    ('[|invalid Foo in "module"|] begin skip end', "unrecognized pragmat 'invalid'"),
    ('[|access Foo in|] begin skip end', "in 'access' pragmat, expected string"),
    ('[|access Foo in "a"|] [|access Foo in "b"|] begin skip end', "cannot appear in multiple 'access' pragmats"),
    ('begin [|include "x.a68"|] skip end', "included file not found"),
    ('begin [|include "x.a68" skip end', "error in pragment"),
    ('begin [|include "x.a68"] skip end', "error in pragment"),
    ('[| begin skip end', "unterminated pragmat"),
    ('begin skip |] end', "is an invalid serial clause"),
    ('[[include "x.a68"]] begin skip end', "error:"),
)

# Formal holes for C with modes that the compiler does not accept, and a part of its message.
HOLES = (
    ('ref Point r = nest C "&v"', "the name of a structure as a C variable or as the result of a C function"),
    ('ref Point r = nest C "v"', "the name of a structure as a C variable or as the result of a C function"),
    ('proc ref Point f = nest C "f"', "the name of a structure as a C variable or as the result of a C function"),
    ('proc ref [] Point f = nest C "f"', "the name of a row of structures as the result of a C function"),
    ('proc ref [] bool f = nest C "f"', "the name of a row of truth values or of a short mode as the result of"),
    ('proc ref [] short int f = nest C "f"', "the name of a row of truth values or of a short mode as the result of"),
    ('proc ref string f = nest C "f"', "the name of a string as the result of a C function"),
    ('proc (ref ref Point) void f = nest C "f"', "a name of this mode in a formal hole for C"),
    ('proc (struct (ref int r)) void f = nest C "f"', "a field that is a name in a structure for C"),
    ('proc (ref struct (Point p, ref Point q)) void f = nest C "f"', "a field that is a name in a structure for C"),
    ('proc ([] struct (ref int r)) void f = nest C "f"', "a field that is a name in a structure for C"),
    ('proc (struct (proc void p)) void f = nest C "f"', "a field that is a procedure in a structure for C"),
    ('proc proc int f = nest C "f"', "a procedure as the result of a C function"),
    ('proc (proc (proc int) int) void f = nest C "f"', "a procedure as a parameter of a procedure that C calls"),
    ('proc (proc proc int) void f = nest C "f"', "a procedure as the result of a procedure that C calls"),
    ('proc (proc ref Point) void f = nest C "f"', "the name of a structure as the result of a procedure that C calls"),
    ('proc (proc (ref bool) void) void f = nest C "f"', "a name of this mode in a formal hole for C"),
    ('proc (proc (string) void) void f = nest C "f"', "formal hole cannot be of mode"),
    ('proc (proc [] int) void f = nest C "f"', "formal hole cannot be of mode"),
    ('proc (struct (string s)) void f = nest C "f"', "formal hole cannot be of mode"),
    ('proc (struct ([] int s)) void f = nest C "f"', "formal hole cannot be of mode"),
    ('proc (union (int, real)) void f = nest C "f"', "formal hole cannot be of mode"),
    ('proc (ref [] int) void f = nest C "f"', "formal hole cannot be of mode"),
    ('proc (flex [] int) void f = nest C "f"', "formal hole cannot be of mode"),
    ('proc ([, ] int) void f = nest C "f"', "formal hole cannot be of mode"),
    ('proc ([] ref int) void f = nest C "f"', "formal hole cannot be of mode"),
    ('proc ([] string) void f = nest C "f"', "formal hole cannot be of mode"),
    ('proc [] [] int f = nest C "f"', "formal hole cannot be of mode"),
    ('proc ref [, ] int f = nest C "f"', "formal hole cannot be of mode"),
    ('proc ref flex [] int f = nest C "f"', "formal hole cannot be of mode"),
    ('proc ref ref [] int f = nest C "f"', "formal hole cannot be of mode"),
    ('proc ref [] string f = nest C "f"', "formal hole cannot be of mode"),
    ('ref [] int v = nest C "&v"', "formal hole cannot be of mode"),
    ('[] int v = nest C "v"', "formal hole cannot be of mode"),
)


def holes(t):
    for i, (declaration, message) in enumerate(HOLES):
        t.write(f"hole{i}.a68", f"begin mode Point = struct (int x, y); {declaration}; skip end\n")
        # The front end reports an error; what the back end lacks has its own status.
        status = 1 if message.startswith("formal hole") else 3
        t.compile(f"hole{i}.a68", "-o", f"hole{i}.c", status=status, error=message)
        t.check(not os.path.exists(os.path.join(t.dir, f"hole{i}.c")), f"C code for '{declaration}'")


def moved(t):
    """The compiler and its directory lib in another place."""
    place = os.path.join(t.dir, "my tools")
    os.makedirs(place)
    shutil.copy(t.a68c, place)
    shutil.copytree(os.path.join(os.path.dirname(t.a68c), "lib"), os.path.join(place, "lib"))
    t.a68c = os.path.join(place, os.path.basename(t.a68c))
    t.write("hello.a68", HELLO)
    t.compile("hello.a68")
    t.run("hello", "Hello\n")


def help_text(t):
    t.check("--keep-c=FILE" in t.compile("--help"), "no help")


def config(a68c):
    with open(os.path.join(os.path.dirname(a68c), "lib", "config.txt"), encoding="latin-1") as f:
        return f.readlines()


def environment(cc):
    """The environment for the C compiler CC, which may need the libraries in its directory."""
    env = dict(os.environ)
    if os.name == "nt":
        env["PATH"] = os.path.dirname(cc) + os.pathsep + env["PATH"]
    elif sys.platform == "darwin" and "SDKROOT" not in env:
        env["SDKROOT"] = subprocess.run(["xcrun", "--show-sdk-path"], capture_output=True, text=True).stdout.strip()
    return env


TESTS = (program, levels, c_code, c_files, own_module, collectors, nested_module, bundled_modules, genie, par_threads, callbacks, waiting, errors,
         holes, moved, help_text)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--a68c", help="the compiler")
    ap.add_argument("-j", type=int, default=os.cpu_count())
    a = ap.parse_args()
    a68c = run_c.find_a68c(a.a68c)

    with tempfile.TemporaryDirectory(prefix="a68c-") as work:
        def one(test):
            t = Test(a68c, work, test.__name__)
            try:
                test(t)
            except Exception as e:  # a test that stops is a failure, not the end of the others
                t.errors.append(f"{type(e).__name__}: {e}")
            return test.__name__, t.errors

        with ThreadPoolExecutor(a.j) as ex:
            results = list(ex.map(one, TESTS))
    failed = [r for r in results if r[1]]
    print(f"{len(results) - len(failed)} of {len(results)} tests passed")
    for name, messages in failed:
        for m in messages:
            print(f"{name}: {m}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
