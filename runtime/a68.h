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
#include <setjmp.h>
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

/* Runs the particular program with the arguments of the function main, and
   ends the process.  The function main of the runtime calls it; a program
   with a function main of its own can call it instead. */
int a68_main(int argc, char **argv);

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
extern const a68_desc a68_stack_cell; /* a location on the stack */
extern const a68_desc a68_field_name;
extern const a68_desc a68_elem_name;
extern const a68_desc a68_proc_desc;
extern const a68_desc a68_no_value; /* a united value without any, tag -1 */
extern const a68_desc a68_ints; /* elements of 4 bytes: INT, CHAR, REAL ... */
extern const a68_desc a68_longs; /* elements of 8 bytes */
extern const a68_desc a68_row_1; /* a row of one dimension */
extern const a68_desc a68_pointers; /* names and procedures */
extern const a68_desc a68_strings; /* elements of rows of strings */
extern const a68_desc a68_parts; /* the row of the parts of an item */

/* --- The collector -------------------------------------------------------

   Each object file refers to a variable whose name has the variant of the
   collector that it was compiled for, and the runtime defines only its own
   one.  So files for different variants cannot be linked together, and a68c
   can tell which variant an object file is for. */

extern const char A68_COLLECTOR_NAME;
static const char *const a68_collector_used __attribute__((used)) =
    &A68_COLLECTOR_NAME;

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

/* The location of a variable whose name is never stored; the names of other
   locations and these can be arguments of the same routine. */
typedef struct a68_cell {
  uintptr_t header;
  a68_slot s[1];
} a68_cell;

#define A68_STACK_CELL(value)                                                \
  {(uintptr_t)&a68_stack_cell | A68_LIVE, {{.l = (value)}}}

A68_INLINE int a68_is_stack_cell(const a68_obj *name) {
  return name->header == ((uintptr_t)&a68_stack_cell | A68_LIVE);
}

#if GC_GENERATIONAL
/* The addresses of the small objects, which never change. */
extern uintptr_t a68_small_objects, a68_small_objects_size;

/* Whether OBJ is a small object that was allocated since the last
   collection: the usual case, which needs no write barrier. */
A68_INLINE int a68_is_young(const a68_obj *obj) {
  uintptr_t addr = (uintptr_t)obj;
  uintptr_t low = gc_allocator_alloc_table_alignment() - 1;
  if (addr - a68_small_objects >= a68_small_objects_size)
    return 0;
  const uint8_t *table = (const uint8_t *)(addr & ~low);
  uint8_t byte = gc_atomic_load_relaxed(
      &table[(addr & low) / gc_allocator_small_granule_size()]);
  return (byte & gc_old_generation_check_small_object_alloc_table_tag_mask())
         == gc_old_generation_check_small_object_alloc_table_young_tag();
}

/* The write barrier for all objects. */
void a68_barrier(a68_mut *mut, a68_obj *obj, a68_slot *slot, void *value);
#endif

A68_INLINE void a68_store(a68_mut *mut, a68_obj *obj, a68_slot *slot,
                          void *value) {
#if GC_DEBUG
  if (value && a68_is_stack_cell((a68_obj *)value))
    __builtin_trap(); /* nothing in the heap may refer to the stack */
#endif
#if GC_GENERATIONAL
  if (slot->p == value)
    return; /* often, and the barrier has seen it */
  if (value && A68_UNLIKELY(!a68_is_young(obj)))
    a68_barrier(mut, obj, slot, value);
#endif
  slot->p = value;
}

/* A structure with the value SKIP. */
a68_obj *a68_skip_struct(a68_mut *mut, const a68_desc *desc);
/* A structure without rows that is filled with zeroes, as by a generator. */
a68_obj *a68_zero_struct(a68_mut *mut, const a68_desc *desc);
/* A copy of a structure with its parts. */
a68_obj *a68_copy_struct(a68_mut *mut, const a68_obj *from);
/* A copy of a united value, if it has a part. */
a68_obj *a68_copy_union(a68_mut *mut, a68_obj *from);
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

A68_INLINE int a68_is_elem_name(const a68_obj *name) {
  return name->header == ((uintptr_t)&a68_elem_name | A68_LIVE);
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
  return a68_is_field_name(name) || a68_is_elem_name(name)
             ? (a68_obj *)name->s[0].p : name;
}

