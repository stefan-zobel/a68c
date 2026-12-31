// a68c runtime of the C back end: the lists of the module Lists.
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

// The module Lists (backend/lib/lists.a68).
//
// The elements are in chunks that never move, each twice as long as the one
// before, so that the names of elements (i AT l) stay valid when the list
// grows.  A name refers to a place: after a REMOVE it refers to the element
// that is there then.

#include "a68_collections.h"

#include <cmath>
#include <cstdlib>

namespace {

using namespace a68;

struct List {
  uintptr_t header;
  a68_slot chunks; // the elements of the chunks, or null
  a68_slot empty;  // of a Stringlist: what the unused places hold
  int64_t n;       // the number of elements
};

constexpr uint16_t kPointers[] = {0, 1};
const a68_desc list_desc = {A68_SIZE(3), 3, 2, 0, 0, kPointers, nullptr,
                            nullptr};

constexpr int kFirstBits = 3; // the first chunk has room for 8 elements

int chunk_of(int64_t i) {
  return 63 - kFirstBits -
         __builtin_clzll(static_cast<uint64_t>(i) + (1 << kFirstBits));
}
int64_t chunk_length(int k) { return int64_t{1} << (k + kFirstBits); }
int64_t chunk_start(int k) { return chunk_length(k) - (1 << kFirstBits); }

// Whether A comes before B; for reals -0.0 comes before 0.0, and NaN last.
template <typename T>
bool before(T a, T b) {
  return a < b;
}
template <typename T>
bool real_before(T a, T b) {
  if (std::isnan(a) || std::isnan(b))
    return !std::isnan(a);
  return a < b || (a == b && std::signbit(a) && !std::signbit(b));
}
template <>
bool before(float a, float b) {
  return real_before(a, b);
}
template <>
bool before(double a, double b) {
  return real_before(a, b);
}
template <>
bool before(a68_obj *a, a68_obj *b) {
  return a68_compare(a, b) < 0;
}

// Sort the N items at A by merging; B has room for as many.  The result is
// at the address that is returned.
template <typename T>
T *sort_items(T *a, T *b, int64_t n) {
  constexpr int64_t kRun = 8;
  int64_t sorted = 1;
  while (sorted < n && !before(a[sorted], a[sorted - 1]))
    sorted++;
  if (sorted == n)
    return a;
  for (int64_t start = 0; start < n; start += kRun) {
    int64_t end = start + kRun < n ? start + kRun : n;
    for (int64_t i = start + 1; i < end; i++) {
      T x = a[i];
      int64_t j = i;
      for (; j > start && before(x, a[j - 1]); j--)
        a[j] = a[j - 1];
      a[j] = x;
    }
  }
  for (int64_t run = kRun; run < n; run *= 2) {
    for (int64_t start = 0; start < n; start += 2 * run) {
      int64_t i = start, middle = start + run < n ? start + run : n;
      int64_t j = middle, end = middle + run < n ? middle + run : n;
      if (middle == end || !before(a[middle], a[middle - 1])) {
        std::memcpy(b + start, a + start,
                    static_cast<size_t>(end - start) * sizeof(T));
        continue;
      }
      for (int64_t k = start; k < end; k++)
        b[k] = j == end || (i < middle && !before(a[j], a[i])) ? a[i++]
                                                               : a[j++];
    }
    T *c = a;
    a = b;
    b = c;
  }
  return a;
}

template <typename Kind>
class Lists {
 public:
  using T = typename Kind::Value;

  static List *create(a68_mut *mut) {
    auto l = reinterpret_cast<List *>(a68_new(mut, &list_desc));
    if (Kind::kPointer)
      a68_store(mut, object(l), &l->empty, a68_string(mut, nullptr, 0));
    return l;
  }

  static List *of(a68_obj *l, const char *mode, const char *file, int line) {
    return checked<List>(l, &list_desc, mode, file, line);
  }

  static void check(const List *l, int32_t i, const char *mode,
                    const char *file, int line) {
    if (A68_UNLIKELY(i < 1 || i > l->n)) {
      char text[100];
      std::snprintf(text, sizeof text, "index %d out of range [1:%d] of %s",
                    static_cast<int>(i), static_cast<int>(l->n), mode);
      a68_error(file, line, text);
    }
  }

  static a68_obj *chunk(const List *l, int k) {
    return pointer(*static_cast<a68_slot *>(
        a68_element(pointer(l->chunks), k, sizeof(a68_slot))));
  }

  // The place of element I, counted from 0, and the chunk that it is in.
  static T *at(const List *l, int64_t i, a68_obj **holder) {
    int k = chunk_of(i);
    *holder = chunk(l, k);
    return element<Kind>(*holder, i - chunk_start(k));
  }

  static T get(const List *l, int64_t i) {
    a68_obj *holder;
    return *at(l, i, &holder);
  }

  static void set(a68_mut *mut, List *l, int64_t i, T value) {
    a68_obj *holder;
    T *place = at(l, i, &holder);
    Kind::store(mut, holder, place, value);
  }

