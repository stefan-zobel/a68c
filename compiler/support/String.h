// The strings and collections of the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace a68c {

// One character of a source file: a byte, compared as an unsigned value.
using jchar = unsigned char;

// An immutable string of bytes that may be absent (null).  Copies share the
// text, which lives as long as the compiler.  The characters are bytes of
// the source file or of a name, so a comparison is one of bytes.
class String {
 public:
  constexpr String() : data(nullptr), len(0) {}
  constexpr String(std::nullptr_t) : data(nullptr), len(0) {}
  // A literal, or another NUL-terminated text that stays alive: the text is
  // not copied.  Null gives the null string.
  String(const char *literal)
      : data(literal), len(literal == nullptr ? 0 : static_cast<int>(std::strlen(literal))) {}
  String(const std::string &s) : data(copy(s.data(), s.size())), len(static_cast<int>(s.size())) {}
  String(const char *s, size_t n) : data(copy(s, n)), len(static_cast<int>(n)) {}

  // A string of the single character C.
  static String of(jchar c) {
    char ch = static_cast<char>(c);
    return String(&ch, 1);
  }

  bool isNull() const { return data == nullptr; }
  int length() const { return len; }
  bool isEmpty() const { return len == 0; }
  jchar charAt(int i) const { return static_cast<jchar>(data[i]); }
  const char *bytes() const { return data; }
  std::string str() const { return data == nullptr ? std::string() : std::string(data, len); }

  bool equals(const String &o) const {
    return data != nullptr && o.data != nullptr && len == o.len && std::memcmp(data, o.data, len) == 0;
  }
  // Whether this is the same string object as O, as == does in Java.
  bool same(const String &o) const { return data == o.data && len == o.len; }

  // The part from BEGIN up to END; the text is shared.
  String substring(int begin, int end) const {
    if (begin < 0 || end > len || begin > end) {
      throw std::out_of_range("substring");
    }
    return String(View{}, data + begin, end - begin);
  }
  String substring(int begin) const { return substring(begin, len); }

  int indexOf(jchar c, int from = 0) const {
    for (int i = std::max(from, 0); i < len; i++) {
      if (static_cast<jchar>(data[i]) == c) {
        return i;
      }
    }
    return -1;
  }
  int indexOf(const String &s, int from = 0) const {
    for (int i = std::max(from, 0); i + s.len <= len; i++) {
      if (std::memcmp(data + i, s.data, s.len) == 0) {
        return i;
      }
    }
    return -1;
  }
  int lastIndexOf(jchar c) const {
    for (int i = len - 1; i >= 0; i--) {
      if (static_cast<jchar>(data[i]) == c) {
        return i;
      }
    }
    return -1;
  }
  bool contains(const String &s) const { return indexOf(s) >= 0; }
  bool startsWith(const String &s, int at = 0) const {
    return at >= 0 && at + s.len <= len && std::memcmp(data + at, s.data, s.len) == 0;
  }
  bool endsWith(const String &s) const { return startsWith(s, len - s.len); }

  // Every FROM replaced by TO.
  String replace(const String &from, const String &to) const {
    if (from.len == 0) {
      return *this;
    }
    std::string r;
    int i = 0;
    while (i < len) {
      if (startsWith(from, i)) {
        r.append(to.data, to.len);
        i += from.len;
      } else {
        r += data[i++];
      }
    }
    return String(r);
  }
  String replace(jchar from, jchar to) const {
    std::string r(data, len);
    std::replace(r.begin(), r.end(), static_cast<char>(from), static_cast<char>(to));
    return String(r);
  }

  // The comparison of Java's String#compareTo.
  int compareTo(const String &o) const {
    int n = std::min(len, o.len);
    for (int i = 0; i < n; i++) {
      int d = charAt(i) - o.charAt(i);
      if (d != 0) {
        return d;
      }
    }
    return len - o.len;
  }

  // The hash code of Java's String#hashCode for characters below 256.
  int hashCode() const {
    unsigned h = 0;
    for (int i = 0; i < len; i++) {
      h = 31 * h + charAt(i);
    }
    return static_cast<int>(h);
  }

  // == and != compare with null only; use equals or same for two strings.
  bool operator==(std::nullptr_t) const { return data == nullptr; }
  bool operator!=(std::nullptr_t) const { return data != nullptr; }
  bool operator==(const String &) const = delete;
  bool operator!=(const String &) const = delete;

 private:
  struct View {};
  constexpr String(View, const char *d, int n) : data(d), len(n) {}
  static const char *copy(const char *s, size_t n) {
    char *p = new char[n + 1];
    std::memcpy(p, s, n);
    p[n] = 0;
    return p;
  }

