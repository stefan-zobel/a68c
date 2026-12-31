# The garbage collectors of the C back end

The runtime of a68c uses the collector `mmc` of
[Whippet](https://github.com/stefan-zobel/whippet/tree/windows_macos). `mmc`
has several variants, which are chosen when the runtime is built
(`-DA68_COLLECTOR=...`, see the README). This page describes the variants, how
to compare them, and the measurements. The default is
`stack-conservative-mmc`; **which variant a release should use is still open**.

## Variants

| Collector | Collects with | Collects | Price |
|---|---|---|---|
| `stack-conservative-mmc` | one thread | the whole heap | the longest pauses with a large heap |
| `stack-conservative-parallel-mmc` | several threads | the whole heap | more CPU time; little gain with a small heap |
| `stack-conservative-generational-mmc` | one thread | mostly the new objects | a write barrier for every reference that is stored in an object, even if nothing is collected |
| `stack-conservative-parallel-generational-mmc` | several threads | mostly the new objects | both |

All of them stop the program during a collection.

### When the variant is chosen

| When | What can be chosen |
|---|---|
| when a program is compiled (C compiler and linker) | the variant |
| when the compiled program starts (`A68_GC`, see below) | the size of the heap and how it grows; for the parallel variants the number of threads |

The variant cannot be chosen when a program starts, as with a JVM, which
generates the machine code only then: allocation and the write barrier are
compiled into the program. Without the write barrier a generational collector
would miss objects that are alive.

The C code that a68c makes is the same for all variants. Only the headers and
the libraries of the runtime differ. So a release could have the libraries of
several variants, one of them as the default, and an option to select another
one. A program with a parallel variant collects with one thread if it is started
with `A68_GC=parallelism=1`.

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

| Collector | Tested |
|---|---|
| `stack-conservative-mmc` | all test suites, on Linux, macOS and Windows |
| `stack-conservative-parallel-generational-mmc` | with assertions and small heaps: the ga68 test suite and `tests/c`, on the same systems |
| the other two | only the programs with parallel clauses, on Linux |

## How to choose the default

1. **Programs:** the 20 of the table in the README, some with much live data,
   and some with parallel clauses.
2. **Values:** elapsed time, CPU time, the longest pause and the size of the
   heap.
3. **Method:** all variants in turns, so that a processor that gets slower when
   it is warm affects all of them, with nothing else running; the median of
   several runs, and the spread.
4. **Rule:** the variant with the best geometric mean of the elapsed times,
   unless a program is clearly slower with it than with
   `stack-conservative-mmc`: for a default an outlier matters more than a few
   percent on average.
5. **Condition:** it passes all test suites on all three systems.

## Measurements

There is no complete comparison yet. The only measurement of the variants is an
early one, before the compiler was changed to make far fewer objects, so it
shows tendencies at most. Seconds, medians, on Linux (x64):

| Program | mmc | parallel | generational |
|---|---|---|---|
| `binary-trees` | 0.70 | 0.43 | |
| `gc-graph` | 1.25 | 0.95 | |
| `gc-search-tree` | 0.57 | | 1.20 |

For the other programs of that measurement the generational variant was a
little faster than `stack-conservative-mmc`.

## Decision

Open.
