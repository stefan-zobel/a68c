// a68c runtime of the C back end: rows and strings.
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

// Rows and strings.

#include "a68.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

// Not those of <algorithm>: in libc++ it includes <atomic>, which cannot be
// used together with the <stdatomic.h> of Whippet before C++23.
template <typename T, typename N>
void copy_items(const T *from, N n, T *to) {
  for (N i = 0; i < n; i++)
    to[i] = from[i];
}

template <typename T, typename N>
void fill_items(T *to, N n, T value) {
  for (N i = 0; i < n; i++)
    to[i] = value;
}

#define ROW_DESC(dims)                                                       \
  {A68_SIZE(A68_ROW_SLOTS(dims)), A68_ROW_SLOTS(dims), 1, 0, 0,              \
   kElementsSlot, nullptr, nullptr, 0}
constexpr uint16_t kElementsSlot[] = {0};
const a68_desc row_descs[A68_MAX_DIMS + 1] = {
    ROW_DESC(0), ROW_DESC(1), ROW_DESC(2), ROW_DESC(3), ROW_DESC(4),
    ROW_DESC(5), ROW_DESC(6), ROW_DESC(7), ROW_DESC(8)};

a68_row *as_row(a68_obj *obj) { return reinterpret_cast<a68_row *>(obj); }
const a68_row *as_row(const a68_obj *obj) {
  return reinterpret_cast<const a68_row *>(obj);
}
a68_obj *as_object(a68_row *row) { return reinterpret_cast<a68_obj *>(row); }

int dims_of(const a68_row *row) { return row->dims; }

int64_t length(const a68_dim &d) {
  return d.upb < d.lwb ? 0 : int64_t{d.upb} - d.lwb + 1;
}

int64_t count(const a68_row *row) {
  int64_t n = 1;
  for (int k = 0; k < dims_of(row); k++)
    n *= length(row->dim[k]);
  return n;
}

// More elements than any heap has room for.
constexpr int64_t kTooMany = int64_t{1} << 44;

// The elements are zero.  More than a row can have are an error, as if the
// heap had no room for them.
a68_obj *new_elements(a68_mut *mut, const a68_desc *elem, int64_t n) {
  if (n > A68_MAX_ELEMENTS)
    n = kTooMany;
  auto obj = static_cast<a68_obj *>(gc_allocate(
      mut, a68_elements_size(n, elem->elem),
      elem->npointers ? GC_ALLOCATION_TAGGED
                      : GC_ALLOCATION_TAGGED_POINTERLESS));
  obj->header = reinterpret_cast<uintptr_t>(elem) | A68_LIVE;
  obj->s[0].l = n;
  return obj;
}

a68_row *new_row(a68_mut *mut, a68_obj *elements, int64_t offset,
                 uint64_t path, int dims) {
  a68_row *row = as_row(a68_new(mut, &row_descs[dims]));
  row->elements = elements;
  row->offset = static_cast<int32_t>(offset);
  row->path = path;
  row->dims = static_cast<uint16_t>(dims);
  return row;
}

// A row of N elements, which are zero.  The dimensions are not set.
a68_row *new_whole_row(a68_mut *mut, const a68_desc *elem, int64_t n,
                       int dims) {
  if (n > A68_MAX_JOINED_BYTES / elem->elem)
    return new_row(mut, new_elements(mut, elem, n), 0, 0, dims);
  return a68_joined_row(mut, elem, n, dims);
}

// The bounds are set; the elements lie one after the other.  Returns the
// number of the elements, or a number too large for any heap.
int64_t set_strides(a68_dim *dim, int dims) {
  int64_t n = 1;
  bool empty = false, huge = false;
  for (int k = dims - 1; k >= 0; k--) {
    dim[k].stride = static_cast<int32_t>(n);
    int64_t m = length(dim[k]);
    empty |= m == 0;
    huge |= m && n > A68_MAX_ELEMENTS / m;
    n = huge ? 1 : n * m;
  }
  return empty ? 0 : huge ? kTooMany : n;
}