A68_INLINE void *a68_at(a68_obj *name, const char *file, int line) {
  a68_check(name, file, line);
  if (a68_is_field_name(name))
    return &((a68_obj *)name->s[0].p)->s[name->s[1].l];
  if (a68_is_elem_name(name)) {
    a68_obj *elements = (a68_obj *)name->s[0].p;
    return a68_element(elements, name->s[1].l, a68_desc_of(elements)->elem);
  }
  return &name->s[0];
}

/* Store VALUE in the location that NAME refers to, which may be on the stack:
   the collector must not see its address, so it gets no write barrier. */
A68_INLINE void a68_store_place(a68_mut *mut, a68_obj *name, void *value,
                                const char *file, int line) {
  a68_check(name, file, line);
  if (a68_is_stack_cell(name))
    name->s[0].p = value;
  else
    a68_store(mut, a68_base(name, file, line),
              (a68_slot *)a68_at(name, file, line), value);
}

A68_INLINE int32_t a68_is_same(const a68_obj *a, const a68_obj *b) {
  if (a == b)
    return 1;
  return a && b && a->header == b->header &&
         (a68_is_field_name(a) || a68_is_elem_name(a)) &&
         a->s[0].p == b->s[0].p && a->s[1].l == b->s[1].l;
}

/* --- Rows ----------------------------------------------------------------

   ELEM is the descriptor of the elements of a row of the mode in question.  A
   row with a path has elements of another kind. */

A68_NORETURN void a68_bad_bound(const a68_obj *row, int k, int64_t sub,
                                const char *file, int line);
A68_NORETURN void a68_bad_subscript(int64_t lwb, int64_t upb, int64_t sub,
                                    const char *file, int line);

/* Larger rows have elements of their own: then the collector does not look
   into them if they have no pointers. */
#define A68_MAX_JOINED_BYTES 1024

/* A joined row of N elements, which are zero.  The dimensions are not set. */
A68_INLINE a68_row *a68_joined_row(a68_mut *mut, const a68_desc *elem,
                                   int64_t n, int dims) {
  int64_t offset = a68_joined_offset(dims, elem->elem);
  a68_obj *obj = (a68_obj *)gc_allocate(
      mut, a68_elements_size(offset + n, elem->elem), GC_ALLOCATION_TAGGED);
  a68_row *row = (a68_row *)obj;
  row->header = (uintptr_t)elem | A68_LIVE | A68_JOINED;
  row->elements = obj;
  row->offset = (int32_t)offset;
  row->count = (uint32_t)n;
  row->dims = (uint16_t)dims;
  return row;
}

/* N elements, which are zero, with the descriptor ELEM. */
a68_obj *a68_new_elements(a68_mut *mut, const a68_desc *elem, int64_t n);

/* A new row; the elements are zero.  BOUNDS has DIMS pairs. */
a68_obj *a68_new_row(a68_mut *mut, const a68_desc *elem, int dims,
                     const int64_t *bounds);

/* The same; small rows of one dimension are allocated in line. */
A68_INLINE a68_obj *a68_make_row(a68_mut *mut, const a68_desc *elem, int dims,
                                 const int64_t *bounds) {
  if (dims == 1) {
    int64_t lwb = bounds[0], upb = bounds[1];
    int64_t n = upb < lwb ? 0 : upb - lwb + 1;
    if (n * elem->elem <= A68_MAX_JOINED_BYTES) {
      a68_row *row = a68_joined_row(mut, elem, n, 1);
      row->dim[0].lwb = (int32_t)lwb;
      row->dim[0].upb = (int32_t)upb;
      row->dim[0].stride = 1;
      return (a68_obj *)row;
    }
  }
  return a68_new_row(mut, elem, dims, bounds);
}
a68_obj *a68_empty_row(a68_mut *mut, const a68_desc *elem, int dims);
a68_obj *a68_copy_row(a68_mut *mut, a68_obj *row, const a68_desc *elem);
/* Store the elements of FROM, a row that nothing else uses, in those of TO,
   which must have the same bounds. */
void a68_assign_row(a68_mut *mut, a68_obj *to, a68_obj *from,
                    const a68_desc *elem, const char *file, int line);
/* The same for a row FROM that something else may hold. */
void a68_assign_shared_row(a68_mut *mut, a68_obj *to, a68_obj *from,
                           const a68_desc *elem, const char *file, int line);