  const char *data;
  int len;
};

// The text of a value as Java's String.valueOf gives it.
inline std::string textOf(const String &s) { return s.isNull() ? std::string("null") : s.str(); }
inline std::string textOf(const char *s) { return s; }
inline std::string textOf(const std::string &s) { return s; }
inline std::string textOf(char c) { return std::string(1, c); }
inline std::string textOf(jchar c) { return std::string(1, static_cast<char>(c)); }
inline std::string textOf(bool b) { return b ? "true" : "false"; }
inline std::string textOf(int v) { return std::to_string(v); }
inline std::string textOf(long v) { return std::to_string(v); }
inline std::string textOf(long long v) { return std::to_string(v); }
inline std::string textOf(unsigned long long v) { return std::to_string(v); }

// Concatenation, as + on strings in Java.
template <typename T>
inline String operator+(const String &a, const T &b) { return String(textOf(a) + textOf(b)); }
inline String operator+(const char *a, const String &b) { return String(textOf(a) + textOf(b)); }
inline String operator+(jchar a, const String &b) { return String(textOf(a) + textOf(b)); }
inline String operator+(char a, const String &b) { return String(textOf(a) + textOf(b)); }

struct StringHash {
  size_t operator()(const String &s) const {
    return std::hash<std::string_view>()(std::string_view(s.bytes() == nullptr ? "" : s.bytes(), s.length()));
  }
};
struct StringEq {
  bool operator()(const String &a, const String &b) const {
    return a.isNull() ? b.isNull() : a.equals(b);
  }
};

// A text under construction, as Java's StringBuilder.
class StringBuilder {
 public:
  StringBuilder() = default;
  explicit StringBuilder(int) {}
  explicit StringBuilder(const String &s) : text(s.str()) {}
  template <typename T>
  StringBuilder &append(const T &v) {
    text += textOf(v);
    return *this;
  }
  int length() const { return static_cast<int>(text.size()); }
  bool isEmpty() const { return text.empty(); }
  jchar charAt(int i) const { return static_cast<jchar>(text[i]); }
  void setLength(int n) { text.resize(n); }
  void setCharAt(int i, jchar c) { text[i] = static_cast<char>(c); }
  StringBuilder &insert(int at, const String &s) {
    text.insert(at, s.str());
    return *this;
  }
  StringBuilder &deleteCharAt(int i) {
    text.erase(i, 1);
    return *this;
  }
  String toString() const { return String(text); }
  std::string &str() { return text; }

 private:
  std::string text;
};
inline std::string textOf(const StringBuilder &b) { return b.toString().str(); }

// A list, with the methods of Java's List.
template <typename T>
struct List : std::vector<T> {
  using std::vector<T>::vector;
  void add(const T &x) { this->push_back(x); }
  void add(int at, const T &x) { this->insert(this->begin() + at, x); }
  void addAll(const List<T> &o) { this->insert(this->end(), o.begin(), o.end()); }
  T &get(int i) { return this->at(i); }
  const T &get(int i) const { return this->at(i); }
  void set(int i, const T &x) { this->at(i) = x; }
  int size() const { return static_cast<int>(std::vector<T>::size()); }
  bool isEmpty() const { return this->empty(); }
  T removeAt(int i) {
    T x = this->at(i);
    this->erase(this->begin() + i);
    return x;
  }
  T &getLast() { return this->back(); }
  T removeLast() {
    T x = this->back();
    this->pop_back();
    return x;
  }
  int indexOf(const T &x) const {
    for (int i = 0; i < size(); i++) {
      if (same(this->at(i), x)) {
        return i;
      }
    }
    return -1;
  }
  bool contains(const T &x) const { return indexOf(x) >= 0; }

 private:
  static bool same(const String &a, const String &b) { return StringEq()(a, b); }
  template <typename U>
  static bool same(const U &a, const U &b) { return a == b; }
};

namespace detail {
template <typename K>
struct KeyHash {
  size_t operator()(const K &k) const { return std::hash<K>()(k); }
};
template <>
struct KeyHash<String> : StringHash {};
template <typename K>
struct KeyEq {
  bool operator()(const K &a, const K &b) const { return a == b; }
};
template <>
struct KeyEq<String> : StringEq {};
}  // namespace detail

