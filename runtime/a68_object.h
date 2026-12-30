/* a68j runtime of the C back end: the layout of the objects.
 *
 * Copyright (C) 2026 The a68j authors
 * SPDX-License-Identifier: GPL-3.0-or-later WITH GCC-exception-3.1
 *
 * This file is part of a68j. It is licensed under the GNU General Public
 * License, version 3 or later. Under Section 7 of GPL version 3, you are
 * granted additional permissions described in the GCC Runtime Library
 * Exception, version 3.1, as published by the Free Software Foundation; see
 * the files COPYING and COPYING.RUNTIME.
 *
 * Additional permission under GNU GPL version 3 section 7: for this file, a
 * Compilation Process done with a68j, alone or with other GPL-compatible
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

/* A field that is a structure. */
typedef struct a68_part {
  uint32_t slot;
  const a68_desc *desc;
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
};

#define A68_SIZE(nslots) ((uint32_t)((8 + 8 * (nslots) + 15) & ~15))

/* Set in the header unless the collector is moving the object. */
#define A68_LIVE ((uintptr_t)1)

static inline const a68_desc *a68_header_desc(uintptr_t header) {
  return (const a68_desc *)(header & ~A68_LIVE);
}

#endif
