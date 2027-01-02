# a68c - Algol 68 to C Transpiler

[![license](https://img.shields.io/badge/License-GPL--3.0--or--later--WITH--GCC--exception--3.1-blue.svg)](COPYING)

Algol 68 anticipated by decades much of what modern languages take for
granted - orthogonal design, expression orientation, type-safe unions,
user-defined operators and built-in concurrency - and its ideas live on
in languages such as C++ and Python.

**a68c** compiles [Algol 68](https://en.wikipedia.org/wiki/ALGOL_68) to C,
and a C compiler makes a native program of it. It is based on [a68j](https://github.com/stefan-zobel/a68j), the Algol 68
compiler for the JVM, and shares its front end and its analyses. The runtime
is written in C++20 and uses [Whippet](https://github.com/stefan-zobel/whippet/tree/windows_macos), an
embeddable garbage collector, with its collector `mmc`, optionally parallel
and generational.

[![hello.a68](images/hello.svg)](examples/hello.a68)

It reads the language of [ga68](https://gcc.gnu.org/wiki/Algol68FrontEnd), the
Algol 68 front end of GCC: GNU Algol 68 with [SUPPER stropping](https://algol68-lang.org/docs/GNU68-2025-004-supper.html/index.html)
(the default) or UPPER stropping, modules and formal holes. The front end is a
port of that of ga68 and reports the same errors at the same positions.

## Status

This is an experiment and not complete:

- **Supported:** the primitive modes, structures, names, rows and strings,
  united modes, procedures, partial parametrization, loops, choices, labels
  and jumps, format texts (with the option `-fformats`), programs written for
  Algol 68 Genie (with the option `-fgenie`), parallel clauses with
  threads and semaphores (with the option `-fpar-threads`), C functions and
  variables ([`nest C`](docs/nest-c.md)), modules, and the bundled modules
  `Genie_Transput`, `Genie_Formats`, `Texts`, `Lists`, `Hashmaps`, `Files`,
  `Regex`, `Math` and the clock of `Times`.
- **Missing:** [`nest Java`](https://github.com/stefan-zobel/a68j/blob/master/docs/java-modules.md), and the other bundled modules that use Java:
  [`Bigints`](https://github.com/stefan-zobel/a68j/blob/master/docs/bigints.md) and [`Bigdecimals`](https://github.com/stefan-zobel/a68j/blob/master/docs/bigdecimals.md). `Times` has no dates and durations yet. The
  compiler reports what it does not support.
- **Tests:** see [below](#testing). The results are the same as with ga68 or, for
  what ga68 does not have, as with the JVM back end.
- **Reproducible:** the same program always gives the same C code, on every
  system; `tools/check_c_output.py` checks this.
- **Systems:** tested on Linux (x64), macOS (Apple silicon) and Windows (x64).

## Build

It needs CMake 3.21 and GCC or Clang; on Windows either MinGW-w64 or the Clang
of Visual Studio 2022 (then add `-T ClangCL` to the command of CMake that has
`-S`, and `--config Release` to the other; the compiler is then in
`build-a68c/Release`). The tests need Python 3.

```
git clone -b windows_macos https://github.com/stefan-zobel/whippet.git
cmake -S compiler -B build-a68c -DCMAKE_BUILD_TYPE=Release -DWHIPPET_DIR=whippet
cmake --build build-a68c
```

This builds the compiler `a68c` and, in the directory `lib` next to it, what it
needs to make programs: the headers, the runtime, the garbage collector in
[three variants](#garbage-collector), and the bundled modules. `a68c` and `lib`
can be moved together to another place.

### The compiler

The compiler is written in C++20 and is in the directory `compiler/`. It looks
for the directory `lib` next to the program, or uses the one named by the
environment variable `A68C_LIB`. The option `-fgenie` uses a tool that is
written in Algol 68, so the build first makes a compiler without that option,
translates the tool with it, and links the tool, the runtime and the collector
into the compiler. `-DA68C_GENIE=OFF` leaves this out; such a compiler has no
`-fgenie`, does not need Whippet, and only writes C code.

Not translated yet: reading the export data of a module from an object file or
a library (`a68j.front.ElfSection`); export data in `.m68` files works.

The front end and the generator for C code are translated from Java sources,
class by class. These are still in the repository, as the reference for
`tools/compare_compilers.py`: both compilers must give the same C code, the same
messages and the same exit status for every test program. Only this compiler in
Java needs a JDK (25):

```
JDK25=/path/to/jdk-25 sh backend/build.sh
java -cp backend/a68j-backend.jar a68j.c.Compile examples/hello.a68 -o hello.c
```

## Usage

```sh
build-a68c/a68c examples/hello.a68 -o hello
./hello
Hello, world!
```

`a68c` translates the program to C and calls the C compiler and the linker. The
program needs no files of a68c. On Windows it is `hello.exe`. Without `-o` the
program is named as the source and is in the current directory.

If the name after `-o` ends with `.c`, `a68c` only writes the C code:

```sh
build-a68c/a68c examples/hello.a68 -o hello.c
```

The C compiler is the one that the runtime was built with. `--cc=PROGRAM` or the
environment variable `A68C_CC` selects another one; it must understand the
options of GCC and fit the libraries.

### Options

| Option of `a68c` | Meaning |
|---|---|
| `-o file` | the program; the C file if the name ends with `.c`; with `-c` the object file |
| `-c` | make an object file, for a module with its interface ([below](#modules)) |
| `-O0` … `-O3` | the optimization level of the C compiler (default: `-O2`) |
| `--keep-c=file.c` | keep the C code of a program or an object file |
| `--cc=program` | the C compiler |
| `--gc=name` | the variant of the [garbage collector](#garbage-collector) |
| `file.c`, `file.o`, `file.a`, `-lname`, `-Ldir`, `-Wl,…` | C files, object files, libraries and options of the linker for the program |
| `-fstropping=supper` / `-fstropping=upper` | stropping regime (default: SUPPER) |
| `-std=algol68` / `-std=gnu68` | strict Algol 68 or the GNU dialect (default) |
| `-fgenie` | a program written for Algol 68 Genie, such as a Rosetta Code solution, as it is: UPPER stropping, `PR read`, `FILE`, format texts, widening between lengths, and access to `Genie_Transput`, `Genie_Formats`, `Regex`, `Files`, `Times` and `Math` ([docs/genie-formats.md](docs/genie-formats.md)) |
| `-fformats` | format texts (`$...$`, `printf`, `readf`) in either stropping, for programs that access `Genie_Transput` ([docs/genie-formats.md](docs/genie-formats.md)) |
| `-fpar-threads` | run the units of `par` clauses in parallel threads ([docs/par-and-sema.md](docs/par-and-sema.md)) |
| `-fno-assert` | do not elaborate the assertions of the program |
| `-Idir` | where to find module interfaces (`X.m68`) and included files |
| `-d dir` | write the interface of a module to this directory |
| `-fmodules-map=…`, `-fmodules-map-file=…` | map module names to files, as in ga68 |

`a68c --help` lists the options.

### Modules

A [module](https://gcc.gnu.org/onlinedocs/gcc-16.1.0/ga68/Modules.html) is compiled
with `-c`, which writes the object file `stack.o` and the interface `stack.m68`.
A program that accesses it needs both: the interface in the current directory
or one named with `-I`, and the object file on the command line.

```sh
build-a68c/a68c -c stack.a68
build-a68c/a68c program.a68 stack.o -o program
```

The bundled modules need nothing of this:

| Module | |
|---|---|
| `Genie_Transput` | `print`, `newline`, `put`, `read`, `get`, `open` … in the style of Algol 68 Genie ([docs/genie-transput.md](docs/genie-transput.md)) |
| `Genie_Formats` | formats ([docs/genie-formats.md](docs/genie-formats.md)) |
| `Texts` | functions for strings ([docs/texts.md](docs/texts.md)) |
| `Lists`, `Hashmaps` | growable lists and hash maps ([Lists](docs/java-modules.md#3-the-module-lists), [Hashmaps](docs/java-modules.md#4-the-module-hashmaps)) |
| `Files` | whole files as strings, lines or bytes; listing, creating, moving, copying and deleting files and directories ([docs/files.md](docs/files.md)) |
| `Regex` | regular expressions of Algol 68 Genie: `grep_in_string`, `grep_in_substring` and `sub_in_string` ([docs/regex.md](docs/regex.md#the-c-back-end)) |
| `Times` | the clock: `local_time`, `utc_time`, `cpu_time`, `wall_time` and `sleep` ([docs/times.md](docs/times.md#the-c-back-end)) |
| `Math` | mathematical procedures that the prelude lacks: `arctan2`, `sinh`, `gamma`, `complex_exp` … ([docs/math.md](docs/math.md)) |

[![hashmaps.a68](images/hashmaps.svg)](examples/hashmaps.a68)

```sh
build-a68c/a68c examples/hashmaps.a68 -o hashmaps
./hashmaps
to: 2
be: 2
or: 1
not: 1
```

### C functions

A formal hole is a function or a variable of C, as in ga68:

```
begin
   proc (long real) long real cube_root = nest C "cbrt";
   puts (fixed (cube_root (long 27.0), 0, 3) + "'n")
end
```

C files and libraries are given to `a68c` with the program
([docs/nest-c.md](docs/nest-c.md)).

### Garbage collector

The option `--gc=` of `a68c` selects the variant of the collector for a program:

| Variant | For |
|---|---|
| `generational` (default) | most programs: most collections look only at new objects |
| `parallel-generational` | large heaps with short pauses: several threads collect |
| `parallel` | programs that often change references in old objects, or that need a small heap; several threads collect |

An object file of a module (`-c`) must be made for the same variant as the
program; otherwise `a68c` reports an error.

The environment variable `A68_GC` of a compiled program has the settings of the
collector, for example
`A68_GC=heap-size-policy=fixed,heap-size=80000000`.

More about the variants, their settings and the measurements:
[docs/collectors.md](docs/collectors.md).

## Performance

On 20 programs a68c takes about as long as ga68 `-O2` (geometric mean 0.97,
median 1.06), with large differences between the programs. On the
13 of them that run for about a second or longer it takes 0.75 times as long
as a68j (geometric mean; median 0.83). For the shorter ones there is no
comparison with a68j, because the start of the JVM would distort it.

Seconds, the median of 3 to 7 runs (41 for `gc-objects`, whose times vary most):

| Program | ga68 `-O2` | a68j | a68c | a68c / ga68 | a68c / a68j |
|---|---|---|---|---|---|
| `gc-matrices` | 1.70 | 1.15 | 0.40 | 0.24 | 0.35 |
| `prime-decomposition` | 16.72 | 21.07 | 10.29 | 0.62 | 0.49 |
| `binary-trees` | 0.29 | | 0.22 | 0.74 | |
| `gc-long-list` | 0.29 | | 0.22 | 0.75 | |
| `self-describing-numbers` | 3.21 | 2.97 | 2.47 | 0.77 | 0.83 |
| `chowla-numbers` | 0.88 | 1.25 | 0.87 | 0.99 | 0.70 |
| `rhonda-numbers` | 4.23 | 4.46 | 4.25 | 1.00 | 0.95 |
| `sailors-coconuts-and-a-monkey-problem` | 0.23 | | 0.23 | 1.01 | |
| `increasing-gaps-between-consecutive-niven-numbers` | 2.00 | 2.98 | 2.07 | 1.04 | 0.69 |
| `big-program-1-long` | 26.81 | 24.66 | 28.22 | 1.05 | 1.14 |
| `proper-divisors-2` | 7.87 | 9.17 | 8.38 | 1.06 | 0.91 |
| `long-primes` | 0.91 | 1.01 | 1.01 | 1.11 | 1.00 |
| `gc-graph` | 0.33 | | 0.37 | 1.14 | |
| `gc-objects` | 0.13 | | 0.15 | 1.15 | |
| `gc-small-rows` | 0.21 | | 0.26 | 1.25 | |
| `composite-numbers-k-…` | 7.15 | 10.20 | 9.01 | 1.26 | 0.88 |
| `iterated-digits-squaring` | 0.89 | 1.61 | 1.14 | 1.28 | 0.71 |
| `ruth-aaron-numbers` | 2.83 | 3.94 | 3.78 | 1.33 | 0.96 |
| `gc-search-tree` | 0.23 | | 0.32 | 1.35 | |
| `colorful-numbers` | 1.33 | 3.63 | 1.98 | 1.49 | 0.54 |

Measured on Linux with ga68 17.0.0 (of 16 November 2026, with the Boehm collector),
JDK 25 and GCC 15.2 `-O2` for the C code; a68c with the collector `mmc` that is
neither parallel nor generational, the default at that time. All programs were compiled beforehand, and the times include the start
of the process. The variants of a program ran in turns in rotating order, so that
a machine that warms up and slows down does not favor one of them. All variants
of a program print the same. The programs, in `examples`, `tests/c`, `tests/perf`
and `tests/rosetta`, are no representative selection: some of them were written to
test the garbage collector.

## Testing

The runners compile every program and compare its output and exit status with
the expected ones:

| Programs | Expected result | Passed |
|---|---|---|
| `tests/ga68/execute`: the ga68 test suite | ga68 | 450 of 450, and 25 of 25 with modules |
| `tests/extra`: more tests of the language | ga68 | 64 of 64 (62 on Windows, where 2 cannot run) |
| `tests/rosetta`: Rosetta Code programs | JVM back end | 647 of 647 |
| `tests/c`: the garbage collector, `nest C`, and what the C back end does differently | JVM back end, Algol 68 Genie, or checked by hand | 52 of 52 |
| `tests/partial`: partial parametrization | Algol 68 Genie | 16 of 16 |
| `tests/formats`: format texts, `-fgenie` | Algol 68 Genie | 62 of 62 |
| `tests/par`: parallel clauses | JVM back end | 7 of 7, with and without threads |
| `tests/java`: `Lists`, `Hashmaps`, `Files`, `Regex`, `Math` and the standard prelude | JVM back end | 22 of 22 |

```sh
S=tests/ga68/execute
python3 tools/run_c.py --build build-a68c/runtime $S/*.a68 $S/modules/*.a68 tests/c/*.a68
python3 tools/run_c.py --build build-a68c/runtime --native tests/extra/expected tests/extra/*.a68 tests/partial/*.a68
python3 tools/formats_tests.py --no-java --c-build build-a68c/runtime
python3 tools/par_c_tests.py --build build-a68c/runtime
python3 tools/command_tests.py
python3 tools/check_c_output.py $S/*.a68 tests/c/*.a68    # is the C code always the same?
```

The runners use `a68c`, or the compiler in Java with the option
`--java-compiler`. `--gc` runs the programs with settings of the collector; a
small heap makes many collections. `--build` is a build directory of the
runtime: the one in the build of the compiler, or a separate one of
`runtime/CMakeLists.txt`. With `-DCMAKE_BUILD_TYPE=Debug` it has assertions.
`tools/run_c.py --run program.a68` runs one program. `tools/command_tests.py`
tests `a68c` as a command; the other runners call the C compiler themselves.
The workflow `.github/workflows/c-backend.yml` runs these commands
on the three systems; the Rosetta Code programs are not part of it.

## The JVM back end

This repository also has the back end of [a68j](https://github.com/stefan-zobel/a68j),
which compiles to Java bytecode. It is the reference for the results of the C
back end, and it has the same front end, in Java, and the same bundled modules.
What it has in addition is described in the repository of a68j:

- [`nest Java`](https://github.com/stefan-zobel/a68j/blob/master/docs/java-modules.md): Java methods, objects and functional interfaces
- the modules [`Times`](https://github.com/stefan-zobel/a68j/blob/master/docs/times.md), [`Bigints`](https://github.com/stefan-zobel/a68j/blob/master/docs/bigints.md) and [`Bigdecimals`](https://github.com/stefan-zobel/a68j/blob/master/docs/bigdecimals.md)
- [modules as jars](https://github.com/stefan-zobel/a68j/blob/master/docs/libraries-and-startup.md)
- [the design rules](https://github.com/stefan-zobel/a68j/blob/master/docs/BACKEND.md) and [the optimizations](https://github.com/stefan-zobel/a68j/blob/master/docs/optimizations.md) of the JVM back end

## Editor support

- `editors/textmate-algol68`: a TextMate grammar and VS Code extension
  (`algol68-0.3.0.vsix`) for SUPPER and UPPER stropping. It recognizes the
  regime from the first reserved word of the file.
- `editors/vscode-algol68`: an older extension for SUPPER stropping only. Both
  define the language `algol68`, so only one of them can be installed.
- `editors/a68html`: renders source as highlighted HTML or SVG.

## Repository layout

```
compiler/                           the compiler in C++20: front/, mid/ (the analyses), cgen/ (the generator)
src/main/java/a68j/front/           the front end in Java, ported from ga68
backend/src/main/java/a68j/c/       the generator for C code in Java
backend/src/main/java/a68j/jvm/     the JVM back end, and the analyses that both back ends use
backend/lib/                        the standard prelude and the bundled modules
runtime/                            the runtime of compiled programs, in C++20
tests/                              the tests
tools/                              test runners and generators
docs/                               documentation
editors/                            VS Code grammars, HTML and SVG renderer
```

Documentation of a68c:
- `docs/collectors.md`: the variants of the garbage collector.
- `docs/nest-c.md`: C functions and variables.

Of both back ends:
- `docs/genie-transput.md`, `docs/genie-formats.md`, `docs/texts.md`,
  `docs/math.md`: the bundled modules.
- `docs/java-modules.md`: `Lists` and `Hashmaps`, with a section about the C
  back end.
- `docs/par-and-sema.md`: parallel clauses.
- `docs/ga68-bug-reports.md`: defects found in ga68 and libga68.
- `docs/editor.md`: grammar and HTML renderer.
- [`docs/algol68-modern-terms.pdf`](docs/algol68-modern-terms.pdf): the book ***Algol 68 in Modern Terms*** (PDF).

The other files in `docs/` come from a68j and are about the port of the front end
and [the JVM back end](#the-jvm-back-end).

## License

a68c is based on a68j, a derived work of ga68 (GCC) and of Algol 68 Genie, and
is licensed under the **GNU General Public License, version 3 or later** (`COPYING`).
- The runtime, that is the code a compiled program needs at run time
  is licensed under the GPL version 3 or later with the **GCC Runtime Library
  Exception 3.1** (`COPYING.RUNTIME`), as libga68 is, and with an
  additional permission under section 7 of the GPL: a compilation with
  the compiler that the header of the file names (a68c or a68j) counts as an
  Eligible Compilation Process in the sense of that
  exception. This is meant to let programs compiled with a68c be
  distributed together with the runtime under terms of their authors'
  choice; the exact terms are in the header of each file and in
  `COPYING.RUNTIME`. The compiler itself (front end and code generator)
  remains under the GPL without this exception.
- `backend/lib/standard.a68` is libga68's standard prelude, with
  corrections in `fixed`, `float`, `string_to_real` and the procedures
  they use, which are marked in the file (GPL 3 with the GCC Runtime
  Library Exception 3.1).
- The VS Code extensions in `editors/vscode-algol68` and
  `editors/textmate-algol68` are under the ISC license. It started from https://github.com/jlguenego/vscode-algol68.
- The Rosetta Code programs in `tests/rosetta` are under the GNU Free
  Documentation License 1.3 (see the README there).

## Acknowledgements

- Jose E. Marchesi and the contributors of ga68 (the GCC Algol 68 front end),
  which the front end is ported from.
- Marcel van der Veer, author of Algol 68 Genie, from which much of ga68's
  front end descends.
- The authors of the Rosetta Code solutions.
- The creators of the Algol 68 language (IFIP Working Group 2.1) for pioneering
  many core concepts of modern programming languages.