/* An error unless ROW has the BOUNDS, pairs of a lower and an upper bound. */
void a68_check_bounds(const a68_obj *row, const int64_t *bounds,
                      const char *file, int line);
/* A row of the N rows ROWS, which must have the same bounds. */
a68_obj *a68_row_of_rows(a68_mut *mut, const a68_desc *elem, int n,
                         a68_obj **rows, const char *file, int line);
/* The row of the fields I of a row of structures. */
a68_obj *a68_select_row(a68_mut *mut, a68_obj *row, int i);
/* A row with a new first dimension [1 : 1]. */
a68_obj *a68_add_dim(a68_mut *mut, a68_obj *row);
/* The name of a row whose only element is what NAME refers to. */
a68_obj *a68_row_name(a68_mut *mut, a68_obj *name, int is_struct);
/* The name of a row with one more dimension than the one of NAME. */
a68_obj *a68_add_dim_name(a68_mut *mut, a68_obj *name);
a68_obj *a68_bits_row(a68_mut *mut, uint64_t bits, int width);
int32_t a68_elems(const a68_obj *row);
/* The index of element N, counted from 0, in the order of the subscripts. */
int64_t a68_nth_index(const a68_obj *row, int64_t n);
/* The row of the N items ITEMS.  The parts of an item that is straightened, an
   object with the descriptor a68_parts, take its place. */
a68_obj *a68_join_items(a68_mut *mut, const a68_desc *elem, int n,
                        a68_obj **items);
/* The item for a new row: a copy unless it is straightened. */
a68_obj *a68_own_item(a68_mut *mut, a68_obj *item);
/* The only element of ROW, a parameter of the frame g of a format text. */
int32_t a68_single_int(a68_obj *row, const char *file, int line);
/* An error unless a row with the bounds LWB and UPB can take a display of N
   elements. */
void a68_bad_count(int64_t lwb, int64_t upb, int64_t n, const char *file,
                   int line);
A68_INLINE void a68_check_count(int64_t lwb, int64_t upb, int64_t n,
                                const char *file, int line) {
  if (A68_UNLIKELY(lwb != 1 || upb != n))
    a68_bad_count(lwb, upb, n, file, line);
}

/* The bytes for a row of one dimension with up to N elements of SIZE bytes. */
#define A68_ROW_PLACE(n, size)                                               \
  (A68_SIZE(A68_ROW_SLOTS(1)) + 16 + ((size_t)(n) * (size) + 15 & ~(size_t)15))

/* The first element of the row in PLACE. */
#define A68_ROW_FIRST(place) ((place) + A68_SIZE(A68_ROW_SLOTS(1)) + 16)

/* Set N bytes at FIRST, the elements of a row on the stack, to zero.  Small
   rows of a known size are set in blocks: for the whole row GCC would use an
   instruction that takes long to start.  memset itself could be a checked
   library call for each block.  The room is a multiple of 16. */
A68_INLINE void a68_zero_elements(void *first, size_t n) {
  if (__builtin_constant_p(n) && n <= 1024) {
    char *p = (char *)first;
    size_t rest = (n + 15) & ~(size_t)15;
    for (; rest >= 64; rest -= 64, p += 64)
      __builtin_memset(p, 0, 64);
    if (rest & 32) {
      __builtin_memset(p, 0, 32);
      p += 32;
    }
    if (rest & 16)
      __builtin_memset(p, 0, 16);
  } else {
    memset(first, 0, n);
  }
}

/* A row [LWB : UPB] of elements without pointers, of SIZE bytes, that are
   zero.  It is in PLACE, on the stack, if that has ROOM for the elements,
   and must not be used after the block with PLACE. */
A68_INLINE a68_obj *a68_row_at(a68_mut *mut, void *place, int64_t room,
                               const a68_desc *elem, uint32_t size,
                               int64_t lwb, int64_t upb) {
  int64_t n = upb < lwb ? 0 : upb - lwb + 1;
  if (n > room) {
    int64_t bounds[2] = {lwb, upb};
    return a68_make_row(mut, elem, 1, bounds);
  }
  a68_row *row = (a68_row *)place;
  a68_obj *elements =
      (a68_obj *)((char *)place + A68_SIZE(A68_ROW_SLOTS(1)));
  row->header = (uintptr_t)&a68_row_1 | A68_LIVE;
  row->elements = elements;
  row->offset = 0;
  row->path = 0;
  row->spare = 0;
  row->dims = 1;
  row->count = 0;
  row->dim[0].lwb = (int32_t)lwb;
  row->dim[0].upb = (int32_t)upb;
  row->dim[0].stride = 1;
  elements->header = (uintptr_t)elem | A68_LIVE;
  elements->s[0].l = n;
  a68_zero_elements(&elements->s[1], (size_t)n * size);
  return (a68_obj *)row;
}

