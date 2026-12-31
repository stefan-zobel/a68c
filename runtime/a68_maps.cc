// a68c runtime of the C back end: the maps of the module Hashmaps.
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

// The module Hashmaps (backend/lib/hashmaps.a68).
//
// The entries are in the order in which their keys were inserted, in parallel
// arrays: the keys, their hash values and the locations of the values.  The
// index, a power of two of numbers and at most half full, holds the number of
// an entry + 1, or 0 for a free slot, and is searched with linear probing.  A
// removed entry loses its location and stays in the index until the arrays
// are made anew.
//
// Every value has a location of its own.  That is the name which k AT m
// yields, so it stays valid when the map grows; after the key was removed it
// is no longer part of the map.

#include "a68_collections.h"
#include "a68_io.h"

namespace {

using namespace a68;

struct Map {
  uintptr_t header;
  a68_slot index, keys, hashes, values;
  int64_t n;    // the entries, with the removed ones
  int64_t live; // those that were not removed
  int64_t last; // the entry that was found last, or -1
};

constexpr uint16_t kPointers[] = {0, 1, 2, 3};
const a68_desc map_desc = {A68_SIZE(7), 7, 4, 0, 0, kPointers, nullptr,
                           nullptr};

constexpr uint32_t kFactor = 0x9e3779b9;

struct IntKey : Plain<int32_t> {
  static uint32_t hash(int32_t k) {
    uint32_t h = static_cast<uint32_t>(k) * kFactor;
    return h ^ h >> 16;
  }
  [[noreturn]] static void missing(int32_t k, const char *mode,
                                   const char *file, int line) {
    char text[100];
    std::snprintf(text, sizeof text, "key %d not in %s", static_cast<int>(k),
                  mode);
    a68_error(file, line, text);
  }
};

struct LongKey : Plain<int64_t> {
  static uint32_t hash(int64_t k) {
    auto u = static_cast<uint64_t>(k);
    uint32_t h = static_cast<uint32_t>(u ^ u >> 32) * kFactor;
    return h ^ h >> 16;
  }
  [[noreturn]] static void missing(int64_t k, const char *mode,
                                   const char *file, int line) {
    char text[100];
    std::snprintf(text, sizeof text, "key %lld not in %s",
                  static_cast<long long>(k), mode);
    a68_error(file, line, text);
  }
};

struct StringKey : String {
  static uint32_t hash(a68_obj *k) {
    int64_t n = length(k), stride = a68_first_dimension(k)->stride;
    uint32_t h = 1;
    if (stride == 1 && n && !reinterpret_cast<a68_row *>(k)->path) {
      auto text = static_cast<const int32_t *>(a68_elem_at(k, 0, 4));
      for (int64_t i = 0; i < n; i++)
        h = 31 * h + static_cast<uint32_t>(text[i]);
    } else {
      for (int64_t i = 0; i < n; i++)
        h = 31 * h + *static_cast<uint32_t *>(a68_elem_at(k, i * stride, 4));
    }
    h *= kFactor;
    return h ^ h >> 16;
  }
  [[noreturn]] static void missing(a68_obj *k, const char *mode,
                                   const char *file, int line) {
    a68_missing_key(k, mode, file, line);
  }
};

template <typename Key, typename Kind>
class Maps {
 public:
  using K = typename Key::Value;
  using V = typename Kind::Value;
  using Values = Kind;

  static Map *create(a68_mut *mut, int64_t capacity) {
    auto m = reinterpret_cast<Map *>(a68_new(mut, &map_desc));
    make_arrays(mut, m, capacity);
    return m;
  }

  static Map *of(a68_obj *m, const char *mode, const char *file, int line) {
    return checked<Map>(m, &map_desc, mode, file, line);
  }

  // The entry with the key K, which has the hash value H, or -1.
  static int64_t find(Map *m, K k, uint32_t h) {
    if (m->last >= 0 && is_entry(m, m->last, k, h))
      return m->last;
    a68_obj *index = pointer(m->index);
    const int32_t *slots = element<Plain<int32_t>>(index, 0);
    uint64_t mask = static_cast<uint64_t>(index->s[0].l) - 1;
    for (uint64_t i = h & mask;; i = (i + 1) & mask) {
      int64_t e = int64_t{slots[i]} - 1;
      if (e < 0)
        return -1;
      if (is_entry(m, e, k, h))
        return m->last = e;
    }
  }