a68_row *new_compact_row(a68_mut *mut, const a68_desc *elem, int dims,
                         const a68_dim *bounds) {
  a68_dim dim[A68_MAX_DIMS];
  copy_items(bounds, dims, dim);
  int64_t n = set_strides(dim, dims);
  a68_row *row = new_whole_row(mut, elem, n, dims);
  copy_items(dim, dims, row->dim);
  return row;
}

// The indices of the elements of a row in their order, with the offset.
class Walk {
 public:
  explicit Walk(const a68_row *row)
      : dim_(row->dim), dims_(dims_of(row)), index_(row->offset) {}
  int64_t index() const { return index_; }
  void next() {
    for (int k = dims_ - 1; k >= 0; k--) {
      index_ += dim_[k].stride;
      if (++at_[k] < length(dim_[k]))
        return;
      index_ -= at_[k] * dim_[k].stride;
      at_[k] = 0;
    }
  }

 private:
  const a68_dim *dim_;
  int dims_;
  int64_t index_;
  int64_t at_[A68_MAX_DIMS + 1] = {};
};

bool is_contiguous(const a68_row *row) {
  int64_t n = 1;
  for (int k = dims_of(row) - 1; k >= 0; k--) {
    if (row->dim[k].stride != n)
      return false;
    n *= length(row->dim[k]);
  }
  return !row->path;
}

void *place(a68_row *row, int64_t i, uint32_t size, a68_obj **holder) {
  if (row->path)
    return a68_locate(row, i, holder);
  *holder = row->elements;
  return a68_element(row->elements, i, size);
}

void copy_plain(void *to, const void *from, uint32_t size) {
  if (size == 4)
    std::memcpy(to, from, 4);
  else
    std::memcpy(to, from, 8);
}

a68_obj *copy_part(a68_mut *mut, a68_obj *value, const a68_part &part) {
  return part.kind == A68_ROW     ? a68_copy_row(mut, value, part.desc)
         : part.kind == A68_UNION ? a68_copy_union(mut, value)
                                  : a68_copy_struct(mut, value);
}

// Copy the elements of FROM to the elements TO from index AT on, before
// anything is allocated after TO unless the elements are parts.
void copy_elements(a68_mut *mut, a68_obj *to, int64_t at, a68_row *from,
                   const a68_desc *elem) {
  int64_t n = count(from);
  uint32_t size = elem->elem;
  a68_obj *holder;
  if (!elem->nparts && is_contiguous(from)) {
    if (n)
      std::memcpy(a68_element(to, at, size),
                  a68_element(from->elements, from->offset, size),
                  static_cast<size_t>(n) * size);
    return;
  }
  Walk walk(from);
  for (int64_t i = 0; i < n; i++, walk.next()) {
    void *source = place(from, walk.index(), size, &holder);
    if (elem->nparts) {
      auto value = copy_part(mut, *static_cast<a68_obj **>(source),
                             elem->parts[0]);
      a68_store(mut, to, &to->s[1 + at + i], value);
    } else {
      copy_plain(a68_element(to, at + i, size), source, size);
    }
  }
}

a68_obj *new_string(a68_mut *mut, a68_obj *elements, int64_t n) {
  a68_row *row = new_row(mut, elements, 0, 0, 1);
  row->dim[0] = {1, static_cast<int32_t>(n), 1};
  return as_object(row);
}

int32_t *text_of(a68_obj *elements) {
  return static_cast<int32_t *>(a68_element(elements, 0, 4));
}

// A string of N characters, which TEXT is set to.
a68_obj *new_text(a68_mut *mut, int64_t n, int32_t **text) {
  a68_row *row = new_whole_row(mut, &a68_ints, n, 1);
  row->dim[0] = {1, static_cast<int32_t>(n), 1};
  *text = static_cast<int32_t *>(a68_element(row->elements, row->offset, 4));
  return as_object(row);
}