// A map that is iterated in the order of insertion, with the methods of
// Java's Map.  Keys that are pointers are compared by identity, strings by
// their text.  A key that is absent has the value V().
template <typename K, typename V>
class Map {
 public:
  bool containsKey(const K &k) const { return index.find(k) != index.end(); }
  V get(const K &k) const {
    auto it = index.find(k);
    return it == index.end() ? V() : items[it->second].second;
  }
  V getOrDefault(const K &k, const V &d) const {
    auto it = index.find(k);
    return it == index.end() ? d : items[it->second].second;
  }
  // The place of the value of K, which is made if absent.
  V &at(const K &k) {
    auto it = index.find(k);
    if (it != index.end()) {
      return items[it->second].second;
    }
    index.emplace(k, items.size());
    items.emplace_back(k, V());
    return items.back().second;
  }
  void put(const K &k, const V &v) { at(k) = v; }
  bool putIfAbsent(const K &k, const V &v) {
    if (containsKey(k)) {
      return false;
    }
    put(k, v);
    return true;
  }
  void remove(const K &k) {
    auto it = index.find(k);
    if (it == index.end()) {
      return;
    }
    size_t at = it->second;
    items.erase(items.begin() + at);
    index.erase(it);
    for (auto &e : index) {
      if (e.second > at) {
        e.second--;
      }
    }
  }
  int size() const { return static_cast<int>(items.size()); }
  bool isEmpty() const { return items.empty(); }
  void clear() {
    items.clear();
    index.clear();
  }
  // The entries, in the order of insertion.
  const std::vector<std::pair<K, V>> &entries() const { return items; }
  List<K> keys() const {
    List<K> r;
    for (auto &e : items) {
      r.add(e.first);
    }
    return r;
  }
  List<V> values() const {
    List<V> r;
    for (auto &e : items) {
      r.add(e.second);
    }
    return r;
  }

 private:
  std::vector<std::pair<K, V>> items;
  std::unordered_map<K, size_t, detail::KeyHash<K>, detail::KeyEq<K>> index;
};

// A set that is iterated in the order of insertion, with the methods of
// Java's Set.
template <typename K>
class Set {
 public:
  bool contains(const K &k) const { return map.containsKey(k); }
  bool add(const K &k) { return map.putIfAbsent(k, true); }
  void remove(const K &k) { map.remove(k); }
  int size() const { return map.size(); }
  bool isEmpty() const { return map.isEmpty(); }
  void clear() { map.clear(); }
  List<K> items() const { return map.keys(); }

 private:
  Map<K, bool> map;
};

// Locale-independent ASCII character classes, exactly as GCC's safe-ctype
// (ISUPPER, ISLOWER, ...).  Characters outside 0..127 belong to no class,
// which matters because the scanner sees the source file byte by byte.
//
// Also contains small helpers that reproduce C string functions on
// NUL-terminated character arrays, so that the scanner's buffer arithmetic
// can be ported literally.
namespace CType {

inline bool isUpper(jchar c) { return c >= 'A' && c <= 'Z'; }
inline bool isLower(jchar c) { return c >= 'a' && c <= 'z'; }
inline bool isAlpha(jchar c) { return isUpper(c) || isLower(c); }
inline bool isDigit(jchar c) { return c >= '0' && c <= '9'; }
inline bool isSpace(jchar c) {
  return c == ' ' || c == '\t' || c == '\n' || c == 0x0b || c == '\f' || c == '\r';
}
inline bool isPrint(jchar c) { return c >= 0x20 && c <= 0x7e; }
inline bool isCntrl(jchar c) { return c < 0x20 || c == 0x7f; }
inline jchar toLower(jchar c) { return isUpper(c) ? static_cast<jchar>(c + ('a' - 'A')) : c; }
inline jchar toUpper(jchar c) { return isLower(c) ? static_cast<jchar>(c - ('a' - 'A')) : c; }

// strchr (set, c) != NULL.  Note that, as in C, searching for the NUL
// character always succeeds (it matches the terminator).
inline bool strchr(const String &set, jchar c) {
  return c == 0 || set.indexOf(c) >= 0;
}

// strcmp on strings holding byte values (unsigned comparison).
inline int strcmp(const String &a, const String &b) {
  return a.compareTo(b);
}

// strcasecmp (ASCII case folding).
inline int strcasecmp(const String &a, const String &b) {
  int n = std::min(a.length(), b.length());
  for (int i = 0; i < n; i++) {
    int d = toLower(a.charAt(i)) - toLower(b.charAt(i));
    if (d != 0) {
      return d;
    }
  }
  return a.length() - b.length();
}

// strlen of the NUL-terminated string starting at buf[from].
inline int strlen(const std::vector<jchar> &buf, int from) {
  int i = from;
  while (i < static_cast<int>(buf.size()) && buf[i] != 0) {
    i++;
  }
  return i - from;
}

// The NUL-terminated string starting at buf[from].
inline String cString(const std::vector<jchar> &buf, int from) {
  return String(reinterpret_cast<const char *>(buf.data()) + from, strlen(buf, from));
}

}  // namespace CType

}  // namespace a68c