  // The location of the value of the key K, which is inserted if it is not
  // in the map.
  static a68_obj *at(a68_mut *mut, Map *m, K k) {
    uint32_t h = Key::hash(k);
    int64_t e = find(m, k, h);
    if (e >= 0)
      return cell(m, e);
    a68_obj *value = a68_new(mut, Kind::cell());
    if constexpr (Kind::kPointer)
      a68_store(mut, value, &value->s[0], Kind::zero(mut));
    K key = Key::copy(mut, k);
    if (m->n == pointer(m->keys)->s[0].l)
      rebuild(mut, m);
    e = m->n++;
    enter(mut, m, e, key, h, value);
    m->live++;
    m->last = e;
    return value;
  }

  static V get(Map *m, K k, const char *mode, const char *file, int line) {
    int64_t e = find(m, k, Key::hash(k));
    if (A68_UNLIKELY(e < 0))
      Key::missing(k, mode, file, line);
    return value(m, e);
  }

  static bool contains(Map *m, K k) { return find(m, k, Key::hash(k)) >= 0; }

  static bool remove(Map *m, K k) {
    int64_t e = find(m, k, Key::hash(k));
    if (e < 0)
      return false;
    pointer(m->values)->s[1 + e].p = nullptr;
    if constexpr (Key::kPointer)
      pointer(m->keys)->s[1 + e].p = nullptr;
    m->live--;
    m->last = -1;
    return true;
  }

  static void clear(Map *m) {
    auto n = static_cast<size_t>(m->n);
    std::memset(&pointer(m->values)->s[1], 0, n * sizeof(a68_slot));
    if constexpr (Key::kPointer)
      std::memset(&pointer(m->keys)->s[1], 0, n * sizeof(a68_slot));
    a68_obj *index = pointer(m->index);
    std::memset(&index->s[1], 0, static_cast<size_t>(index->s[0].l) * 4);
    m->n = m->live = 0;
    m->last = -1;
  }

  static a68_obj *keys(a68_mut *mut, Map *m) {
    return row<Key>(mut, m, [](Map *map, int64_t e) {
      return *element<Key>(pointer(map->keys), e);
    });
  }

  static a68_obj *values(a68_mut *mut, Map *m) {
    return row<Kind>(mut, m, value);
  }

 private:
  static a68_obj *object(Map *m) { return reinterpret_cast<a68_obj *>(m); }

  static a68_obj *cell(const Map *m, int64_t e) {
    return pointer(pointer(m->values)->s[1 + e]);
  }

  static V value(Map *m, int64_t e) {
    return *reinterpret_cast<V *>(&cell(m, e)->s[0]);
  }

  static bool is_entry(const Map *m, int64_t e, K k, uint32_t h) {
    return *element<Plain<uint32_t>>(pointer(m->hashes), e) == h &&
           cell(m, e) && Key::equal(*element<Key>(pointer(m->keys), e), k);
  }

  // New arrays for CAPACITY entries, without any.
  static void make_arrays(a68_mut *mut, Map *m, int64_t capacity) {
    if (capacity < 8)
      capacity = 8;
    int64_t slots = 16;
    while (slots < 2 * capacity)
      slots *= 2;
    a68_obj *keys = a68_new_elements(mut, Key::elements(), capacity);
    a68_obj *hashes = a68_new_elements(mut, &a68_ints, capacity);
    a68_obj *values = a68_new_elements(mut, &a68_pointers, capacity);
    a68_obj *index = a68_new_elements(mut, &a68_ints, slots);
    a68_store(mut, object(m), &m->keys, keys);
    a68_store(mut, object(m), &m->hashes, hashes);
    a68_store(mut, object(m), &m->values, values);
    a68_store(mut, object(m), &m->index, index);
    m->last = -1;
  }

  // Set the entry E, which is not in use.
  static void enter(a68_mut *mut, Map *m, int64_t e, K key, uint32_t h,
                    a68_obj *value) {
    a68_obj *keys = pointer(m->keys), *values = pointer(m->values);
    Key::store(mut, keys, element<Key>(keys, e), key);
    *element<Plain<uint32_t>>(pointer(m->hashes), e) = h;
    a68_store(mut, values, &values->s[1 + e], value);
    a68_obj *index = pointer(m->index);
    int32_t *slots = element<Plain<int32_t>>(index, 0);
    uint64_t mask = static_cast<uint64_t>(index->s[0].l) - 1;
    uint64_t i = h & mask;
    while (slots[i])
      i = (i + 1) & mask;
    slots[i] = static_cast<int32_t>(e + 1);
  }

  // Drop the removed entries and make room for more.
  static void rebuild(a68_mut *mut, Map *m) {
    a68_obj *keys = pointer(m->keys), *hashes = pointer(m->hashes);
    a68_obj *values = pointer(m->values);
    int64_t n = m->n, e = 0;
    make_arrays(mut, m, n - m->live > n / 2 ? n : n + (n >> 1) + 1);
    for (int64_t i = 0; i < n; i++)
      if (a68_obj *value = pointer(values->s[1 + i]))
        enter(mut, m, e++, *element<Key>(keys, i),
              *element<Plain<uint32_t>>(hashes, i), value);
    m->n = e;
  }

