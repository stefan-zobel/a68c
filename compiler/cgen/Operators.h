// a68c C backend: operators and standard procedures.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"
#include "mid/Facts.h"
#include "cgen/Forward.h"

namespace a68c {

// The operators, procedures and constants of the standard environment.
class Operators {
 public:
  CGen *g = nullptr;
  Operators(CGen *g);
  static bool initialize1();
  // I, RE and IM of the complex mode M with parts in the member PART, made of the modes INTEGER and REAL.
  static void complex(String m, String part, String integer, String real);
  // Whether the standard dyadic operator OP makes a new string or complex number.
  bool makesValue(Node *op);
  String fill(String template_, String a, String b, Node *at);
  String standard(String method, String a, String b, Moid *result, Node *at);
  String monadic(Node *op, Node *arg, Node *p);
  // LEVEL, UP or DOWN of the semaphore S.
  String semaphore(String operator_, String s, Node *p);
  // The value of the operand ARG of mode M; for ROWS the row that is united.
  String operand(Node *arg, Moid *m);
  String dyadic(Node *op, Node *lhs, Node *rhs, Node *p);
  // x op:= y for the direct variable X.
  void assignDirect(Node *formula, Tag *x);
  // a[i] op:= y for an element of a primitive mode, without making the name
  // of the element; the new value.
  String assignElement(Node *formula);
  // Whether P is x OF p op:= y for a field of a primitive mode or a row
  // and a standard assigning operator.
  bool isFieldAssigning(Node *p);
  // x OF p op:= y without making the name of the field; the new value.
  String assignField(Node *formula);
  String apply(String n, String a, Moid *am, String b, Moid *bm, Moid *result, Node *at);
  // The operator N on two operands of the primitive mode M, or null.
  String common(String n, JType t, Moid *m);
  static void checkPosix(String name, Node *at);
  // A constant. The runtime of the JVM back end has their values.
  String identifier(Node *p);
  String call(Node *id, const List<Node *> &args, Node *p);
  // A call of the standard procedure NAME, which yields a real of type T, or null.
  static String function(String name, JType t, String x);
  // The standard procedure T as a value: a function that calls it.
  String procedure(Tag *t, String name, Node *at);
  String value(Node *id, const List<Node *> &args, int i);
  // puts of a string denotation, or of a character.
  void puts(Node *arg);
};

}  // namespace a68c