  // VALUE belongs to the list from here on.
  static void add(a68_mut *mut, List *l, T value) {
    int k = chunk_of(l->n);
    if (l->n == chunk_start(k))
      make_chunk(mut, l, k);
    set(mut, l, l->n, value);
    l->n++;
  }

  static a68_obj *name(a68_mut *mut, const List *l, int64_t i) {
    int k = chunk_of(i);
    a68_obj *name = a68_new(mut, &a68_elem_name);
    name->s[0].p = chunk(l, k);
    name->s[1].l = i - chunk_start(k);
    return name;
  }

  static T remove(a68_mut *mut, List *l, int64_t i) {
    T value = get(l, i);
    if (Kind::kPointer) {
      for (; i < l->n - 1; i++)
        set(mut, l, i, get(l, i + 1));
    } else {
      for (int k = chunk_of(i); i < l->n - 1; k++) {
        int64_t end = chunk_start(k) + chunk_length(k);
        bool more = end < l->n;
        int64_t moved = (more ? end : l->n) - i - 1;
        a68_obj *holder;
        T *to = at(l, i, &holder);
        std::memmove(to, to + 1, static_cast<size_t>(moved) * sizeof(T));
        i += moved;
        if (more)
          to[moved] = get(l, ++i);
        else
          break;
        // Element I was moved to the end of the chunk before.
      }
    }
    l->n--;
    forget(mut, l, l->n);
    return value;
  }

  static void clear(a68_mut *mut, List *l) {
    if (Kind::kPointer)
      for (int64_t i = 0; i < l->n; i++)
        forget(mut, l, i);
    l->n = 0;
  }

  static a68_obj *to_row(a68_mut *mut, const List *l) {
    a68_obj *row = new_row(mut, Kind::row_elements(), l->n);
    if constexpr (Kind::kPointer) {
      for (int64_t i = 0; i < l->n; i++)
        a68_elem_store(mut, row, i, Kind::copy(mut, get(l, i)));
    } else if (l->n) {
      copy_out(l, static_cast<T *>(a68_elem_at(row, 0, sizeof(T))));
    }
    return row;
  }

  static List *of_row(a68_mut *mut, a68_obj *row) {
    List *l = create(mut);
    int64_t n = length(row), stride = a68_first_dimension(row)->stride;
    for (int64_t i = 0; i < n; i++)
      add(mut, l, Kind::copy(mut, *static_cast<T *>(a68_elem_at(
                                       row, i * stride, sizeof(T)))));
    return l;
  }

  static void sort(a68_mut *mut, List *l) {
    if (l->n < 2)
      return;
    size_t n = static_cast<size_t>(l->n);
    // Nothing is allocated in the heap until the elements are back.
    auto items = static_cast<T *>(std::malloc(2 * n * sizeof(T)));
    if (!items)
      a68_error("a68c", 0, "no memory to sort a list");
    copy_out(l, items);
    T *sorted = sort_items(items, items + n, l->n);
    if constexpr (Kind::kPointer) {
      for (int64_t i = 0; i < l->n; i++)
        set(mut, l, i, sorted[i]);
    } else {
      copy_in(l, sorted);
    }
    std::free(items);
  }

  static int32_t index_of(const List *l, T value) {
    for (int64_t i = 0; i < l->n;) {
      int k = chunk_of(i);
      int64_t end = chunk_start(k) + chunk_length(k);
      a68_obj *holder;
      const T *p = at(l, i, &holder);
      for (end = end < l->n ? end : l->n; i < end; i++, p++)
        if (Kind::equal(*p, value))
          return static_cast<int32_t>(i + 1);
    }
    return 0;
  }

 private:
  static a68_obj *object(List *l) { return reinterpret_cast<a68_obj *>(l); }

  static void forget(a68_mut *mut, List *l, int64_t i) {
    if constexpr (Kind::kPointer)
      set(mut, l, i, pointer(l->empty));
  }

  // The number of bytes that are used in chunk K.
  static size_t used(const List *l, int k) {
    int64_t m = l->n - chunk_start(k), all = chunk_length(k);
    return static_cast<size_t>(m < all ? m : all) * sizeof(T);
  }

  static void copy_out(const List *l, T *to) {
    for (int k = 0; chunk_start(k) < l->n; k++)
      std::memcpy(to + chunk_start(k), element<Kind>(chunk(l, k), 0),
                  used(l, k));
  }

  static void copy_in(const List *l, const T *from) {
    for (int k = 0; chunk_start(k) < l->n; k++)
      std::memcpy(element<Kind>(chunk(l, k), 0), from + chunk_start(k),
                  used(l, k));
  }

