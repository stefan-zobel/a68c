// The strings and collections of the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <functional>
#include <ios>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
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
  // The byte at index I as a signed number, for strings that hold data.
  signed char operator[](long long i) const { return static_cast<signed char>(data[i]); }
  const char *bytes() const { return data; }
  std::string str() const { return data == nullptr ? std::string() : std::string(data, len); }

  bool equals(const String &o) const {
    return data != nullptr && o.data != nullptr && len == o.len && std::memcmp(data, o.data, len) == 0;
  }
  // Whether this is the same string object as O, as == does in Java.
  bool same(const String &o) const { return data == o.data && len == o.len; }
  bool differs(const String &o) const { return !same(o); }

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

  // The text with its ASCII letters in lower or upper case.
  String toLowerCase() const {
    std::string r(data, len);
    for (char &c : r) {
      c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
    }
    return String(r);
  }
  String toUpperCase() const {
    std::string r(data, len);
    for (char &c : r) {
      c = c >= 'a' && c <= 'z' ? static_cast<char>(c - ('a' - 'A')) : c;
    }
    return String(r);
  }
  // The text N times.
  String repeat(int n) const {
    std::string r;
    for (int i = 0; i < n; i++) {
      r.append(data, len);
    }
    return String(r);
  }
  // The text without white space at its ends.
  String trim() const {
    int b = 0, e = len;
    while (b < e && static_cast<jchar>(data[b]) <= ' ') {
      b++;
    }
    while (e > b && static_cast<jchar>(data[e - 1]) <= ' ') {
      e--;
    }
    return substring(b, e);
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
inline std::string textOf(const String &s) {
  return s.isNull() ? std::string("null") : s.str();
}
inline std::string textOf(const char *s) {
  return s;
}
inline std::string textOf(const std::string &s) {
  return s;
}
inline std::string textOf(char c) {
  return std::string(1, c);
}
inline std::string textOf(jchar c) {
  return std::string(1, static_cast<char>(c));
}
inline std::string textOf(bool b) {
  return b ? "true" : "false";
}
inline std::string textOf(int v) {
  return std::to_string(v);
}
inline std::string textOf(long v) {
  return std::to_string(v);
}
inline std::string textOf(long long v) {
  return std::to_string(v);
}
inline std::string textOf(unsigned long long v) {
  return std::to_string(v);
}

// The texts of numbers, as the class Integer of Java gives them.
namespace Integer {
inline String toString(int v);
inline String toHexString(int v);
// The decimal number S; OK is false if it is none or does not fit.
inline int parseInt(const String &s, bool &ok);
}  // namespace Integer

namespace Long {
// The decimal number S; OK is false if it is none or does not fit.
inline long long parseLong(const String &s, bool &ok) {
  unsigned long long v = 0;
  int i = 0;
  bool negative = false;
  ok = false;
  if (s.length() > 0 && (s.charAt(0) == '-' || s.charAt(0) == '+')) {
    negative = s.charAt(0) == '-';
    i = 1;
  }
  if (i >= s.length()) {
    return 0;
  }
  const unsigned long long limit = 1ULL << 63;
  for (; i < s.length(); i++) {
    jchar c = s.charAt(i);
    if (c < '0' || c > '9' || v > (limit - (c - '0')) / 10) {
      return 0;
    }
    v = v * 10 + (c - '0');
  }
  if (v == limit && !negative) {
    return 0;
  }
  ok = true;
  return static_cast<long long>(negative ? 0ULL - v : v);
}

// The decimal number S, which is one that fits.
inline long long parseLong(const String &s) {
  bool ok;
  return parseLong(s, ok);
}
// The decimal text of V as an unsigned number.
inline std::string toUnsignedString(long long v) {
  return std::to_string(static_cast<unsigned long long>(v));
}
// The comparison of A and B as unsigned numbers.
inline int compareUnsigned(long long a, long long b) {
  unsigned long long x = static_cast<unsigned long long>(a), y = static_cast<unsigned long long>(b);
  return x < y ? -1 : x > y ? 1 : 0;
}
}  // namespace Long

// The text of a value, as String.valueOf of Java.
template <typename T>
inline String valueOf(const T &v) {
  return String(textOf(v));
}

// Concatenation, as + on strings in Java.  The operator is <<, because its
// operands are evaluated from left to right, as those of + in Java; the
// order of the operands of + is not specified in C++.  The generated code
// depends on that order where the operands make variables or write lines.
template <typename T>
inline String operator<<(const String &a, const T &b) {
  return String(textOf(a) + textOf(b));
}
class StringBuilder;
template <typename T>
  requires(!std::is_same_v<T, String> && !std::is_same_v<T, StringBuilder> &&
           !std::is_base_of_v<std::ios_base, T> &&
           std::is_convertible_v<decltype(textOf(std::declval<const T &>())), std::string>)
inline String operator<<(const T &a, const String &b) {
  return String(textOf(a) + textOf(b));
}

inline String Integer::toString(int v) {
  return String(std::to_string(v));
}

inline String Integer::toHexString(int v) {
  static const char digits[] = "0123456789abcdef";
  unsigned u = static_cast<unsigned>(v);
  std::string r;
  do {
    r.insert(r.begin(), digits[u & 15]);
    u >>= 4;
  } while (u != 0);
  return String(r);
}

inline int Integer::parseInt(const String &s, bool &ok) {
  long long v = 0;
  int i = 0;
  bool negative = false;
  ok = false;
  if (s.length() > 0 && (s.charAt(0) == '-' || s.charAt(0) == '+')) {
    negative = s.charAt(0) == '-';
    i = 1;
  }
  if (i >= s.length()) {
    return 0;
  }
  for (; i < s.length(); i++) {
    jchar c = s.charAt(i);
    if (c < '0' || c > '9') {
      return 0;
    }
    v = v * 10 + (c - '0');
    if (v > 2147483648LL) {
      return 0;
    }
  }
  v = negative ? -v : v;
  if (v > 2147483647LL) {
    return 0;
  }
  ok = true;
  return static_cast<int>(v);
}

template <typename T>
inline String &operator+=(String &a, const T &b) {
  a = a << b;
  return a;
}

struct StringHash {
  size_t operator()(const String &s) const {
    return std::hash<std::string_view>()(std::string_view(s.bytes() == nullptr ? "" : s.bytes(), s.length()));
  }
};
struct StringEq {
  bool operator()(const String &a, const String &b) const { return a.isNull() ? b.isNull() : a.equals(b); }
};

// The collections below are handles, as the objects of Java are: a copy of
// a list, map, set or string builder is the same object, and copy() makes a
// new one with the same content.  A function can therefore change a
// collection that it got as an argument, and a member that is assigned
// another collection keeps the old one alive for those that still use it.
// The collections live as long as the compiler.

// A text under construction, as Java's StringBuilder.
class StringBuilder {
 public:
  StringBuilder() : text(std::make_shared<std::string>()) {}
  explicit StringBuilder(int) : StringBuilder() {}
  explicit StringBuilder(const String &s) : text(std::make_shared<std::string>(s.str())) {}
  template <typename T>
  const StringBuilder &append(const T &v) const {
    *text += textOf(v);
    return *this;
  }
  int length() const { return static_cast<int>(text->size()); }
  bool isEmpty() const { return text->empty(); }
  jchar charAt(int i) const { return static_cast<jchar>((*text)[i]); }
  void setLength(int n) const { text->resize(n); }
  void setCharAt(int i, jchar c) const { (*text)[i] = static_cast<char>(c); }
  const StringBuilder &insert(int at, const String &s) const {
    text->insert(at, s.str());
    return *this;
  }
  const StringBuilder &deleteCharAt(int i) const {
    text->erase(i, 1);
    return *this;
  }
  int indexOf(const String &s) const {
    size_t at = text->find(s.str());
    return at == std::string::npos ? -1 : static_cast<int>(at);
  }
  String toString() const { return String(*text); }
  std::string &str() const { return *text; }
  operator String() const { return String(*text); }

 private:
  std::shared_ptr<std::string> text;
};
inline std::string textOf(const StringBuilder &b) {
  return b.str();
}
template <typename T>
inline String operator<<(const StringBuilder &a, const T &b) {
  return String(textOf(a) + textOf(b));
}

namespace detail {
// The value that stands for "no value": null where the type has one.
template <typename V>
inline V absent() {
  if constexpr (std::is_constructible_v<V, std::nullptr_t>) {
    return V(nullptr);
  } else {
    return V();
  }
}
inline bool sameItem(const String &a, const String &b) {
  return StringEq()(a, b);
}
template <typename U>
inline bool sameItem(const U &a, const U &b) {
  return a == b;
}
}  // namespace detail

template <typename T>
class Iterator;

// A list, with the methods of Java's List.
template <typename T>
class List {
 public:
  using iter = typename std::vector<T>::iterator;

  List() : v(std::make_shared<std::vector<T>>()) {}
  // No list (null).
  List(std::nullptr_t) {}
  List(std::initializer_list<T> init) : v(std::make_shared<std::vector<T>>(init)) {}
  // A list of N elements T().
  explicit List(int n) : v(std::make_shared<std::vector<T>>(n)) {}

  // A new list with the same elements.
  List<T> copy() const {
    List<T> r;
    *r.v = *v;
    return r;
  }

  void add(const T &x) const { v->push_back(x); }
  void add(int at, const T &x) const { v->insert(v->begin() + at, x); }
  void addAll(const List<T> &o) const {
    std::vector<T> items = *o.v;
    v->insert(v->end(), items.begin(), items.end());
  }
  void addFirst(const T &x) const { v->insert(v->begin(), x); }
  T &get(int i) const { return v->at(i); }
  void set(int i, const T &x) const { v->at(i) = x; }
  int size() const { return static_cast<int>(v->size()); }
  // The number of elements, for a list that stands for an array.
  int length() const { return static_cast<int>(v->size()); }
  bool isEmpty() const { return v->empty(); }
  void clear() const { v->clear(); }
  T removeAt(int i) const {
    T x = v->at(i);
    v->erase(v->begin() + i);
    return x;
  }
  bool removeItem(const T &x) const {
    int i = indexOf(x);
    if (i >= 0) {
      v->erase(v->begin() + i);
    }
    return i >= 0;
  }
  T &getFirst() const { return v->front(); }
  T &getLast() const { return v->back(); }
  T removeFirst() const { return removeAt(0); }
  T removeLast() const {
    T x = v->back();
    v->pop_back();
    return x;
  }
  int indexOf(const T &x) const {
    for (int i = 0; i < size(); i++) {
      if (detail::sameItem(v->at(i), x)) {
        return i;
      }
    }
    return -1;
  }
  bool contains(const T &x) const { return indexOf(x) >= 0; }
  // The part from BEGIN up to END, as a new list.
  List<T> subList(int begin, int end) const {
    List<T> r;
    r.v->assign(v->begin() + begin, v->begin() + end);
    return r;
  }

  iter begin() const { return v->begin(); }
  iter end() const { return v->end(); }
  // The elements one after the other, as Java's Iterator.
  Iterator<T> iterator() const;
  T &operator[](int i) const { return v->at(i); }
  // Whether O is the same list object.
  bool same(const List<T> &o) const { return v == o.v; }
  bool operator==(std::nullptr_t) const { return v == nullptr; }
  bool operator!=(std::nullptr_t) const { return v != nullptr; }
  // F for every element.
  template <typename F>
  void forEach(F f) const {
    for (const T &x : copy()) {
      f(x);
    }
  }

 private:
  std::shared_ptr<std::vector<T>> v;
};

// The texts L with SEP between them.
inline String join(const String &sep, const List<String> &l) {
  std::string r;
  for (int i = 0; i < l.size(); i++) {
    if (i > 0) {
      r += sep.str();
    }
    r += textOf(l.get(i));
  }
  return String(r);
}

// The elements of a list one after the other.  A copy continues where the
// original is.
template <typename T>
class Iterator {
 public:
  explicit Iterator(const List<T> &list) : list(list), at(std::make_shared<int>(0)) {}
  bool hasNext() const { return *at < list.size(); }
  T next() const { return list.get((*at)++); }

 private:
  List<T> list;
  std::shared_ptr<int> at;
};

template <typename T>
inline Iterator<T> List<T>::iterator() const {
  return Iterator<T>(*this);
}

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
// their text.  A key that is absent has the value null, or V() for a type
// without null.
template <typename K, typename V>
class Map {
 public:
  Map() : m(std::make_shared<Impl>()) {}
  // No map (null).
  Map(std::nullptr_t) {}
  bool operator==(std::nullptr_t) const { return m == nullptr; }
  bool operator!=(std::nullptr_t) const { return m != nullptr; }

  // A new map with the same entries.
  Map<K, V> copy() const {
    Map<K, V> r;
    *r.m = *m;
    return r;
  }

  bool containsKey(const K &k) const { return m->index.find(k) != m->index.end(); }
  V get(const K &k) const {
    auto it = m->index.find(k);
    return it == m->index.end() ? detail::absent<V>() : m->items[it->second].second;
  }
  V getOrDefault(const K &k, const V &d) const {
    auto it = m->index.find(k);
    return it == m->index.end() ? d : m->items[it->second].second;
  }
  // The place of the value of K, which is made if absent.
  V &at(const K &k) const {
    auto it = m->index.find(k);
    if (it != m->index.end()) {
      return m->items[it->second].second;
    }
    m->index.emplace(k, m->items.size());
    m->items.emplace_back(k, V());
    return m->items.back().second;
  }
  void put(const K &k, const V &v) const { at(k) = v; }
  void putAll(const Map<K, V> &o) const {
    std::vector<std::pair<K, V>> items = o.m->items;
    for (const auto &e : items) {
      put(e.first, e.second);
    }
  }
  bool putIfAbsent(const K &k, const V &v) const {
    if (containsKey(k)) {
      return false;
    }
    put(k, v);
    return true;
  }
  // The value of K, which is made by MAKE if absent.
  template <typename F>
  V computeIfAbsent(const K &k, F make) const {
    if (!containsKey(k)) {
      V v = make(k);
      put(k, v);
    }
    return get(k);
  }
  void remove(const K &k) const {
    auto it = m->index.find(k);
    if (it == m->index.end()) {
      return;
    }
    size_t at = it->second;
    m->items.erase(m->items.begin() + at);
    m->index.erase(it);
    for (auto &e : m->index) {
      if (e.second > at) {
        e.second--;
      }
    }
  }
  int size() const { return static_cast<int>(m->items.size()); }
  bool isEmpty() const { return m->items.empty(); }
  void clear() const {
    m->items.clear();
    m->index.clear();
  }
  // The entries at this moment, in the order of insertion.
  std::vector<std::pair<K, V>> entries() const { return m->items; }
  List<K> keys() const {
    List<K> r;
    for (auto &e : m->items) {
      r.add(e.first);
    }
    return r;
  }
  List<V> values() const {
    List<V> r;
    for (auto &e : m->items) {
      r.add(e.second);
    }
    return r;
  }
  // Whether O is the same map object.
  bool same(const Map<K, V> &o) const { return m == o.m; }
  // F for every key and its value.
  template <typename F>
  void forEach(F f) const {
    for (const auto &e : entries()) {
      f(e.first, e.second);
    }
  }

 private:
  struct Impl {
    std::vector<std::pair<K, V>> items;
    std::unordered_map<K, size_t, detail::KeyHash<K>, detail::KeyEq<K>> index;
  };
  std::shared_ptr<Impl> m;
};

// A set that is iterated in the order of insertion, with the methods of
// Java's Set.
template <typename K>
class Set {
 public:
  Set() = default;
  // No set (null).
  Set(std::nullptr_t) : map(nullptr) {}
  bool operator==(std::nullptr_t) const { return map == nullptr; }
  bool operator!=(std::nullptr_t) const { return map != nullptr; }
  Set(std::initializer_list<K> init) {
    for (const K &k : init) {
      add(k);
    }
  }
  // A new set with the same elements.
  Set<K> copy() const {
    Set<K> r;
    r.map = map.copy();
    return r;
  }
  bool contains(const K &k) const { return map.containsKey(k); }
  bool add(const K &k) const { return map.putIfAbsent(k, true); }
  void addAll(const Set<K> &o) const {
    for (const K &k : o.items()) {
      add(k);
    }
  }
  void addAll(const List<K> &o) const {
    for (const K &k : o.copy()) {
      add(k);
    }
  }
  void remove(const K &k) const { map.remove(k); }
  void removeAll(const Set<K> &o) const {
    for (const K &k : o.items()) {
      remove(k);
    }
  }
  template <typename P>
  void removeIf(P pred) const {
    for (const K &k : items()) {
      if (pred(k)) {
        remove(k);
      }
    }
  }
  int size() const { return map.size(); }
  bool isEmpty() const { return map.isEmpty(); }
  void clear() const { map.clear(); }
  // The elements at this moment, in the order of insertion.
  List<K> items() const { return map.keys(); }
  // F for every element.
  template <typename F>
  void forEach(F f) const {
    for (const K &k : items()) {
      f(k);
    }
  }

 private:
  Map<K, bool> map;
};

// A place that holds a value: the T * of the C sources (for example a
// NODE_T **), so that a function can change a variable of its caller.  It
// is passed by reference.
template <typename T>
struct Ref {
  // No place.
  Ref() : p(nullptr) {}
  Ref(std::nullptr_t) : p(nullptr) {}
  // The place of a variable or of a member.
  explicit Ref(T *place) : p(place) {}

  T get() const { return *p; }
  void set(const T &value) const { *p = value; }
  // The value in the place.
  T &val() const { return *p; }
  bool operator==(std::nullptr_t) const { return p == nullptr; }
  bool operator!=(std::nullptr_t) const { return p != nullptr; }

 private:
  T *p;
};

// A new place with the value INITIAL, which lives as long as the compiler.
template <typename T>
inline Ref<T> box(const T &initial) {
  return Ref<T>(new T(initial));
}

// The place PLACE.
template <typename T>
inline Ref<T> ref(T *place) {
  return Ref<T>(place);
}

// An operation that the compiler does not support.
struct UnsupportedOperation : std::runtime_error {
  explicit UnsupportedOperation(const String &what) : std::runtime_error(what.str()) {}
};

// A defect of the compiler: a state that cannot occur.
struct InternalError : std::logic_error {
  explicit InternalError(const String &what) : std::logic_error(what.str()) {}
};

// Locale-independent ASCII character classes, exactly as GCC's safe-ctype
// (ISUPPER, ISLOWER, ...).  Characters outside 0..127 belong to no class,
// which matters because the scanner sees the source file byte by byte.
//
// Also contains small helpers that reproduce C string functions on
// NUL-terminated character arrays, so that the scanner's buffer arithmetic
// can be ported literally.
namespace CType {

inline bool isUpper(jchar c) {
  return c >= 'A' && c <= 'Z';
}
inline bool isLower(jchar c) {
  return c >= 'a' && c <= 'z';
}
inline bool isAlpha(jchar c) {
  return isUpper(c) || isLower(c);
}
inline bool isDigit(jchar c) {
  return c >= '0' && c <= '9';
}
inline bool isSpace(jchar c) {
  return c == ' ' || c == '\t' || c == '\n' || c == 0x0b || c == '\f' || c == '\r';
}
inline bool isPrint(jchar c) {
  return c >= 0x20 && c <= 0x7e;
}
inline bool isCntrl(jchar c) {
  return c < 0x20 || c == 0x7f;
}
inline jchar toLower(jchar c) {
  return isUpper(c) ? static_cast<jchar>(c + ('a' - 'A')) : c;
}
inline jchar toUpper(jchar c) {
  return isLower(c) ? static_cast<jchar>(c - ('a' - 'A')) : c;
}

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
