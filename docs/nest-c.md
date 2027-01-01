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

## Variables

- `int n = nest C "n"` is the value that the C variable has when the
  declaration is elaborated.
- `ref int n = nest C "&n"` is the name of the variable: it can be assigned to,
  and it sees what C stores there.
- `ref int p = nest C "p"` is the name of what the C pointer `p` points to when
  the declaration is elaborated, or `nil`.

## Memory

- A pointer that a C function gets is valid until the function returns. It must
  not be kept: the garbage collector moves objects.
- Names of C variables can be stored anywhere. The memory they refer to must
  stay allocated in C.
- With `-fpar-threads` a collection waits until the running C functions have
  returned. A function that waits for long holds up the other threads.

## Not supported

The compiler reports these: procedures as parameters or results, structures,
`string` in other places than the ones above, and `ref` to `bool`, to the short
modes, to structures and to names. Rows are not possible, as ga68 allows no
such formal holes.