/* The place of the element with subscript SUB in a row [LWB : UPB] whose
   first element is at FIRST. */
A68_INLINE void *a68_fixed_elem(char *first, int64_t lwb, int64_t upb,
                                int32_t sub, uint32_t size, const char *file,
                                int line) {
  if (A68_UNLIKELY(sub < lwb || sub > upb))
    a68_bad_subscript(lwb, upb, sub, file, line);
  return first + (sub - lwb) * size;
}

A68_INLINE const a68_dim *a68_first_dimension(const a68_obj *row) {
  return &((const a68_row *)row)->dim[0];
}
/* Dimension K, counted from 1. */
const a68_dim *a68_dimension(const a68_obj *row, int32_t k, const char *file,
                             int line);

A68_INLINE int32_t a68_length(const a68_dim *d) {
  return d->upb < d->lwb ? 0 : (int32_t)((int64_t)d->upb - d->lwb + 1);
}

A68_INLINE a68_obj *a68_location(a68_mut *mut, a68_obj *value) {
  a68_obj *obj = a68_new(mut, &a68_pointer_cell);
  obj->s[0].p = value;
  return obj;
}

/* The index of subscript SUB in dimension K, relative to the offset. */
A68_INLINE int64_t a68_index(const a68_obj *row, int k, int32_t sub,
                             const char *file, int line) {
  const a68_dim *d = &((const a68_row *)row)->dim[k];
  if (A68_UNLIKELY(sub < d->lwb || sub > d->upb))
    a68_bad_bound(row, k, sub, file, line);
  return ((int64_t)sub - d->lwb) * d->stride;
}

/* The object and the place of the element with an index that is not relative
   to the offset, for a row with a path. */
void *a68_locate(a68_row *row, int64_t i, a68_obj **holder);

/* The place of the element with index I. */
A68_INLINE void *a68_elem_at(a68_obj *obj, int64_t i, uint32_t size) {
  a68_row *row = (a68_row *)obj;
  a68_obj *holder;
  if (A68_UNLIKELY(row->path))
    return a68_locate(row, row->offset + i, &holder);
  return a68_element(row->elements, row->offset + i, size);
}

/* The elements and the bounds of a row that a loop does not change, for the
   elements of primitive modes.  N is 0 if the row is NIL or if its elements
   don't lie one after the other: then every access takes the usual way.
   The collector follows a pointer into the elements, and does not move them
   as long as it is on the stack or in a register. */
typedef struct a68_kept_row {
  char *first;
  int64_t lwb;
  uint64_t n;
} a68_kept_row;

A68_INLINE a68_kept_row a68_keep(a68_obj *obj) {
  a68_kept_row kept = {0, 0, 0};
  a68_row *row = (a68_row *)obj;
  if (row && !row->path && row->dim[0].stride == 1 &&
      row->dim[0].upb >= row->dim[0].lwb) {
    kept.first = (char *)a68_element(row->elements, row->offset,
                                     a68_desc_of(row->elements)->elem);
    kept.lwb = row->dim[0].lwb;
    kept.n = (uint64_t)((int64_t)row->dim[0].upb - row->dim[0].lwb + 1);
  }
  return kept;
}

/* The usual way to an element; reports NIL and wrong subscripts. */
void *a68_find_elem(a68_obj *row, int32_t sub, uint32_t size,
                    const char *file, int line);

A68_INLINE void *a68_kept_elem(a68_kept_row kept, a68_obj *row, int32_t sub,
                               uint32_t size, const char *file, int line) {
  uint64_t i = (uint64_t)(sub - kept.lwb);
  if (A68_UNLIKELY(i >= kept.n))
    return a68_find_elem(row, sub, size, file, line);
  return kept.first + i * size;
}

/* Store a pointer in the element with index I. */
A68_INLINE void a68_elem_store(a68_mut *mut, a68_obj *obj, int64_t i,
                               void *value) {
  a68_row *row = (a68_row *)obj;
  a68_obj *holder = row->elements;
  a68_slot *slot =
      (a68_slot *)(A68_UNLIKELY(row->path)
                       ? a68_locate(row, row->offset + i, &holder)
                       : a68_element(holder, row->offset + i, 8));
  a68_store(mut, holder, slot, value);
}

