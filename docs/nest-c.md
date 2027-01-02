# C functions and variables: `nest C`

The C back end (a68c) compiles the formal holes for C of ga68. The JVM back
end does not support them; it has `nest Java` instead
([java-modules.md](https://github.com/stefan-zobel/a68j/blob/master/docs/java-modules.md)).

```
begin
   proc (long real) long real cube_root = nest C "cbrt";
   ref int counter = nest C "&my_counter";
   counter +:= 1;
   puts (fixed (cube_root (long 27.0), 0, 3) + "'n")
end
```

The string names a C function or variable. The mode comes from the context,
and the compiler cannot check that it fits: a wrong mode is an error that only
shows when the program runs, or not at all. A name that the linker does not
find is an error of the linker.

C files, object files and libraries are given to `a68c` with the program:

```sh
a68c program.a68 helper.c -lz -o program
```

Directories named with `-I` are also searched for the headers of the C files.
Warnings of the C compiler are switched off; to see them, compile the C file
separately and give `a68c` the object file.

## Functions

A hole of a procedure mode is a C function with these types:

| Algol 68 | C |
|---|---|
| `void` | `void` (result) |
| `bool` | `_Bool` |
| `char` | `uint32_t`, the code point |
| `int`, `short int`, `short short int` | `int32_t`, `int16_t`, `int8_t` |
| `long int`, `long long int` | `int64_t` |
| `bits`, `short bits`, `short short bits` | `uint32_t`, `uint16_t`, `uint8_t` |
| `long bits`, `long long bits` | `uint64_t` |
| `real`, `long real` | `float`, `double` |
| `ref` to `int`, `bits`, `char`, `real` or a longer one of them | a pointer to the C type; `nil` is a null pointer |
| `string` (parameter) | three parameters: `uint32_t *s, size_t length, size_t stride` |
| `string` (result) | two parameters at the end: `uint32_t **result, size_t *length` |
| `struct (...)` | the C structure with the same fields in the same order, passed and returned by value |
| `ref struct (...)` (parameter) | a pointer to such a C structure; `nil` is a null pointer |
| `[] T` (parameter) | three parameters: `T *s, size_t length, size_t stride` |
| `[] T` (result) | two parameters at the end: `T **result, size_t *length` |
| `ref [] T` (result) | the same two parameters; the name refers to the elements in C, and is `nil` for a null pointer |
| `proc (...) ...` (parameter) | a pointer to a C function, which is valid until the function that gets it returns |

`long int` has 64 bits on every system. The C type `long` has only 32 bits on
Windows, so write `int64_t` or `long long` in C.

**Strings** are passed as ga68 does it: code points, not UTF-8, and without a
zero at the end. Character `i` is at `(char *)s + i * stride`; the characters
need not lie one after the other (`m[,1]`). C functions that take a `char *`,
such as `getenv`, need a small C function around them.

For a result the C function sets `*result` and `*length`. a68c copies the
characters and does not free them, so they can be in a static array; memory
from `malloc` stays allocated unless the C code frees it later.

A procedure or operator that is declared with a hole is called directly,
without a procedure value. It can also be used as a value.

## Structures

```
mode Point = struct (int x, y);
proc (Point) Point mirror = nest C "mirror";
proc (ref Point, int) void scale = nest C "scale";
```

```c
struct point { int x, y; };
struct point mirror(struct point p);
void scale(struct point *p, int factor);
```

The fields can have the modes of the first rows of the table, from `bool` to
`long real`, and can be structures of such fields themselves. The C structure
must declare the same fields in the same order; the C compiler then lays it out
as it does for the C code, with the same gaps between the fields.

A structure is always copied, because a68c stores it in another way than C
does. For a parameter of a mode `ref struct (...)` the C function gets a
pointer to a copy, and when it returns all fields are copied back to the
structure that the name refers to. The pointer is not valid after that.

## Rows

```
proc ([] long real) long real sum = nest C "sum";
proc (int) [] int primes = nest C "primes";
```

```c
double sum(double *s, size_t length, size_t stride);
void primes(int n, int **result, size_t *length);
```

Rows have one dimension, and their elements have one of the plain modes of the
table or are structures as above. They are passed as strings are: element `i`
is at `(char *)s + i * stride`, the bounds are not passed, and an empty row has
the length 0.

- The elements of the modes `bool`, `short int`, `short short int`,
  `short bits` and `short short bits` have a stride of 4 bytes or more, not the
  size of their C type.
- The C function gets the elements themselves and can change them, unless the
  row is a copy. It is one when a68c copies the row for the call, as it does
  for most slices, and when the elements are structures. So do not rely on
  changes; pass a `ref` to a structure instead.
- For a result the C function sets `*result` and `*length`. a68c copies the
  elements, which lie one after the other there, to a new row `[1 : length]`
  and does not free them.

### Names of rows

```
proc (int) ref [] long real buffer = nest C "buffer";
ref [] long real b = buffer (1000);
b[3] := long 1.5
```

```c
void buffer(int n, double **result, size_t *length);
```

The result is the name of a row `[1 : length]` whose elements stay where the C
function has them. Nothing is copied: C sees what is assigned to the elements,
and the program sees what C stores there. If the function leaves `*result`
alone or sets it to a null pointer, the name is `nil`.

- The elements can have the modes `int`, `bits`, `char`, `real` and the longer
  ones of them. a68c stores the others in another way than C does, so a name
  cannot refer to them in C.
- Slices and the names of elements (`b[2:5]`, `b[3]`) refer to the memory of C
  too.
- As an argument for a parameter `[] T` the row is a value, as always: the
  function gets a copy.
- An access to an element takes longer than for other rows, in simple loops two
  to three times as long. If the elements are read often, copy them first
  (`[] long real v = b`).

## Procedures

```
proc (ref int, long bits, long bits, proc (ref int, ref int) int) void qsort = nest C "qsort";
[5] int a := (3, 1, 5, 2, 4);
qsort (a[1], long 16r5, long 16r4,
       (ref int x, ref int y) int: (x < y | -1 |: x > y | 1 | 0))
```

A parameter of a procedure mode is a pointer to a C function, with the types
of the table above. Every procedure can be the argument: a local one that uses
the variables around it, a routine text, a partial parametrization or a
formal hole itself. It can call C functions that call procedures again.

- **The pointer is valid until the C function that got it returns.** C must
  not keep it for later. To register a handler and then wait for events, write
  a C function that does both. A call that comes too late is usually reported
  as an error when the program runs, but it can also reach another procedure
  that was passed since.
- The parameters of the procedure can have the plain modes, `struct (...)`,
  `ref struct (...)` and the modes `ref` of the table; the result can have the
  same modes but `ref struct (...)`, or `void`. Strings, rows and procedures
  are neither.
- A name that the procedure gets refers to the memory of C, and must not be
  used after that is gone. For `ref struct (...)` it refers to a copy, whose
  fields are copied back to the C structure when the procedure returns.
- At most 64 procedures of the same mode can be passed at a time. This only
  matters when calls through C are nested deeply.
- A procedure can jump to a label outside. This leaves the C functions in
  between as `longjmp` does: they do not free their memory or unlock their
  locks. Do not jump over C++ code that has destructors to run.
- C code can also leave a procedure with `longjmp`. Procedures that the same C
  function calls after that must not jump to labels outside of themselves.
- C must call the procedure in the thread that called the C function, or in
  another one that the program itself started with `-fpar-threads`. A call in
  a thread that the C code started is an error when the program runs.

A call from C takes about 7 ns longer than one of a C function, and a name as
a parameter is a new object each time: sorting a million numbers with `qsort`
took six times as long as with a comparison in C.

## Waiting

In a program with `-fpar-threads`, all units must stop when the garbage
collector runs. A unit in a C function only stops when the function returns. If
the function waits, for a connection or for input, the other units wait with it
as soon as one of them needs the collector, and if the function waits for one of
these units, the program hangs. So C code waits in a call of `a68_wait`:

```
proc (int) int accept_connection = nest C "accept_connection";
```

```c
#include <a68c.h>
#include <sys/socket.h>

struct request { int listener, result; };

static void wait_for_connection(void *data) {
  struct request *r = data;
  r->result = accept(r->listener, 0, 0);
}

int accept_connection(int listener) {
  struct request r = {listener, -1};
  a68_wait(wait_for_connection, &r);
  return r.result;
}
```

`a68_wait (f, data)` calls `f (data)`, and the collector can run during this
call. `a68c` finds the header `a68c.h` by itself.

- `f` can use the memory that the C function got as arguments: strings, rows
  and the objects of names stay where they are.
- What the program has written with `puts` appears before it waits.
- `f` must not call procedures of the program, which is an error when the
  program runs, and must not be left with `longjmp`. Do both after `a68_wait`.
- Use it only for what can take long. The call takes a lock that all threads
  share, so it does not pay for short functions.
- When another unit jumps out of the parallel clause, `f` is not interrupted:
  the clause ends when it has returned.
- Without `-fpar-threads`, and in a thread that the C code started, `a68_wait`
  only calls `f`.

The same C file works with ga68 if it defines the function itself there:

```c
#if __has_include(<a68c.h>)
#include <a68c.h>
#else
static void a68_wait(void (*f)(void *), void *data) { f(data); }
#endif
```

## Variables

- `int n = nest C "n"` is the value that the C variable has when the
  declaration is elaborated. This also works for a structure.
- `ref int n = nest C "&n"` is the name of the variable: it can be assigned to,
  and it sees what C stores there.
- `ref int p = nest C "p"` is the name of what the C pointer `p` points to when
  the declaration is elaborated, or `nil`.

## Memory

- A pointer that a C function gets is valid until the function returns. It must
  not be kept: the garbage collector moves objects. This also holds when the
  function calls procedures that allocate memory.
- Names of C variables can be stored anywhere. The memory they refer to must
  stay allocated in C.
- With `-fpar-threads` a collection waits until the running C functions have
  returned. A function that waits for long must do this with
  [`a68_wait`](#waiting), or it holds up the other threads.

## Not supported

The compiler reports these:

- procedures as results, as fields, and as parameters or results of procedures
  that C calls;
- `ref struct (...)` as the result of a procedure that C calls;
- `ref` to `bool`, to the short modes and to names;
- the name of a structure as a result or as a C variable (`nest C "&v"` with a
  mode `ref struct (...)`);
- fields that are names, procedures, strings, rows or united values;
- `string` in other places than the ones above;
- rows with more dimensions, `flex` rows, rows of rows, and rows as C variables
  or as fields;
- names of rows in other places than as a result, and as a result those of rows
  of structures, `bool` and the short modes, and `ref string`;
- united modes.

ga68 passes structures in the same way, and since December 2026 rows as well.
It accepts `ref string` and the name of a row with any of the elements above as
a result, of which a68c only has the ones named there. Procedures are passed in
the same way; in ga68 C can keep the pointer for a procedure that is declared
in the outermost range.