  // Make chunk K, unless the list was longer before.
  static void make_chunk(a68_mut *mut, List *l, int k) {
    a68_obj *chunks = pointer(l->chunks);
    int64_t room = chunks ? chunks->s[0].l : 0;
    if (k >= room) {
      a68_obj *more = a68_new_elements(mut, &a68_pointers, room ? 2 * room : 4);
      for (int64_t i = 0; i < room; i++)
        a68_store(mut, more, &more->s[1 + i], chunks->s[1 + i].p);
      a68_store(mut, object(l), &l->chunks, more);
      chunks = more;
    }
    if (!chunks->s[1 + k].p)
      a68_store(mut, chunks, &chunks->s[1 + k],
                a68_new_elements(mut, Kind::elements(), chunk_length(k)));
  }
};

}  // namespace

#define LIST(NAME, MODE, KIND)                                               \
  a68_obj *a68_jlib_##NAME##_create(a68_mut *mut, const char *, int) {       \
    return reinterpret_cast<a68_obj *>(Lists<KIND>::create(mut));            \
  }                                                                          \
  a68_obj *a68_jlib_##NAME##_withCapacity(a68_mut *mut, int32_t,             \
                                          const char *, int) {               \
    return reinterpret_cast<a68_obj *>(Lists<KIND>::create(mut));            \
  }                                                                          \
  a68_obj *a68_jlib_##NAME##_ofArray(a68_mut *mut, a68_obj *row,             \
                                     const char *, int) {                    \
    return reinterpret_cast<a68_obj *>(Lists<KIND>::of_row(mut, row));       \
  }                                                                          \
  void a68_jlib_##NAME##_add(a68_mut *mut, a68_obj *l, KIND::Value x,        \
                             const char *file, int line) {                   \
    List *list = Lists<KIND>::of(l, MODE, file, line);                       \
    Lists<KIND>::add(mut, list, KIND::copy(mut, x));                         \
  }                                                                          \
  int32_t a68_jlib_##NAME##_size(a68_mut *, a68_obj *l, const char *file,    \
                                 int line) {                                 \
    return static_cast<int32_t>(Lists<KIND>::of(l, MODE, file, line)->n);    \
  }                                                                          \
  KIND::Value a68_jlib_##NAME##_get(a68_mut *mut, a68_obj *l, int32_t i,     \
                                    const char *file, int line) {            \
    List *list = Lists<KIND>::of(l, MODE, file, line);                       \
    Lists<KIND>::check(list, i, MODE, file, line);                           \
    return KIND::copy(mut, Lists<KIND>::get(list, i - 1));                   \
  }                                                                          \
  a68_obj *a68_jlib_##NAME##_at(a68_mut *mut, a68_obj *l, int32_t i,         \
                                const char *file, int line) {                \
    List *list = Lists<KIND>::of(l, MODE, file, line);                       \
    Lists<KIND>::check(list, i, MODE, file, line);                           \
    return Lists<KIND>::name(mut, list, i - 1);                              \
  }                                                                          \
  KIND::Value a68_jlib_##NAME##_removeLast(a68_mut *mut, a68_obj *l,         \
                                           const char *file, int line) {     \
    List *list = Lists<KIND>::of(l, MODE, file, line);                       \
    if (!list->n)                                                            \
      a68_error(file, line, "remove from an empty " MODE);                   \
    return Lists<KIND>::remove(mut, list, list->n - 1);                      \
  }                                                                          \
  KIND::Value a68_jlib_##NAME##_removeAt(a68_mut *mut, a68_obj *l,           \
                                         int32_t i, const char *file,        \
                                         int line) {                         \
    List *list = Lists<KIND>::of(l, MODE, file, line);                       \
    Lists<KIND>::check(list, i, MODE, file, line);                           \
    return Lists<KIND>::remove(mut, list, i - 1);                            \
  }                                                                          \
  void a68_jlib_##NAME##_clear(a68_mut *mut, a68_obj *l, const char *file,   \
                               int line) {                                   \
    Lists<KIND>::clear(mut, Lists<KIND>::of(l, MODE, file, line));           \
  }                                                                          \
  a68_obj *a68_jlib_##NAME##_toArray(a68_mut *mut, a68_obj *l,               \
                                     const char *file, int line) {           \
    return Lists<KIND>::to_row(mut, Lists<KIND>::of(l, MODE, file, line));   \
  }                                                                          \
  void a68_jlib_##NAME##_sort(a68_mut *mut, a68_obj *l, const char *file,    \
                              int line) {                                    \
    Lists<KIND>::sort(mut, Lists<KIND>::of(l, MODE, file, line));            \
  }                                                                          \
  int32_t a68_jlib_##NAME##_indexOf(a68_mut *, a68_obj *l, KIND::Value x,    \
                                    const char *file, int line) {            \
    return Lists<KIND>::index_of(Lists<KIND>::of(l, MODE, file, line), x);   \
  }

extern "C" {

LIST(IntList, "Intlist", Plain<int32_t>)
LIST(LongIntList, "Longintlist", Plain<int64_t>)
LIST(RealList, "Reallist", Plain<float>)
LIST(LongRealList, "Longreallist", Plain<double>)
LIST(BoolList, "Boollist", Plain<int32_t>)
LIST(StringList, "Stringlist", String)

}  // extern "C"
