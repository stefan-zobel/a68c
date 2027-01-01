# The garbage collectors of the C back end

The runtime of a68c uses the collector `mmc` of
[Whippet](https://github.com/stefan-zobel/whippet/tree/windows_macos). `mmc`
has several variants. The option `--gc=` of `a68c` selects one for a program;
the default is `generational`. This page describes the variants, the
measurements, and why this is the default.

## Variants

| `--gc=` | Name in Whippet | Collects with | Collects | Price |
|---|---|---|---|---|
| `generational` (default) | `stack-conservative-generational-mmc` | one thread | mostly the new objects | a write barrier for every reference that is stored in an object, even if nothing is collected; often a larger heap |
| `parallel-generational` | `stack-conservative-parallel-generational-mmc` | several threads | mostly the new objects | the same, and more CPU time |
| `parallel` | `stack-conservative-parallel-mmc` | several threads | the whole heap | more CPU time; longer pauses with a large heap |
| | `stack-conservative-mmc` | one thread | the whole heap | the slowest with a large heap |

All of them stop the program during a collection. `a68c` does not offer the last
one: `parallel` with one thread is faster on average. It is only there
for comparisons (`-DA68_COLLECTOR=stack-conservative-mmc` in a separate build of
`runtime/`).

### When the variant is chosen

| When | What can be chosen |
|---|---|
| when a program is compiled (C compiler and linker) | the variant |
| when the compiled program starts (`A68_GC`, see below) | the size of the heap and how it grows; for the parallel variants the number of threads |

The variant cannot be chosen when a program starts, as with a JVM, which
generates the machine code only then: allocation and the write barrier are
compiled into the program. Without the write barrier a generational collector
would miss objects that are alive.

The C code that a68c makes is the same for all variants. Only the header
`a68_config.h` and the libraries of the runtime, the collector and the bundled
modules differ. The directory `lib` next to `a68c` has them for each variant.
`-DA68C_COLLECTORS="generational;parallel"` in the build of the compiler selects
the variants that are built; the first one is the default.

All object files of a program must be made for the same variant. Each of them
refers to a variable with the name of its variant, for example
`a68_collector_generational`. `a68c` looks for that name in the object files and
libraries that it is given and reports one that does not fit; for a library
given with `-l` the linker reports that the variable is undefined.

A program with a parallel variant collects with one thread if it is started
with `A68_GC=parallelism=1`.

### The write barrier

A generational collection must know the old objects that refer to new ones. So
the program records an old object when a reference is stored in it. The function
`a68_store` in `runtime/a68.h` first looks whether the object is new, which is
the usual case: a comparison of addresses and one byte of the collector's
table. It is compiled into the program. Only for old and for large objects it
calls a function. If the slot already has the same value, nothing is done.

### Not supported

| Collector | Reason |
|---|---|
| the precise variants of `mmc` (without a prefix) | compiled programs do not record which variables on the stack are references |
| `heap-conservative-...mmc` | not needed: the runtime knows the layout of all objects |
| `semi`, `pcc`, `generational-pcc` | need precise roots, too |
| `bdw` | the runtime is written for `mmc` |

## Settings

The environment variable `A68_GC` of a compiled program has settings, separated
by commas:

| Setting | Meaning |
|---|---|
| `heap-size-policy` | `fixed`, `growable` (the default) or `adaptive` |
| `heap-size` | the size in bytes, at the start if the heap can grow (default 16 MB) |
| `maximum-heap-size` | the limit of a heap that can grow |
| `parallelism` | the number of threads that collect, for the parallel variants |

With `A68_GC_STATS=1` a program prints at its end, on standard error, the number
of collections, the total time and the CPU time with the part in which the
program was stopped, the median, 95th percentile and maximum of the pauses, and
the size of the heap.

## Tests

| Variant | Tested, on Linux, macOS and Windows |
|---|---|
| `generational` | all test suites; with assertions and small heaps the ga68 test suite, `tests/c`, the modules and the parallel clauses |
| `parallel-generational`, `parallel` | with assertions and small heaps: `tests/c` and the parallel clauses; the command `a68c` |

## Measurements

All variants ran in turns, so that a processor that gets slower when it is warm
affects all of them, with nothing else running. The values are medians. They
are relative to `stack-conservative-mmc`; smaller is better. "1 thread" is
`A68_GC=parallelism=1`. All variants of a program printed the same.

**Linux (x64), 28 programs:** the 20 of the table in the README, which have
little live data, and eight larger ones, two of them with parallel clauses.
Geometric means, still with a slower write barrier:

| | `parallel` | `parallel`, 1 thread | `generational` | `parallel-generational` |
|---|---|---|---|---|
| time, 20 programs | 0.99 | 1.01 | 1.01 | 1.02 |
| time, 8 larger programs | 0.73 | 0.81 | 0.44 | 0.44 |
| time, all | 0.91 | 0.95 | 0.79 | 0.80 |
| CPU time, all | 1.20 | 0.96 | 0.83 | 0.93 |
| heap, all | 0.99 | 0.99 | 1.21 | 1.21 |

**Windows (x64), the programs for which the variants differ most**, with the
present write barrier:

| Program | `parallel` | `parallel`, 1 thread | `generational` | `parallel-generational` |
|---|---|---|---|---|
| many old objects and much garbage | 0.49 | 0.53 | 0.10 | 0.09 |
| large binary trees | 0.41 | 0.59 | 0.21 | 0.18 |
| large hash maps | 2.01 | 1.08 | 0.98 | 1.43 |
| `gc-search-tree` | 1.13 | 1.01 | 1.09 | 1.06 |
| large search tree | 1.02 | 1.01 | 1.26 | 1.29 |
| trees in parallel clauses | 0.90 | 0.97 | 1.31 | 1.26 |
| geometric mean of 10 programs | 0.84 | 0.84 | 0.56 | 0.57 |

- **Heap:** the generational variants let it grow more, for the large binary
  trees to about three times the size. A part of their gain comes from that.
- **Longest pause** for the large binary trees: 102 ms with `generational`, 23 ms
  with `parallel-generational`.
- **CPU time:** for the large hash maps `parallel` needs about seven times as much
  as `stack-conservative-mmc`. The cause is not known.

## Why `generational` is the default

- It has the best mean, is up to ten times as fast with many old objects, and
  for most other programs there is little difference.
- `parallel-generational` is not faster on average, needs more CPU time, and is
  slower for the large hash maps.
- The price: a program that keeps changing references in old objects, as the
  large search tree, takes about a quarter longer, and a program can need more
  memory. `--gc=parallel` is for these.
