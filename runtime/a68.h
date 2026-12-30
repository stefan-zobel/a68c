/* a68c runtime of the C back end: the interface for the generated code.
 *
 * Copyright (C) 2026 The a68c authors
 * SPDX-License-Identifier: GPL-3.0-or-later WITH GCC-exception-3.1
 *
 * This file is part of a68c. It is licensed under the GNU General Public
 * License, version 3 or later. Under Section 7 of GPL version 3, you are
 * granted additional permissions described in the GCC Runtime Library
 * Exception, version 3.1, as published by the Free Software Foundation; see
 * the files COPYING and COPYING.RUNTIME.
 *
 * Additional permission under GNU GPL version 3 section 7: for this file, a
 * Compilation Process done with a68c, alone or with other GPL-compatible
 * software, is an Eligible Compilation Process in the sense of the GCC
 * Runtime Library Exception, version 3.1.
 */

/* The runtime of compiled Algol 68 programs: what the generated C code uses.

   The generated code is compiled with GCC or Clang.  Only the types with a
   fixed size are used, as "long" has 32 bits on Windows and 64 bits
   elsewhere, and signed overflow wraps by way of the unsigned types. */

#ifndef A68_H
#define A68_H

#include "a68_config.h"

#include <math.h>
#include <string.h>

#include "gc-api.h"
#include "gc-allocate.h"
#include "gc-barrier.h"
#include "gc-safepoint.h"

#include "a68_object.h"