/* The name of the element with index I (not for structures). */
a68_obj *a68_elem_ref(a68_mut *mut, a68_obj *row, int64_t i);

/* A slice with trimmers, built one dimension after the other. */
typedef struct a68_trim {
  a68_row *row;
  int64_t offset;
  int from, to;
  a68_dim dim[A68_MAX_DIMS];
} a68_trim;

enum { A68_LOWER = 1, A68_UPPER = 2, A68_AT = 4, A68_REVISED = 8 };

void a68_trim_start(a68_trim *t, a68_obj *row);
void a68_trim_sub(a68_trim *t, int32_t sub, const char *file, int line);
/* FLAGS tells which bounds are given; A68_REVISED: the trimmer is not empty. */
void a68_trim_bounds(a68_trim *t, int flags, int64_t lower, int64_t upper,
                     int64_t at, const char *file, int line);
a68_obj *a68_trim_end(a68_mut *mut, a68_trim *t);

/* --- Strings: rows of CHAR, whose elements are code points ---------------- */

a68_obj *a68_string(a68_mut *mut, const int32_t *text, int64_t length);
a68_obj *a68_concat(a68_mut *mut, a68_obj *a, a68_obj *b);
a68_obj *a68_concat_sc(a68_mut *mut, a68_obj *a, int32_t b);
a68_obj *a68_concat_cs(a68_mut *mut, int32_t a, a68_obj *b);
a68_obj *a68_concat_cc(a68_mut *mut, int32_t a, int32_t b);
/* As a68_concat, for a +:= b: the result has room to grow. */
a68_obj *a68_append(a68_mut *mut, a68_obj *a, a68_obj *b);
a68_obj *a68_append_c(a68_mut *mut, a68_obj *a, int32_t b);
a68_obj *a68_repeat(a68_mut *mut, a68_obj *a, int32_t n);
a68_obj *a68_repeat_c(a68_mut *mut, int32_t a, int32_t n);
int a68_compare(a68_obj *a, a68_obj *b); /* < 0, 0 or > 0 */
int32_t a68_char_in_string(a68_mut *mut, int32_t c, a68_obj *name, a68_obj *s);

/* --- Safepoints ----------------------------------------------------------

   A loop that allocates nothing must still stop when another thread needs to
   collect garbage. */

extern int *a68_stop_flag;

/* A serial clause with labels to which other routines jump.  The active ones
   are linked, the innermost first.  They are on the stack, so that the
   collector does not move their frames. */
typedef struct a68_catch {
  jmp_buf state;
  a68_obj *frame; /* of the activation of the routine with the clause */
  int clause;     /* the number of the clause */
  struct a68_catch *up;
  struct a68_entry *entry; /* the innermost one in use at the begin */
} a68_catch;
extern __thread a68_catch *a68_catches; /* of this thread */
extern __thread struct a68_entry *a68_entries; /* in use by this thread */

/* Without the signal mask, which costs a system call to save. */
#ifdef _WIN32
#define a68_setjmp(state) setjmp(state)
#else
#define a68_setjmp(state) _setjmp(state)
#endif

/* After a68_setjmp.  On Windows longjmp unwinds the stack as an exception
   does, unless there is no frame to unwind to: C code has nothing to unwind. */
A68_INLINE void a68_catch_ready(a68_catch *c) {
#ifdef _WIN32
  ((_JUMP_BUFFER *)c->state)->Frame = 0;
#endif
  c->up = a68_catches;
  c->entry = a68_entries;
  a68_catches = c;
}

/* Jump to a label, 1 for the first one of the clause. */
A68_NORETURN void a68_jump(a68_obj *frame, int clause, int label);
/* The jump to the label "stop" as a procedure. */
A68_NORETURN void a68_stop(a68_mut *mut, a68_obj *env);

A68_INLINE void a68_safepoint(a68_mut *mut) {
  if (A68_UNLIKELY(gc_atomic_load_relaxed(a68_stop_flag)))
    gc_safepoint_slow(mut);
}

/* --- Parallel clauses -----------------------------------------------------

   With the option -fpar-threads every unit of a parallel clause is a function
   that runs in a thread of its own. */

