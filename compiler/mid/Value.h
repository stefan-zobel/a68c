// The value of a denotation in the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "support/String.h"

namespace a68c {

// The value of a denotation in the representation of its mode: a number of
// 32 bits (INT, CHAR, BITS and the shorter modes), a number of 64 bits, a
// single or double real, a truth value, a text (STRING or [] CHAR, as its
// characters), or nothing (EMPTY).
struct Value {
  enum Kind { NONE, BOOL, INT, LONG, FLOAT, DOUBLE, TEXT };

  Kind kind = NONE;
  bool b = false;
  int i = 0;
  long long l = 0;
  float f = 0;
  double d = 0;
  List<int> text;

  bool isNull() const { return kind == NONE; }

  static Value ofBool(bool v) {
    Value r;
    r.kind = BOOL;
    r.b = v;
    return r;
  }
  static Value ofInt(int v) {
    Value r;
    r.kind = INT;
    r.i = v;
    return r;
  }
  static Value ofLong(long long v) {
    Value r;
    r.kind = LONG;
    r.l = v;
    return r;
  }
  static Value ofFloat(float v) {
    Value r;
    r.kind = FLOAT;
    r.f = v;
    return r;
  }
  static Value ofDouble(double v) {
    Value r;
    r.kind = DOUBLE;
    r.d = v;
    return r;
  }
  static Value ofText(const List<int> &v) {
    Value r;
    r.kind = TEXT;
    r.text = v;
    return r;
  }
};

}  // namespace a68c