void get_text(int32_t *to, a68_obj *string) {
  a68_row *row = as_row(string);
  int64_t n = length(row->dim[0]), stride = row->dim[0].stride;
  if (!row->path && stride == 1) {
    if (n)
      std::memcpy(to, a68_element(row->elements, row->offset, 4),
                  static_cast<size_t>(n) * 4);
    return;
  }
  for (int64_t i = 0; i < n; i++)
    to[i] = *static_cast<int32_t *>(a68_elem_at(string, i * stride, 4));
}

int64_t text_length(const a68_obj *string) {
  return length(as_row(string)->dim[0]);
}

// The elements of STRING with room for M more: its own ones if it may use
// the room after them, which it gives away then, or a larger copy.
a68_obj *make_room(a68_mut *mut, a68_obj *string, int64_t m) {
  a68_row *row = as_row(string);
  int64_t n = text_length(string);
  if (row->spare && row->elements->s[0].l - n >= m) {
    row->spare = 0;
    return row->elements;
  }
  a68_obj *to = new_elements(mut, &a68_ints, n + m + (n + m) / 2 + 4);
  get_text(text_of(to), string);
  return to;
}

a68_obj *appended(a68_mut *mut, a68_obj *elements, int64_t n) {
  a68_obj *string = new_string(mut, elements, n);
  as_row(string)->spare = 1;
  return string;
}

// The bounds of dimension K in an assignation.
void check_bounds(int k, int64_t lwb, int64_t upb, const a68_dim &from,
                  const char *file, int line) {
  if (lwb == from.lwb && upb == from.upb)
    return;
  char text[192];
  std::snprintf(text, sizeof text,
                "multiple bounds mismatch in assignation: dim %d: "
                "[%lld:%lld] /= [%lld:%lld]",
                k + 1, static_cast<long long>(lwb), static_cast<long long>(upb),
                static_cast<long long>(from.lwb),
                static_cast<long long>(from.upb));
  a68_error(file, line, text);
}

}  // namespace