typedef void a68_unit_code(a68_mut *mut, a68_obj *env);
/* Elaborate the units, functions for the frame ENV, and wait for their end. */
void a68_parallel(a68_mut *mut, a68_obj *env, a68_unit_code *const *codes,
                  int count);

/* A semaphore is a structure with the name of an integer. */
a68_obj *a68_new_sema(a68_mut *mut, const a68_desc *desc, int32_t value);
int32_t a68_level(a68_obj *sema, const char *file, int line);
void a68_up(a68_obj *sema, const char *file, int line);
void a68_down(a68_mut *mut, a68_obj *sema, const char *file, int line);

/* Only one thread at a time elaborates modules. */
void a68_enter_module(a68_mut *mut);
void a68_leave_module(void);

/* --- C functions and variables -------------------------------------------

   What the formal holes for C need. */

/* The symbol of the C function or variable NAME, a string. */
#define A68_C_SYMBOL(name) A68_C_PREFIX(__USER_LABEL_PREFIX__) name
#define A68_C_PREFIX(prefix) A68_C_STRING(prefix)
#define A68_C_STRING(prefix) #prefix

/* The name of the C object at ADDRESS, of 4 or 8 bytes; NIL for a null
   pointer. */
a68_obj *a68_foreign_name(a68_mut *mut, void *address, uint32_t size);
/* The name of a row [1 : LENGTH] of such objects; NIL for a null pointer. */
a68_obj *a68_foreign_row_name(a68_mut *mut, void *address, size_t length,
                              uint32_t size, const char *file, int line);
/* The string TEXT, or a copy of it if its characters are in structures or
   behind names. */
a68_obj *a68_foreign_text(a68_mut *mut, a68_obj *text);
/* The same for a row whose elements have the descriptor ELEM. */
a68_obj *a68_foreign_row(a68_mut *mut, a68_obj *row, const a68_desc *elem);
/* A new row [1 : LENGTH] for the LENGTH elements at FROM that a C function
   yielded; its elements are zero. */
a68_obj *a68_foreign_result(a68_mut *mut, const a68_desc *elem,
                            const void *from, size_t length, const char *file,
                            int line);
/* Make VALUE, a structure, element I of such a row, counted from 0. */
void a68_foreign_set(a68_mut *mut, a68_obj *row, int64_t i, a68_obj *value);
/* Room for N C objects of SIZE bytes outside the heap, which
   a68_foreign_free gives back; null if N is 0. */
void *a68_foreign_array(size_t n, size_t size, const char *file, int line);
void a68_foreign_free(void *array);

/* A pointer into an object that a C function gets: the object must not move
   before the function has returned, so the pointer is used once more then. */
#define a68_in_use(pointer) __asm__ volatile("" : : "r"(pointer))

/* A pointer to a C function has no room for the environment of a procedure.
   So there are 64 C functions, the entries, for every mode of procedures that
   C can call.  Each of them calls the procedure that has its number. */
enum { A68_ENTRIES = 64 };

/* A procedure that a C function can call until it returns.  It is on the
   stack of the caller of the C function, so that the collector finds it. */
typedef struct a68_callback {
  a68_obj *proc;
  const char *file;
  int line;
} a68_callback;

/* What an entry calls.  The entries that a thread uses are linked, the
   innermost first.  This is not on the stack: C code can leave functions with
   longjmp, and what they had on the stack is lost then. */
typedef struct a68_entry {
  a68_callback *callback; /* or null */
  struct a68_entry *up;
} a68_entry;

/* The entries for one mode. */
typedef struct a68_callbacks {
  void *const *functions;
  int next;
  a68_entry entries[A68_ENTRIES];
} a68_callbacks;

/* The C function that calls PROC.  It gets an entry, which is free again
   after a68_leave_entries. */
void *a68_open_callback(a68_callback *callback, a68_callbacks *set,
                        a68_obj *proc, const char *file, int line);
/* Free the entries that this thread uses since ENTRY was the innermost. */
void a68_leave_entries(a68_entry *entry);

/* The state before the call of a C function, and back to it after the call:
   the C code may have left procedures with longjmp. */
typedef struct a68_c_call {
  a68_catch *catches;
  a68_entry *entry;
} a68_c_call;
A68_INLINE a68_c_call a68_begin_c_call(void) {
  return (a68_c_call){a68_catches, a68_entries};
}
A68_INLINE void a68_end_c_call(a68_c_call call) {
  a68_catches = call.catches;
  if (a68_entries != call.entry)
    a68_leave_entries(call.entry);
}

