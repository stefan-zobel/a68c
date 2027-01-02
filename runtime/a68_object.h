/* a68c runtime of the C back end: the layout of the objects.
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

/* The layout of the objects in the heap.

   Every object has a header, which refers to the descriptor of its type, and
   slots of 8 bytes.  A slot holds an unboxed value of a primitive mode or a
   pointer to an object.  The kinds of objects are:

   - structures: a slot for each field.  A field that is a structure itself
     is an object of its own, which belongs to the outer one.  The name of a
     structure is a pointer to the object.
   - locations of all other modes: slot 0 holds the value.  The name is a
     pointer to the object.
   - names of the fields of structures (a68_field_name): the structure and
     the number of the field.  The name of a field that is a structure is the
     pointer to that structure instead.
   - united values: slot 0 holds the value, and the descriptor tells its mode.
     They never change, but a structure or a row in one is a part of it.
   - rows (a68_row): the bounds and strides, and a pointer to the elements.
     The name of a row is a location that holds the row.
   - joined rows (A68_JOINED in the header): a small row and its elements in
     one object, with the descriptor of the elements.  The pointer to the
     elements is the one to the object itself, and the offset skips the row,
     so that slices and names of elements refer to it as to other elements.
   - elements of rows (descriptors with a size of elements): their number,
     followed by the elements without gaps, of 4 or 8 bytes.  Several rows
     can share them.  Elements that are structures or rows are objects of
     their own.
   - names of the elements of rows (a68_elem_name): the elements and an
     index.  The name of an element that is a structure is the pointer to that
     structure instead.
   - names of C variables: names of elements of a68_foreign_elements, a
     static object with the length A68_FOREIGN, with an index that leads to
     the address of the variable.
   - procedures (a68_proc_desc): the function and its environment.
   - frames: slot 0 is the frame of the enclosing routine, followed by the
     values that inner routines use. */

#ifndef A68_OBJECT_H
#define A68_OBJECT_H

#include <stddef.h>
#include <stdint.h>

typedef union a68_slot {
  int32_t i; /* INT, CHAR, BITS, BOOL and the shorter modes */
  int64_t l;
  float f;
  double d;
  void *p;
} a68_slot;

typedef struct a68_obj {
  uintptr_t header;
  a68_slot s[];
} a68_obj;

typedef struct a68_desc a68_desc;

/* A field or an element that is a structure, a row or a united value: a part,
   which is copied with the object that it belongs to. */
enum { A68_STRUCT, A68_ROW, A68_UNION };
typedef struct a68_part {
  uint16_t slot;
  uint8_t kind;
  uint8_t dims;         /* of a row */
  const a68_desc *desc; /* of the structure, or of the elements of the row, or
                           of the value SKIP of the union */
} a68_part;

struct a68_desc {
  uint32_t size; /* in bytes, with the header, a multiple of 16 */
  uint32_t nslots;
  uint32_t npointers; /* the slots with pointers to objects */
  uint32_t nparts;    /* those of them that are parts of this object */
  uint32_t nchars;    /* the slots with characters: SKIP is a blank */
  const uint16_t *pointers;
  const a68_part *parts;
  const uint16_t *chars;
  /* The size of an element, or 0 if this describes no elements.  For
     elements only npointers (whether they are pointers) and the part (if
     they are parts) are used otherwise. */
  uint32_t elem;
  int32_t tag; /* of united values: a number for the mode of the value */
};

/* A row.  Its bounds are values of the mode INT, and no row has more elements
   than A68_MAX_ELEMENTS, so 32 bits are enough; the number of the elements of
   a dimension and an index must be computed with 64 bits. */
typedef struct a68_dim {
  int32_t lwb, upb, stride;
} a68_dim;

#define A68_MAX_ELEMENTS INT32_MAX

typedef struct a68_row {
  uintptr_t header;
  a68_obj *elements;
  /* How to get from an element of ELEMENTS to one of this row, 16 bits for
     each step, the lowest first: 0 ends the path, A68_THROUGH_NAME follows a
     name, and I + 1 selects field I of a structure.  A68_IN_C is the only
     step of a row in the memory of C: ELEMENTS is the name of the element
     with the index 0. */
  uint64_t path;
  int32_t offset; /* the index of the first element */
  uint32_t count; /* of a joined row: the number of its elements */
  uint16_t spare; /* whether a68_append may use the room after the elements */
  uint16_t dims;
  a68_dim dim[];
} a68_row;

#define A68_THROUGH_NAME 0xffff
#define A68_IN_C 0xfffe
#define A68_FOREIGN (-1)
#define A68_MAX_DIMS 8
#define A68_ROW_SLOTS(dims) ((28 + 12 * (dims) + 7) / 8)

static inline void *a68_element(a68_obj *elements, int64_t i, uint32_t size) {
  return (char *)&elements->s[1] + i * (int64_t)size;
}

#define A68_SIZE(nslots) ((uint32_t)((8 + 8 * (nslots) + 15) & ~15))

/* Set in the header unless the collector is moving the object. */
#define A68_LIVE ((uintptr_t)1)
/* Set in the header of a joined row. */
#define A68_JOINED ((uintptr_t)2)

static inline const a68_desc *a68_header_desc(uintptr_t header) {
  return (const a68_desc *)(header & ~(A68_LIVE | A68_JOINED));
}

static inline size_t a68_elements_size(int64_t n, uint32_t elem) {
  return (16 + (size_t)n * elem + 15) & ~(size_t)15;
}

/* The index of the first element of a joined row. */
static inline int64_t a68_joined_offset(int dims, uint32_t elem) {
  return (int64_t)((A68_SIZE(A68_ROW_SLOTS(dims)) - 16) >> (elem == 8 ? 3 : 2));
}

/* The size of OBJ, which may be forwarded, with the header HEADER. */
static inline size_t a68_object_size(const a68_obj *obj, uintptr_t header) {
  const a68_desc *desc = a68_header_desc(header);
  if (!desc->elem)
    return desc->size;
  if (header & A68_JOINED) {
    const a68_row *row = (const a68_row *)obj;
    return a68_elements_size(
        a68_joined_offset(row->dims, desc->elem) + row->count, desc->elem);
  }
  return a68_elements_size(obj->s[0].l, desc->elem);
}

#endif