extern "C" {

// ---------------------------------------------------------------------------
// Rows.
// ---------------------------------------------------------------------------

void a68_bad_subscript(int64_t lwb, int64_t upb, int64_t sub,
                       const char *file, int line) {
  char text[128];
  std::snprintf(text, sizeof text, "bound %lld out of range [%lld:%lld]",
                static_cast<long long>(sub), static_cast<long long>(lwb),
                static_cast<long long>(upb));
  a68_error(file, line, text);
}

void a68_bad_bound(const a68_obj *row, int k, int64_t sub, const char *file,
                   int line) {
  const a68_dim &d = as_row(row)->dim[k];
  a68_bad_subscript(d.lwb, d.upb, sub, file, line);
}

a68_obj *a68_new_row(a68_mut *mut, const a68_desc *elem, int dims,
                     const int64_t *bounds) {
  a68_dim dim[A68_MAX_DIMS];
  for (int k = 0; k < dims; k++)
    dim[k] = {static_cast<int32_t>(bounds[2 * k]),
              static_cast<int32_t>(bounds[2 * k + 1]), 0};
  return as_object(new_compact_row(mut, elem, dims, dim));
}

a68_obj *a68_empty_row(a68_mut *mut, const a68_desc *elem, int dims) {
  a68_dim dim[A68_MAX_DIMS];
  fill_items(dim, dims, a68_dim{1, 0, 0});
  return as_object(new_compact_row(mut, elem, dims, dim));
}

a68_obj *a68_copy_row(a68_mut *mut, a68_obj *obj, const a68_desc *elem) {
  a68_row *row = as_row(obj);
  int dims = dims_of(row);
  a68_dim dim[A68_MAX_DIMS];
  copy_items(row->dim, dims, dim);
  a68_row *copy = new_whole_row(mut, elem, set_strides(dim, dims), dims);
  copy_items(dim, dims, copy->dim);
  copy_elements(mut, copy->elements, copy->offset, row, elem);
  return as_object(copy);
}

const a68_desc a68_row_1 = ROW_DESC(1);

void a68_bad_count(int64_t lwb, int64_t upb, int64_t n, const char *file,
                   int line) {
  check_bounds(0, lwb, upb, a68_dim{1, static_cast<int32_t>(n), 1}, file,
               line);
}

void a68_check_bounds(const a68_obj *obj, const int64_t *bounds,
                      const char *file, int line) {
  const a68_row *row = as_row(obj);
  for (int k = 0; k < dims_of(row); k++)
    check_bounds(k, bounds[2 * k], bounds[2 * k + 1], row->dim[k], file, line);
}

void a68_assign_row(a68_mut *mut, a68_obj *to_obj, a68_obj *from_obj,
                    const a68_desc *elem, const char *file, int line) {
  a68_row *to = as_row(to_obj), *from = as_row(from_obj);
  int dims = dims_of(from);
  for (int k = 0; k < dims; k++)
    check_bounds(k, to->dim[k].lwb, to->dim[k].upb, from->dim[k], file, line);
  int64_t n = count(from);
  uint32_t size = elem->elem;
  if (!elem->npointers && is_contiguous(from) && is_contiguous(to)) {
    if (n)
      std::memcpy(a68_element(to->elements, to->offset, size),
                  a68_element(from->elements, from->offset, size),
                  static_cast<size_t>(n) * size);
    return;
  }
  Walk t(to), f(from);
  a68_obj *holder, *source_holder;
  for (int64_t i = 0; i < n; i++, t.next(), f.next()) {
    void *source = place(from, f.index(), size, &source_holder);
    void *target = place(to, t.index(), size, &holder);
    if (elem->nparts && elem->parts[0].kind == A68_STRUCT)
      a68_assign_struct(mut, *static_cast<a68_obj **>(target),
                        *static_cast<a68_obj **>(source));
    else if (elem->npointers)
      a68_store(mut, holder, static_cast<a68_slot *>(target),
                *static_cast<void **>(source));
    else
      copy_plain(target, source, size);
  }
}

void a68_assign_shared_row(a68_mut *mut, a68_obj *to_obj, a68_obj *from_obj,
                           const a68_desc *elem, const char *file, int line) {
  // Rows in the same elements can overlap. Elements that are rows or united
  // values are stored themselves and must be copies.
  const a68_row *to = as_row(to_obj), *from = as_row(from_obj);
  bool apart = to->elements != from->elements && !to->path && !from->path;
  bool stored = elem->nparts && elem->parts[0].kind != A68_STRUCT;
  if (!apart || stored)
    from_obj = a68_copy_row(mut, from_obj, elem);
  a68_assign_row(mut, to_obj, from_obj, elem, file, line);
}

a68_obj *a68_row_of_rows(a68_mut *mut, const a68_desc *elem, int n,
                         a68_obj **rows, const char *file, int line) {
  const a68_row *first = as_row(rows[0]);
  int dims = dims_of(first);
  a68_dim dim[A68_MAX_DIMS];
  dim[0] = {1, n, 0};
  copy_items(first->dim, dims, dim + 1);
  for (int i = 1; i < n; i++)
    for (int k = 0; k < dims; k++) {
      const a68_dim &d = as_row(rows[i])->dim[k];
      if (d.lwb != dim[k + 1].lwb || d.upb != dim[k + 1].upb)
        a68_error(file, line, "multiple bounds mismatch in row display");
    }
  int64_t size = count(first);
  a68_row *row = new_compact_row(mut, elem, dims + 1, dim);
  for (int i = 0; i < n; i++) {
    int64_t at = row->offset + i * size;
    if (elem->npointers && !elem->nparts) {
      // The elements may be old already: each store needs the barrier.
      a68_row *from = as_row(rows[i]);
      Walk walk(from);
      a68_obj *holder;
      for (int64_t j = 0; j < size; j++, walk.next())
        a68_store(mut, row->elements, &row->elements->s[1 + at + j],
                  *static_cast<void **>(place(from, walk.index(), 8, &holder)));
    } else {
      copy_elements(mut, row->elements, at, as_row(rows[i]), elem);
    }
  }
  return as_object(row);
}

void *a68_locate(a68_row *row, int64_t i, a68_obj **holder) {
  a68_obj *obj = row->elements;
  if (row->path == A68_IN_C) {
    auto elements = static_cast<a68_obj *>(obj->s[0].p);
    *holder = elements;
    return a68_element(elements, obj->s[1].l + i, a68_desc_of(elements)->elem);
  }
  void *at = a68_element(obj, i, 8);
  for (uint64_t path = row->path; path; path >>= 16) {
    obj = *static_cast<a68_obj **>(at);
    unsigned step = path & 0xffff;
    if (step == A68_THROUGH_NAME) {
      // The names of a rowed variable, which is never NIL.
      at = a68_at(obj, "", 0);
      obj = a68_base(obj, "", 0);
    } else {
      at = &obj->s[step - 1];
    }
  }
  *holder = obj;
  return at;
}

void *a68_find_elem(a68_obj *row, int32_t sub, uint32_t size,
                    const char *file, int line) {
  a68_check(row, file, line);
  return a68_elem_at(row, a68_index(row, 0, sub, file, line), size);
}

a68_obj *a68_elem_ref(a68_mut *mut, a68_obj *obj, int64_t i) {
  a68_row *row = as_row(obj);
  i += row->offset;
  a68_obj *holder = row->elements;
  if (row->path) {
    auto at = static_cast<a68_slot *>(a68_locate(row, i, &holder));
    const a68_desc *desc = a68_desc_of(holder);
    if (!desc->elem) {
      if (desc == &a68_plain_cell || desc == &a68_pointer_cell)
        return holder;
      return a68_field(mut, holder, static_cast<int32_t>(at - holder->s));
    }
    i = (reinterpret_cast<char *>(at) -
         static_cast<char *>(a68_element(holder, 0, 0))) / desc->elem;
  }
  a68_obj *name = a68_new(mut, &a68_elem_name);
  name->s[0].p = holder;
  name->s[1].l = i;
  return name;
}

a68_obj *a68_select_row(a68_mut *mut, a68_obj *obj, int i) {
  a68_row *row = as_row(obj);
  int shift = 0;
  while (shift < 64 && row->path >> shift)
    shift += 16;
  if (shift == 64)
    a68_error("a68c", 0, "selection from a row nested too deeply");
  int dims = dims_of(row);
  a68_row *r = new_row(mut, row->elements, row->offset,
                       row->path | static_cast<uint64_t>(i + 1) << shift, dims);
  copy_items(row->dim, dims, r->dim);
  return as_object(r);
}

a68_obj *a68_add_dim(a68_mut *mut, a68_obj *obj) {
  a68_row *row = as_row(obj);
  int dims = dims_of(row);
  a68_row *r = new_row(mut, row->elements, row->offset, row->path, dims + 1);
  r->dim[0] = {1, 1, 0};
  copy_items(row->dim, dims, r->dim + 1);
  return as_object(r);
}

a68_obj *a68_row_name(a68_mut *mut, a68_obj *name, int is_struct) {
  if (!name)
    return nullptr;
  a68_obj *elements = new_elements(mut, &a68_pointers, 1);
  elements->s[1].p = name;
  // The name of a structure is the structure.
  a68_row *row = new_row(mut, elements, 0, is_struct ? 0 : A68_THROUGH_NAME, 1);
  row->dim[0] = {1, 1, 1};
  return a68_location(mut, as_object(row));
}

a68_obj *a68_add_dim_name(a68_mut *mut, a68_obj *name) {
  if (!name)
    return nullptr;
  auto row = *static_cast<a68_obj **>(a68_at(name, "", 0));
  return a68_location(mut, a68_add_dim(mut, row));
}

a68_obj *a68_bits_row(a68_mut *mut, uint64_t bits, int width) {
  int32_t *to;
  a68_obj *row = new_text(mut, width, &to);
  for (int i = 0; i < width; i++)
    to[i] = static_cast<int32_t>(bits >> (width - 1 - i) & 1);
  return row;
}

int32_t a68_elems(const a68_obj *row) {
  return static_cast<int32_t>(count(as_row(row)));
}

int64_t a68_nth_index(const a68_obj *obj, int64_t n) {
  const a68_row *row = as_row(obj);
  int64_t index = 0;
  for (int k = dims_of(row) - 1; k >= 0; k--) {
    int64_t length = a68_length(&row->dim[k]);
    index += n % length * row->dim[k].stride;
    n /= length;
  }
  return index;
}

a68_obj *a68_own_item(a68_mut *mut, a68_obj *item) {
  return a68_desc_of(item) == &a68_parts ? item : a68_copy_union(mut, item);
}

a68_obj *a68_join_items(a68_mut *mut, const a68_desc *elem, int n,
                        a68_obj **items) {
  auto parts = [](a68_obj *item) {
    return a68_desc_of(item) == &a68_parts ? static_cast<a68_obj *>(item->s[0].p)
                                           : nullptr;
  };
  int64_t bounds[] = {1, 0};
  for (int i = 0; i < n; i++)
    bounds[1] += parts(items[i]) ? a68_elems(parts(items[i])) : 1;
  a68_obj *row = a68_make_row(mut, elem, 1, bounds);
  int64_t to = 0;
  for (int i = 0; i < n; i++) {
    a68_obj *from = parts(items[i]);
    if (!from) {
      a68_elem_store(mut, row, to++, items[i]);
      continue;
    }
    for (int64_t k = 0; k < a68_elems(from); k++)
      a68_elem_store(mut, row, to++,
                     *static_cast<void **>(a68_elem_at(from, k, 8)));
  }
  return row;
}

int32_t a68_single_int(a68_obj *row, const char *file, int line) {
  if (dims_of(as_row(row)) != 1 || a68_elems(row) != 1)
    a68_error(file, line, "a row of parameters of g must have one element; "
                          "give them one by one");
  return *static_cast<int32_t *>(a68_elem_at(row, 0, 4));
}

const a68_dim *a68_dimension(const a68_obj *obj, int32_t k, const char *file,
                             int line) {
  const a68_row *row = as_row(obj);
  if (k < 1 || k > dims_of(row)) {
    char text[96];
    std::snprintf(text, sizeof text,
                  "invalid dimension %d; shall be > 0 and <= %d",
                  static_cast<int>(k), dims_of(row));
    a68_error(file, line, text);
  }
  return &row->dim[k - 1];
}

// ---------------------------------------------------------------------------
// Trimmers.
// ---------------------------------------------------------------------------

void a68_trim_start(a68_trim *t, a68_obj *row) {
  t->row = as_row(row);
  t->offset = t->row->offset;
  t->from = t->to = 0;
}

void a68_trim_sub(a68_trim *t, int32_t sub, const char *file, int line) {
  t->offset += a68_index(as_object(t->row), t->from++, sub, file, line);
}

void a68_trim_bounds(a68_trim *t, int flags, int64_t lower, int64_t upper,
                     int64_t at, const char *file, int line) {
  const a68_dim &d = t->row->dim[t->from++];
  char text[96];
  if (!(flags & A68_LOWER))
    lower = d.lwb;
  if (!(flags & A68_UPPER))
    upper = d.upb;
  if (lower < d.lwb) {
    std::snprintf(text, sizeof text, "lower bound %lld must be >= %lld",
                  static_cast<long long>(lower), static_cast<long long>(d.lwb));
    a68_error(file, line, text);
  }
  if (upper > d.upb) {
    std::snprintf(text, sizeof text, "upper bound %lld must be <= %lld",
                  static_cast<long long>(upper), static_cast<long long>(d.upb));
    a68_error(file, line, text);
  }
  // This can be any number if the slice is empty.
  t->offset += (lower - d.lwb) * d.stride;
  if (flags & A68_REVISED) {
    int64_t shift = lower - (flags & A68_AT ? at : 1);
    lower -= shift;
    upper -= shift;
  }
  t->dim[t->to++] = {static_cast<int32_t>(lower), static_cast<int32_t>(upper),
                     d.stride};
}

a68_obj *a68_trim_end(a68_mut *mut, a68_trim *t) {
  a68_row *row = new_row(mut, t->row->elements, t->offset, t->row->path, t->to);
  copy_items(t->dim, t->to, row->dim);
  return as_object(row);
}

// ---------------------------------------------------------------------------
// Strings.
// ---------------------------------------------------------------------------

a68_obj *a68_string(a68_mut *mut, const int32_t *text, int64_t n) {
  int32_t *to;
  a68_obj *string = new_text(mut, n, &to);
  if (n)
    std::memcpy(to, text, static_cast<size_t>(n) * 4);
  return string;
}

a68_obj *a68_new_elements(a68_mut *mut, const a68_desc *elem, int64_t n) {
  return new_elements(mut, elem, n);
}

a68_obj *a68_foreign_text(a68_mut *mut, a68_obj *text) {
  return as_row(text)->path ? a68_copy_row(mut, text, &a68_ints) : text;
}

a68_obj *a68_foreign_row(a68_mut *mut, a68_obj *row, const a68_desc *elem) {
  return as_row(row)->path ? a68_copy_row(mut, row, elem) : row;
}

static void check_foreign_length(size_t length, const char *file, int line) {
  if (length > static_cast<size_t>(A68_MAX_ELEMENTS))
    a68_error(file, line, "a row from a C function has too many elements");
}

a68_obj *a68_foreign_result(a68_mut *mut, const a68_desc *elem,
                            const void *from, size_t length, const char *file,
                            int line) {
  check_foreign_length(length, file, line);
  if (length && !from)
    a68_error(file, line, "a C function yielded no elements for a row");
  int64_t bounds[] = {1, static_cast<int64_t>(length)};
  return a68_new_row(mut, elem, 1, bounds);
}

void a68_foreign_set(a68_mut *mut, a68_obj *row, int64_t i, a68_obj *value) {
  a68_obj *elements = as_row(row)->elements;
  a68_store(mut, elements,
            static_cast<a68_slot *>(
                a68_element(elements, as_row(row)->offset + i, 8)),
            value);
}

void *a68_foreign_array(size_t n, size_t size, const char *file, int line) {
  if (!n)
    return nullptr;
  void *array = std::calloc(n, size);
  if (!array)
    a68_error(file, line, "no memory for the structures of a C function");
  return array;
}

void a68_foreign_free(void *array) {
  std::free(array);
}

// The elements that the names of C variables of 4 and of 8 bytes refer to.
static struct {
  uintptr_t header;
  int64_t count, first;
} a68_foreign_elements[] = {
    {reinterpret_cast<uintptr_t>(&a68_ints) | A68_LIVE, A68_FOREIGN, 0},
    {reinterpret_cast<uintptr_t>(&a68_longs) | A68_LIVE, A68_FOREIGN, 0}};

a68_obj *a68_foreign_name(a68_mut *mut, void *address, uint32_t size) {
  if (!address)
    return nullptr;
  auto &elements = a68_foreign_elements[size == 8];
  a68_obj *name = a68_new(mut, &a68_elem_name);
  name->s[0].p = &elements;
  name->s[1].l = (reinterpret_cast<intptr_t>(address) -
                  reinterpret_cast<intptr_t>(&elements.first)) /
                 static_cast<int32_t>(size);
  return name;
}

a68_obj *a68_foreign_row_name(a68_mut *mut, void *address, size_t length,
                              uint32_t size, const char *file, int line) {
  if (!address)
    return nullptr;
  check_foreign_length(length, file, line);
  a68_obj *first = a68_foreign_name(mut, address, size);
  a68_row *row = new_row(mut, first, 0, A68_IN_C, 1);
  row->dim[0] = {1, static_cast<int32_t>(length), 1};
  return a68_location(mut, as_object(row));
}

a68_obj *a68_concat(a68_mut *mut, a68_obj *a, a68_obj *b) {
  int64_t n = text_length(a), m = text_length(b);
  int32_t *to;
  a68_obj *string = new_text(mut, n + m, &to);
  get_text(to, a);
  get_text(to + n, b);
  return string;
}

a68_obj *a68_concat_sc(a68_mut *mut, a68_obj *a, int32_t b) {
  int64_t n = text_length(a);
  int32_t *to;
  a68_obj *string = new_text(mut, n + 1, &to);
  get_text(to, a);
  to[n] = b;
  return string;
}

a68_obj *a68_concat_cs(a68_mut *mut, int32_t a, a68_obj *b) {
  int64_t n = text_length(b);
  int32_t *to;
  a68_obj *string = new_text(mut, n + 1, &to);
  to[0] = a;
  get_text(to + 1, b);
  return string;
}

a68_obj *a68_concat_cc(a68_mut *mut, int32_t a, int32_t b) {
  int32_t text[] = {a, b};
  return a68_string(mut, text, 2);
}

a68_obj *a68_append(a68_mut *mut, a68_obj *a, a68_obj *b) {
  int64_t n = text_length(a), m = text_length(b);
  a68_obj *elements = make_room(mut, a, m);
  get_text(text_of(elements) + n, b);
  return appended(mut, elements, n + m);
}

a68_obj *a68_append_c(a68_mut *mut, a68_obj *a, int32_t b) {
  int64_t n = text_length(a);
  a68_obj *elements = make_room(mut, a, 1);
  text_of(elements)[n] = b;
  return appended(mut, elements, n + 1);
}

a68_obj *a68_repeat(a68_mut *mut, a68_obj *a, int32_t times) {
  int64_t n = text_length(a), k = times < 0 ? 0 : times;
  int32_t *to;
  a68_obj *string = new_text(mut, n * k, &to);
  for (int64_t i = 0; i < k; i++)
    get_text(to + i * n, a);
  return string;
}

a68_obj *a68_repeat_c(a68_mut *mut, int32_t a, int32_t times) {
  int64_t k = times < 0 ? 0 : times;
  int32_t *to;
  a68_obj *string = new_text(mut, k, &to);
  fill_items(to, k, a);
  return string;
}

int a68_compare(a68_obj *a, a68_obj *b) {
  int64_t n = text_length(a), m = text_length(b);
  int64_t s = as_row(a)->dim[0].stride, t = as_row(b)->dim[0].stride;
  for (int64_t i = 0; i < n && i < m; i++) {
    int32_t x = *static_cast<int32_t *>(a68_elem_at(a, i * s, 4));
    int32_t y = *static_cast<int32_t *>(a68_elem_at(b, i * t, 4));
    if (x != y)
      return x < y ? -1 : 1;
  }
  return n < m ? -1 : n > m;
}

int32_t a68_char_in_string(a68_mut *, int32_t c, a68_obj *name, a68_obj *s) {
  const a68_dim &d = as_row(s)->dim[0];
  for (int64_t i = 0; i < length(d); i++)
    if (*static_cast<int32_t *>(a68_elem_at(s, i * d.stride, 4)) == c) {
      if (name)
        *static_cast<int32_t *>(a68_at(name, "", 0)) =
            static_cast<int32_t>(d.lwb + i);
      return 1;
    }
  return 0;
}

}  // extern "C"