/* The procedure for the entry I, and the mutator of this thread. */
a68_obj *a68_called_back(a68_callbacks *set, int i, a68_mut **mut);

/* The entries: functions with the result R and the parameters P that call
   callback_N with their number and the arguments. */
#define A68_ENTRY(n, i, r, p, ...)                                           \
  static r entry_##n##_##i p { return callback_##n(0##i, ##__VA_ARGS__); }
#define A68_ENTRIES_8(n, i, r, p, ...)                                       \
  A68_ENTRY(n, i##0, r, p, ##__VA_ARGS__)                                    \
  A68_ENTRY(n, i##1, r, p, ##__VA_ARGS__)                                    \
  A68_ENTRY(n, i##2, r, p, ##__VA_ARGS__)                                    \
  A68_ENTRY(n, i##3, r, p, ##__VA_ARGS__)                                    \
  A68_ENTRY(n, i##4, r, p, ##__VA_ARGS__)                                    \
  A68_ENTRY(n, i##5, r, p, ##__VA_ARGS__)                                    \
  A68_ENTRY(n, i##6, r, p, ##__VA_ARGS__)                                    \
  A68_ENTRY(n, i##7, r, p, ##__VA_ARGS__)
#define A68_ENTRY_NAMES_8(n, i)                                              \
  (void *)entry_##n##_##i##0, (void *)entry_##n##_##i##1,                    \
  (void *)entry_##n##_##i##2, (void *)entry_##n##_##i##3,                    \
  (void *)entry_##n##_##i##4, (void *)entry_##n##_##i##5,                    \
  (void *)entry_##n##_##i##6, (void *)entry_##n##_##i##7
#define A68_CALLBACKS(n, r, p, ...)                                          \
  A68_ENTRIES_8(n, 0, r, p, ##__VA_ARGS__)                                   \
  A68_ENTRIES_8(n, 1, r, p, ##__VA_ARGS__)                                   \
  A68_ENTRIES_8(n, 2, r, p, ##__VA_ARGS__)                                   \
  A68_ENTRIES_8(n, 3, r, p, ##__VA_ARGS__)                                   \
  A68_ENTRIES_8(n, 4, r, p, ##__VA_ARGS__)                                   \
  A68_ENTRIES_8(n, 5, r, p, ##__VA_ARGS__)                                   \
  A68_ENTRIES_8(n, 6, r, p, ##__VA_ARGS__)                                   \
  A68_ENTRIES_8(n, 7, r, p, ##__VA_ARGS__)                                   \
  static void *const functions_##n[A68_ENTRIES] = {                          \
      A68_ENTRY_NAMES_8(n, 0), A68_ENTRY_NAMES_8(n, 1),                      \
      A68_ENTRY_NAMES_8(n, 2), A68_ENTRY_NAMES_8(n, 3),                      \
      A68_ENTRY_NAMES_8(n, 4), A68_ENTRY_NAMES_8(n, 5),                      \
      A68_ENTRY_NAMES_8(n, 6), A68_ENTRY_NAMES_8(n, 7)};                     \
  static a68_callbacks callbacks_##n = {functions_##n, 0, {{0}}}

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

/* ROUND rounds halfway cases away from zero. */
A68_INLINE int64_t a68_round(double d) { return a68_to_l(round(d)); }

/* The powers of ten from 10 ** -323 to 10 ** 308, rounded correctly. */
extern const double a68_powers_of_ten[323 + 308 + 1];

/* X ** N.  The C libraries round some powers of ten above 10 ** 22 or below
   1 incorrectly, and each library different ones, so these come from the table. */
A68_INLINE double a68_power(double x, int32_t n) {
  if (__builtin_constant_p(n) && n >= 0 && n <= 22)
    return n == 2 ? x * x : pow(x, n);
  if (x == 10.0 && n >= -323 && n <= 308)
    return a68_powers_of_ten[n + 323];
  return pow(x, n);
}

/* The next number of rand() of the GNU C library, which ga68 uses: 0 to 2^31 - 1. */
int32_t a68_rand(void);

/* --- Complex numbers ------------------------------------------------------ */

/* Structures of two reals, which are of type float for COMPL and double for
   the longer modes.  The arithmetic is that of the JVM back end. */
typedef struct {
  double re, im;
} a68_cx;

A68_INLINE a68_cx a68_cx_make(double re, double im) {
  a68_cx z;
  z.re = re;
  z.im = im;
  return z;
}
A68_INLINE a68_cx a68_cx_f(const a68_obj *z) {
  return a68_cx_make(z->s[0].f, z->s[1].f);
}
A68_INLINE a68_cx a68_cx_d(const a68_obj *z) {
  return a68_cx_make(z->s[0].d, z->s[1].d);
}
A68_INLINE a68_obj *a68_new_cx_f(a68_mut *mut, const a68_desc *desc, a68_cx z) {
  a68_obj *r = a68_new(mut, desc);
  r->s[0].f = (float)z.re;
  r->s[1].f = (float)z.im;
  return r;
}
A68_INLINE a68_obj *a68_new_cx_d(a68_mut *mut, const a68_desc *desc, a68_cx z) {
  a68_obj *r = a68_new(mut, desc);
  r->s[0].d = z.re;
  r->s[1].d = z.im;
  return r;
}
A68_INLINE a68_cx a68_cx_add(a68_cx a, a68_cx b) {
  return a68_cx_make(a.re + b.re, a.im + b.im);
}
A68_INLINE a68_cx a68_cx_sub(a68_cx a, a68_cx b) {
  return a68_cx_make(a.re - b.re, a.im - b.im);
}
A68_INLINE a68_cx a68_cx_mul(a68_cx a, a68_cx b) {
  return a68_cx_make(a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re);
}
A68_INLINE a68_cx a68_cx_div(a68_cx a, a68_cx b) {
  double d = b.re * b.re + b.im * b.im;
  return a68_cx_make((a.re * b.re + a.im * b.im) / d,
                     (a.im * b.re - a.re * b.im) / d);
}
A68_INLINE int32_t a68_cx_eq(a68_cx a, a68_cx b) {
  return a.re == b.re && a.im == b.im;
}
/* ABS and ARG, computed as in the standard prelude of ga68. */
double a68_cx_abs(a68_cx z);
double a68_cx_arg(a68_cx z);

/* --- The module Math ------------------------------------------------------ */

double a68_math_acosh(double x);
double a68_math_asinh(double x);
double a68_math_atanh(double x);
double a68_math_gamma(double x);
double a68_math_lgamma(double x);
double a68_math_ln_gamma(double x);

/* --- The module POSIX ----------------------------------------------------- */

/* puts for a constant in UTF-8, and for one character. */
void a68_puts(const char *text, size_t length);
void a68_puts_char(int32_t c);

/* The procedures of the module: the names are those of the JVM back end. */
int32_t a68_posix_argc(a68_mut *mut);
a68_obj *a68_posix_argv(a68_mut *mut, int32_t n);
int32_t a68_posix_errno(a68_mut *mut);
int32_t a68_posix_fclose(a68_mut *mut, int32_t fd);
int32_t a68_posix_fconnect(a68_mut *mut, a68_obj *host, int32_t port);
int32_t a68_posix_fcreate(a68_mut *mut, a68_obj *path, int32_t mode);
int32_t a68_posix_fgetc(a68_mut *mut, int32_t fd);
a68_obj *a68_posix_fgets(a68_mut *mut, int32_t fd, int32_t count);
int32_t a68_posix_fopen(a68_mut *mut, a68_obj *path, int32_t flags);
int32_t a68_posix_fputc(a68_mut *mut, int32_t fd, int32_t c);
int32_t a68_posix_fputs(a68_mut *mut, int32_t fd, a68_obj *string);
int64_t a68_posix_fsize(a68_mut *mut, int32_t fd);
int32_t a68_posix_getchar(a68_mut *mut);
a68_obj *a68_posix_getenv(a68_mut *mut, a68_obj *name);
a68_obj *a68_posix_gets(a68_mut *mut, int32_t count);
int64_t a68_posix_lseek(a68_mut *mut, int32_t fd, int64_t offset,
                        int32_t whence);
void a68_posix_perror(a68_mut *mut, a68_obj *prefix);
void a68_posix_posixexit(a68_mut *mut, int32_t status);
int32_t a68_posix_putchar(a68_mut *mut, int32_t c);
void a68_posix_puts(a68_mut *mut, a68_obj *string);
a68_obj *a68_posix_strerror(a68_mut *mut, int32_t number);

#ifdef __cplusplus
}
#endif

#endif
