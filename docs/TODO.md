# TODO: ideas for later

What is not planned yet. Formatted transput has a file of its own:
[`TODO-formats.md`](TODO-formats.md).

## From ga68 after the state of the front end

[`PORTING.md`](PORTING.md), section 10, says which state of ga68 the front
end follows and what was taken over later. These changes of ga68 are newer
and put off for now.

### The brackets of the pragmat: `[| ... |]` instead of `[[ ... ]]`

In the default stropping regime the scanner reads `]]` as the end of a
pragmat and `[[` as its begin, wherever they stand. So nested subscripts are
not accepted without a space:

| Text | Result |
|---|---|
| `a[b[2]]` | error: unexpected close symbol, check for missing matching ']' |
| `a[b[2] ]` | accepted |
| `m[i[1]][i[2]]` | the same error |
| `a[[] int (b)[1]]` | error: unrecognized pragmat '' |

With `-fstropping=upper` there is no such pragmat, and all of them are
accepted. The module `Genie_Formats` (`backend/lib/genieformats.a68`) writes
`a[b[i] ]` for this reason.

ga68 had the same defect. It was reported on its mailing list on 2026-12-27
(<https://gcc.gnu.org/pipermail/algol68/2026-December/002073.html>), and since
commit 90405f4f777d of 2026-12-28 the brackets are `[|` and `|]`: `[` begins
a pragmat only before `|`, `]` is always a symbol of its own, and `|]` ends a
pragmat only in the default stropping regime without `-std=algol68`. The
representation can still change until GCC 17 is released.

What a change touches here:

- the keywords and three places of the scanner, in both compilers;
- the programs that use `[[include ...]]` (`tests/extra/include-1.a68`,
  `tests/extra/include/lib/sum.a68`, `tests/options/include-invalid-name.a68`,
  `tests/options/include-tilde.a68`) and the copies of ga68 tests that do;
- `docs/editor.md`, `docs/ga68-bug-reports.md` and `tools/gen_tmlanguage.py`;
- programs with the old brackets are not accepted any more, unless both
  forms are.

### Extensions of GNU: possible later

- The operator `WORDEN` (ga68 commit 9ad9f7f18): from `SIZETY int`, `real`
  and `bits` to the word modes. It was left out because it is only useful
  together with `nest C`, which the C back end now has. Alone it is of
  little use: the word modes are no modes of formal holes for C yet, and
  there is no way back from them.
- The operators `ISNAN` and `ISINF` for the real and complex modes (ga68
  commit 14a576f7d6cd, in its module `GNU`).
- The power of `word compl` with an integral exponent (the same commit).
  The powers of `compl`, `long compl` and `long long compl` are there.

## Formal holes for C

- Procedures that C can keep and call later, for functions such as `atexit`.
  Now the pointer is valid until the C function returns
  ([`nest-c.md`](nest-c.md)). In ga68 a procedure of the outermost range has
  no environment, so its pointer stays valid. Here such a procedure would keep
  its entry until the end of the program, and its environment would be a root
  of the garbage collector.
- Calls of procedures in threads that the C code started. The thread would
  have to become one of the collector, and the one that waits for it in C must
  not hold up a collection.
- The name of a C structure: as the result of a C function and as a C
  variable (`nest C "&v"`).
- The name of a row of structures, truth values or short modes as the result
  of a C function, which ga68 accepts (commit 65211df70b37). Its elements have
  the layout of C, so this needs the same new kind of names.