  // The row of what ITEM yields for the entries.
  template <typename Of, typename Item>
  static a68_obj *row(a68_mut *mut, Map *m, Item item) {
    a68_obj *row = new_row(mut, Of::row_elements(), m->live);
    int64_t j = 0;
    for (int64_t e = 0; e < m->n; e++) {
      if (!cell(m, e))
        continue;
      if constexpr (Of::kPointer)
        a68_elem_store(mut, row, j, Of::copy(mut, item(m, e)));
      else
        *static_cast<typename Of::Value *>(
            a68_elem_at(row, j, sizeof(typename Of::Value))) = item(m, e);
      j++;
    }
    return row;
  }
};

}  // namespace

#define MAP(NAME, MODE, ...)                                                 \
  a68_obj *a68_jlib_##NAME##_create(a68_mut *mut, const char *, int) {       \
    return reinterpret_cast<a68_obj *>(__VA_ARGS__::create(mut, 8));         \
  }                                                                          \
  a68_obj *a68_jlib_##NAME##_withCapacity(a68_mut *mut, int32_t capacity,    \
                                          const char *, int) {               \
    return reinterpret_cast<a68_obj *>(__VA_ARGS__::create(mut, capacity));  \
  }                                                                          \
  a68_obj *a68_jlib_##NAME##_at(a68_mut *mut, a68_obj *m, __VA_ARGS__::K k,  \
                                const char *file, int line) {                \
    return __VA_ARGS__::at(mut, __VA_ARGS__::of(m, MODE, file, line), k);    \
  }                                                                          \
  __VA_ARGS__::V a68_jlib_##NAME##_get(a68_mut *mut, a68_obj *m,             \
                                       __VA_ARGS__::K k, const char *file,   \
                                       int line) {                           \
    return __VA_ARGS__::Values::copy(                                        \
        mut, __VA_ARGS__::get(__VA_ARGS__::of(m, MODE, file, line), k, MODE, \
                              file, line));                                  \
  }                                                                          \
  int32_t a68_jlib_##NAME##_contains(a68_mut *, a68_obj *m,                  \
                                     __VA_ARGS__::K k, const char *file,     \
                                     int line) {                             \
    return __VA_ARGS__::contains(__VA_ARGS__::of(m, MODE, file, line), k);   \
  }                                                                          \
  int32_t a68_jlib_##NAME##_remove(a68_mut *, a68_obj *m, __VA_ARGS__::K k,  \
                                   const char *file, int line) {             \
    return __VA_ARGS__::remove(__VA_ARGS__::of(m, MODE, file, line), k);     \
  }                                                                          \
  int32_t a68_jlib_##NAME##_size(a68_mut *, a68_obj *m, const char *file,    \
                                 int line) {                                 \
    return static_cast<int32_t>(__VA_ARGS__::of(m, MODE, file, line)->live); \
  }                                                                          \
  void a68_jlib_##NAME##_clear(a68_mut *, a68_obj *m, const char *file,      \
                               int line) {                                   \
    __VA_ARGS__::clear(__VA_ARGS__::of(m, MODE, file, line));                \
  }                                                                          \
  a68_obj *a68_jlib_##NAME##_keys(a68_mut *mut, a68_obj *m,                  \
                                  const char *file, int line) {              \
    return __VA_ARGS__::keys(mut, __VA_ARGS__::of(m, MODE, file, line));     \
  }                                                                          \
  a68_obj *a68_jlib_##NAME##_values(a68_mut *mut, a68_obj *m,                \
                                    const char *file, int line) {            \
    return __VA_ARGS__::values(mut, __VA_ARGS__::of(m, MODE, file, line));   \
  }

// The maps from the keys KEY.
#define MAPS(NAME, MODE, KEY)                                                \
  MAP(NAME##IntMap, MODE "_int_map", Maps<KEY, Plain<int32_t>>)              \
  MAP(NAME##LongIntMap, MODE "_long_int_map", Maps<KEY, Plain<int64_t>>)     \
  MAP(NAME##RealMap, MODE "_real_map", Maps<KEY, Plain<float>>)              \
  MAP(NAME##LongRealMap, MODE "_long_real_map", Maps<KEY, Plain<double>>)    \
  MAP(NAME##BoolMap, MODE "_bool_map", Maps<KEY, Plain<int32_t>>)            \
  MAP(NAME##StringMap, MODE "_string_map", Maps<KEY, String>)

extern "C" {

MAPS(Int, "Int", IntKey)
MAPS(LongInt, "Long_int", LongKey)
MAPS(String, "String", StringKey)

}  // extern "C"