#ifdef __cplusplus
extern "C" {
#endif

#define A68_NORETURN __attribute__((noreturn, noinline, cold))
#define A68_INLINE static inline __attribute__((unused))
#define A68_UNLIKELY(e) __builtin_expect(!!(e), 0)

typedef struct gc_mutator a68_mut;
typedef a68_obj *a68_ref;

/* The particular program, defined by the generated code. */
void a68_program(a68_mut *mut);

/* --- Errors and the end of the program ---------------------------------- */

A68_NORETURN void a68_exit(int status);
A68_NORETURN void a68_error(const char *file, int line, const char *text);
A68_NORETURN void a68_nil(const char *file, int line);
A68_NORETURN void a68_assert_failure(const char *file, int line);
A68_NORETURN void a68_bad_char(int32_t c, const char *file, int line);
A68_NORETURN void a68_bad_elem(int32_t i, const char *file, int line);
/* A division that raises SIGFPE in C. */
A68_NORETURN void a68_division_error(void);
/* A call of a procedure without a value. */
A68_NORETURN void a68_no_procedure(void);

/* --- Descriptors that all programs share -------------------------------- */

extern const a68_desc a68_plain_cell; /* a location without a pointer */
extern const a68_desc a68_pointer_cell;
extern const a68_desc a68_field_name;
extern const a68_desc a68_proc_desc;

/* --- Objects -------------------------------------------------------------

   The collector scans the stack and the registers conservatively, so
   pointers in local variables need no care: their objects stay alive and
   don't move.  A pointer that is stored in an object must go through
   a68_store, unless nothing was allocated since that object was. */

A68_INLINE a68_obj *a68_new(a68_mut *mut, const a68_desc *desc) {
  a68_obj *obj = (a68_obj *)gc_allocate(
      mut, desc->size,
      desc->npointers ? GC_ALLOCATION_TAGGED
                      : GC_ALLOCATION_TAGGED_POINTERLESS);
  obj->header = (uintptr_t)desc | A68_LIVE;
  return obj; /* the slots are zero */
}

A68_INLINE const a68_desc *a68_desc_of(const a68_obj *obj) {
  return a68_header_desc(obj->header);
}

A68_INLINE void a68_store(a68_mut *mut, a68_obj *obj, a68_slot *slot,
                          void *value) {
  if (value)
    gc_write_barrier(mut, gc_ref_from_heap_object(obj), a68_desc_of(obj)->size,
                     gc_edge(&slot->p), gc_ref_from_heap_object(value));
  slot->p = value;
}

/* A structure with the value SKIP. */
a68_obj *a68_skip_struct(a68_mut *mut, const a68_desc *desc);
/* A copy of a structure with its parts. */
a68_obj *a68_copy_struct(a68_mut *mut, const a68_obj *from);
/* Store a structure in another one of the same mode; both keep their parts. */
void a68_assign_struct(a68_mut *mut, a68_obj *to, const a68_obj *from);

A68_INLINE a68_obj *a68_proc(a68_mut *mut, void *code, a68_obj *env) {
  a68_obj *obj = a68_new(mut, &a68_proc_desc);
  obj->s[0].p = code;
  obj->s[1].p = env;
  return obj;
}

A68_INLINE a68_obj *a68_callee(a68_obj *proc) {
  if (A68_UNLIKELY(!proc))
    a68_no_procedure();
  return proc;
}

/* --- Names --------------------------------------------------------------- */

A68_INLINE a68_obj *a68_check(a68_obj *name, const char *file, int line) {
  if (A68_UNLIKELY(!name))
    a68_nil(file, line);
  return name;
}

A68_INLINE int a68_is_field_name(const a68_obj *name) {
  return name->header == ((uintptr_t)&a68_field_name | A68_LIVE);
}

/* The name of field I of the structure OBJ (for a field that is not a
   structure). */
A68_INLINE a68_obj *a68_field(a68_mut *mut, a68_obj *obj, int32_t i) {
  a68_obj *name = a68_new(mut, &a68_field_name);
  name->s[0].p = obj;
  name->s[1].i = i;
  return name;
}

/* The object and the slot that NAME refers to (not for structures). */
A68_INLINE a68_obj *a68_base(a68_obj *name, const char *file, int line) {
  a68_check(name, file, line);
  return a68_is_field_name(name) ? (a68_obj *)name->s[0].p : name;
}

A68_INLINE a68_slot *a68_at(a68_obj *name, const char *file, int line) {
  a68_check(name, file, line);
  return a68_is_field_name(name)
             ? &((a68_obj *)name->s[0].p)->s[name->s[1].i]
             : &name->s[0];
}

A68_INLINE int32_t a68_is_same(const a68_obj *a, const a68_obj *b) {
  if (a == b)
    return 1;
  return a && b && a68_is_field_name(a) && a68_is_field_name(b) &&
         a->s[0].p == b->s[0].p && a->s[1].i == b->s[1].i;
}

/* --- Safepoints ----------------------------------------------------------

   A loop that allocates nothing must still stop when another thread needs to
   collect garbage. */

extern int *a68_stop_flag;

A68_INLINE void a68_safepoint(a68_mut *mut) {
  if (A68_UNLIKELY(gc_atomic_load_relaxed(a68_stop_flag)))
    gc_safepoint_slow(mut);
}

/* --- Integers ------------------------------------------------------------- */

A68_INLINE int32_t a68_add_i(int32_t a, int32_t b) {
  return (int32_t)((uint32_t)a + (uint32_t)b);
}
A68_INLINE int32_t a68_sub_i(int32_t a, int32_t b) {
  return (int32_t)((uint32_t)a - (uint32_t)b);
}
A68_INLINE int32_t a68_mul_i(int32_t a, int32_t b) {
  return (int32_t)((uint32_t)a * (uint32_t)b);
}
A68_INLINE int64_t a68_add_l(int64_t a, int64_t b) {
  return (int64_t)((uint64_t)a + (uint64_t)b);
}
A68_INLINE int64_t a68_sub_l(int64_t a, int64_t b) {
  return (int64_t)((uint64_t)a - (uint64_t)b);
}
A68_INLINE int64_t a68_mul_l(int64_t a, int64_t b) {
  return (int64_t)((uint64_t)a * (uint64_t)b);
}
A68_INLINE int32_t a68_abs_i(int32_t a) { return a < 0 ? a68_sub_i(0, a) : a; }
A68_INLINE int64_t a68_abs_l(int64_t a) { return a < 0 ? a68_sub_l(0, a) : a; }

/* OVER truncates; MOD is never negative. */
A68_INLINE int32_t a68_over_i(int32_t a, int32_t b) {
  if (A68_UNLIKELY(b == 0 || (b == -1 && a == INT32_MIN)))
    a68_division_error();
  return a / b;
}
A68_INLINE int64_t a68_over_l(int64_t a, int64_t b) {
  if (A68_UNLIKELY(b == 0 || (b == -1 && a == INT64_MIN)))
    a68_division_error();
  return a / b;
}
A68_INLINE int32_t a68_mod_i(int32_t a, int32_t b) {
  if (A68_UNLIKELY(b == 0 || (b == -1 && a == INT32_MIN)))
    a68_division_error();
  int32_t r = a % b;
  return r < 0 ? (b < 0 ? a68_sub_i(r, b) : r + b) : r;
}
A68_INLINE int64_t a68_mod_l(int64_t a, int64_t b) {
  if (A68_UNLIKELY(b == 0 || (b == -1 && a == INT64_MIN)))
    a68_division_error();
  int64_t r = a % b;
  return r < 0 ? (b < 0 ? a68_sub_l(r, b) : r + b) : r;
}

/* A to the power B; 1 if B is negative. */
A68_INLINE int64_t a68_pow_l(int64_t a, int32_t b) {
  uint64_t r = 1, x = (uint64_t)a;
  for (; b > 0; b >>= 1, x *= x)
    if (b & 1)
      r *= x;
  return (int64_t)r;
}

/* SHORTEN saturates. */
A68_INLINE int64_t a68_clamp(int64_t a, int64_t lo, int64_t hi) {
  return a < lo ? lo : a > hi ? hi : a;
}

/* --- Bits ----------------------------------------------------------------- */

/* Shift the WIDTH bits of A to the left, or to the right if N is negative. */
A68_INLINE uint64_t a68_shift(uint64_t a, int64_t n, int width) {
  uint64_t mask = width == 64 ? UINT64_MAX : ((uint64_t)1 << width) - 1;
  if (n >= width || n <= -width)
    return 0;
  a &= mask;
  return n >= 0 ? (a << n) & mask : a >> -n;
}

/* ELEM numbers the bits from 1, the most significant one. */
A68_INLINE int32_t a68_elem(int32_t i, uint64_t a, int width,
                            const char *file, int line) {
  if (A68_UNLIKELY(i < 1 || i > width))
    a68_bad_elem(i, file, line);
  return (int32_t)(a >> (width - i) & 1);
}

/* SET, CLEAR and TEST number them from 0, the least significant one. */
A68_INLINE uint64_t a68_bit(int32_t i, int width) {
  return i >= 0 && i < width ? (uint64_t)1 << i : 0;
}

/* --- Characters ----------------------------------------------------------- */

A68_INLINE int32_t a68_repr(int32_t c, const char *file, int line) {
  if (A68_UNLIKELY(!((c >= 0 && c < 0xd800) || (c >= 0xe000 && c < 0x110000))))
    a68_bad_char(c, file, line);
  return c;
}

/* --- Reals ---------------------------------------------------------------- */

/* Conversions that saturate, the same on all processors. */
A68_INLINE int32_t a68_to_i(double d) {
  return d != d ? 0 : d >= 2147483647.0 ? INT32_MAX
         : d <= -2147483648.0 ? INT32_MIN : (int32_t)d;
}
A68_INLINE int64_t a68_to_l(double d) {
  return d != d ? 0 : d >= 9223372036854775808.0 ? INT64_MAX
         : d <= -9223372036854775808.0 ? INT64_MIN : (int64_t)d;
}

/* --- Output (the POSIX prelude) ------------------------------------------- */

void a68_puts(const char *text, size_t length); /* UTF-8 */
int32_t a68_putchar(int32_t c);

#ifdef __cplusplus
}
#endif

#endif
