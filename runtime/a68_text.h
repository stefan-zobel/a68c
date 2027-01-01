// a68c runtime of the C back end: text in UTF-8, internal.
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

#ifndef A68_TEXT_H
#define A68_TEXT_H

#include "a68.h"
#include "a68_io.h"

#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace a68 {

inline constexpr int32_t kReplacement = 0xfffd;

inline bool is_character(int32_t c) {
  return c >= 0 && c <= 0x10ffff && !(c >= 0xd800 && c < 0xe000);
}

// Write C in UTF-8 to TO; the number of bytes.
inline size_t encode(int32_t c, char *to) {
  auto u = static_cast<uint32_t>(c);
  if (u < 0x80) {
    to[0] = static_cast<char>(u);
    return 1;
  }
  size_t n = u < 0x800 ? 2 : u < 0x10000 ? 3 : 4;
  for (size_t i = n - 1; i > 0; i--, u >>= 6)
    to[i] = static_cast<char>(0x80 | (u & 0x3f));
  to[0] = static_cast<char>((n == 2 ? 0xc0 : n == 3 ? 0xe0 : 0xf0) | u);
  return n;
}

// Decode one character.  NEXT yields the next byte or -1 at the end, and
// KEEP gets a byte that does not belong to the character.  Every maximal
// part of an invalid sequence gives one replacement character.  The result
// is -1 at the end.
template <typename Next, typename Keep>
int32_t decode(Next next, Keep keep) {
  int c = next();
  if (c < 0x80)
    return c;
  int more, low = 0x80, high = 0xbf;
  int32_t result;
  if (c >= 0xc2 && c <= 0xdf) {
    more = 1;
    result = c & 0x1f;
  } else if (c >= 0xe0 && c <= 0xef) {
    more = 2;
    result = c & 0x0f;
    if (c == 0xe0)
      low = 0xa0;
    else if (c == 0xed)
      high = 0x9f;
  } else if (c >= 0xf0 && c <= 0xf4) {
    more = 3;
    result = c & 0x07;
    if (c == 0xf0)
      low = 0x90;
    else if (c == 0xf4)
      high = 0x8f;
  } else {
    return kReplacement;
  }
  for (; more > 0; more--) {
    int d = next();
    if (d < 0)
      return kReplacement;
    if (d < low || d > high) {
      keep(d);
      return kReplacement;
    }
    result = result << 6 | (d & 0x3f);
    low = 0x80;
    high = 0xbf;
  }
  return result;
}

template <typename T>
T *grow(T *items, size_t count) {
  auto p = static_cast<T *>(std::realloc(items, count * sizeof(T)));
  if (!p) {
    a68_flush_output();
    a68_write_all(2, "Virtual memory exhausted\n", 25);
    std::_Exit(128 + 6);
  }
  return p;
}

// Items outside the heap, which grow at the end.
template <typename T>
class Buffer {
 public:
  Buffer() = default;
  ~Buffer() { std::free(data); }
  Buffer(const Buffer &) = delete;
  Buffer &operator=(const Buffer &) = delete;

  // Make room for N more items; the place for them.
  T *extend(size_t n) {
    if (size + n > room_)
      data = grow<T>(data, room_ = (size + n) * 2);
    return data + size;
  }
  void append(const T *items, size_t n) {
    if (n)
      std::memcpy(extend(n), items, n * sizeof(T));
    size += n;
  }
  void append(T item) { append(&item, 1); }
  // A zero after the end, which is not counted.
  T *terminated() {
    *extend(1) = 0;
    return data;
  }

  T *data = nullptr;
  size_t size = 0;

 private:
  size_t room_ = 0;
};

// A string of the program in UTF-8.  TEXT is null if it has a character
// without an encoding.
class Utf8 {
 public:
  explicit Utf8(a68_obj *string) {
    auto row = reinterpret_cast<a68_row *>(string);
    int64_t n = a68_elems(string), stride = row->dim[0].stride;
    if (static_cast<size_t>(n) * 4 + 1 > sizeof fixed_)
      text = heap_ = grow<char>(nullptr, static_cast<size_t>(n) * 4 + 1);
    else
      text = fixed_;
    for (int64_t i = 0; i < n; i++) {
      int32_t c =
          *static_cast<int32_t *>(a68_elem_at(string, i * stride, 4));
      if (!is_character(c)) {
        text = nullptr;
        return;
      }
      length += encode(c, text + length);
    }
    text[length] = 0;
  }
  ~Utf8() { std::free(heap_); }
  Utf8(const Utf8 &) = delete;
  Utf8 &operator=(const Utf8 &) = delete;

  char *text;
  size_t length = 0;

 private:
  char *heap_ = nullptr;
  char fixed_[1024];
};

// The characters of LENGTH bytes in UTF-8, in memory that the caller frees;
// their number in N.
inline int32_t *characters_of(const char *text, size_t length, int64_t *n) {
  auto at = reinterpret_cast<const unsigned char *>(text), end = at + length;
  int32_t *characters = grow<int32_t>(nullptr, length + 1);
  *n = 0;
  for (;;) {
    int32_t c =
        decode([&] { return at < end ? *at++ : -1; }, [&](int) { at--; });
    if (c < 0)
      break;
    characters[(*n)++] = c;
  }
  return characters;
}

inline a68_obj *string_of(a68_mut *mut, const char *text, size_t length) {
  int64_t n;
  int32_t *characters = characters_of(text, length, &n);
  a68_obj *result = a68_string(mut, characters, n);
  std::free(characters);
  return result;
}

inline a68_obj *string_of(a68_mut *mut, const char *text) {
  return string_of(mut, text, std::strlen(text));
}

#ifdef _WIN32
inline wchar_t *wide(const char *text) {
  int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
  wchar_t *result = grow<wchar_t>(nullptr, static_cast<size_t>(n) + 1);
  MultiByteToWideChar(CP_UTF8, 0, text, -1, result, n);
  return result;
}

inline char *narrow(const wchar_t *text) {
  int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr,
                              nullptr);
  char *result = grow<char>(nullptr, static_cast<size_t>(n) + 1);
  WideCharToMultiByte(CP_UTF8, 0, text, -1, result, n, nullptr, nullptr);
  return result;
}
#endif

}  // namespace a68

#endif
