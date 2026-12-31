// a68c runtime of the C back end: what lists and maps share.
//
// Copyright (C) 2026 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later WITH GCC-exception-3.1
//
// This file is part of a68c. It is licensed under the GNU General Public
// License, version 3 or later. Under Section 7 of GPL version 3, you are
// granted additional permissions described in the GCC Runtime Library
// Exception, version 3.1, as published by the Free Software Foundation; see
// the files COPYING and COPYING.RUNTIME.
//
// Additional permission under GNU GPL version 3 section 7: for this file, a
// Compilation Process done with a68c, alone or with other GPL-compatible
// software, is an Eligible Compilation Process in the sense of the GCC
// Runtime Library Exception, version 3.1.

// The modules Lists and Hashmaps bind the functions a68_jlib_CLASS_METHOD
// (c/RuntimeCalls.java).  Their last arguments are the position in the
// program for an error.

#ifndef A68_COLLECTIONS_H
#define A68_COLLECTIONS_H

#include "a68.h"

#include <cstdio>
#include <cstring>

namespace a68 {

inline a68_obj *pointer(const a68_slot &slot) {
  return static_cast<a68_obj *>(slot.p);
}

inline int64_t length(const a68_obj *row) {
  return a68_length(a68_first_dimension(row));
}

// The list or map OBJ, whose objects have the descriptor DESC.
template <typename T>
T *checked(a68_obj *obj, const a68_desc *desc, const char *mode,
           const char *file, int line) {
  if (A68_UNLIKELY(!obj || a68_desc_of(obj) != desc)) {
    char text[100];
    std::snprintf(text, sizeof text,
                  obj ? "attempt to use a structure as a %s"
                      : "attempt to use a NIL %s",
                  mode);
    a68_error(file, line, text);
  }
  return reinterpret_cast<T *>(obj);
}

inline a68_obj *new_row(a68_mut *mut, const a68_desc *elem, int64_t n) {
  int64_t bounds[2] = {1, n};
  return a68_make_row(mut, elem, 1, bounds);
}

// Values of a primitive mode, which are stored as they are.
template <typename T>
struct Plain {
  using Value = T;
  static constexpr bool kPointer = false;
  static const a68_desc *elements() {
    return sizeof(T) == 8 ? &a68_longs : &a68_ints;
  }
  static const a68_desc *row_elements() { return elements(); }
  static const a68_desc *cell() { return &a68_plain_cell; }
  static T zero(a68_mut *) { return 0; }
  static T copy(a68_mut *, T value) { return value; }
  static void store(a68_mut *, a68_obj *, T *place, T value) {
    *place = value;
  }
  static bool equal(T a, T b) { return a == b; }
};

// Strings: whoever stores or yields one makes a copy of it.
struct String {
  using Value = a68_obj *;
  static constexpr bool kPointer = true;
  static const a68_desc *elements() { return &a68_pointers; }
  static const a68_desc *row_elements() { return &a68_strings; }
  static const a68_desc *cell() { return &a68_pointer_cell; }
  static a68_obj *zero(a68_mut *mut) { return a68_string(mut, nullptr, 0); }
  static a68_obj *copy(a68_mut *mut, a68_obj *value) {
    return a68_copy_row(mut, value, &a68_ints);
  }
  static void store(a68_mut *mut, a68_obj *holder, a68_obj **place,
                    a68_obj *value) {
    a68_store(mut, holder, reinterpret_cast<a68_slot *>(place), value);
  }
  static bool equal(a68_obj *a, a68_obj *b) {
    return length(a) == length(b) && a68_compare(a, b) == 0;
  }
};

// Element I, counted from 0, of the object ELEMENTS.
template <typename Kind>
typename Kind::Value *element(a68_obj *elements, int64_t i) {
  return static_cast<typename Kind::Value *>(
      a68_element(elements, i, sizeof(typename Kind::Value)));
}

}  // namespace a68

#endif
