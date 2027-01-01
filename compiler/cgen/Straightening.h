// a68c C backend: structures and rows of rows as items of the transput.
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

// With -fformats a structure or a row of rows can be an item of print and
// printf, and the name of one an item of read and readf. Its parts, the
// fields and the elements in the order of their subscripts, become items of
// their own, as in the JVM back end (GenCoercions#uniting).
//
// For each mode there is a C function that stores the parts, united, in a
// row of items, and yields their number. It is called twice: first without a
// row, to count them. The parts are taken when the item is evaluated, before
// the items that follow it.
class Straightening {
 public:
  CGen *g = nullptr;
  // The functions by the union of the items and the mode of the item.
  Map<Moid *, Map<Moid *, String>> functions;
  Set<Node *> expected;
  int count = 0;
  Straightening(CGen *g);
  // Whether the item U can be one whose parts are items. It may be a clause,
  // as in print ((b | point | 0)); then the program finds out when it
  // runs.
  bool expect(Node *u);
  // The item V, for which expect holds, for a new row of items.
  String own(String v);
  // The row, of mode M, of the ITEMS and the parts of those that are straightened.
  String join(const List<String> &items, Moid *m, Node *at);
  // The parts of the item P, a UNITING for which Facts::isSpread holds.
  String item(Node *p);
  // Add the parts of the value V of mode M.
  void value(StringBuilder &b, String v, Moid *m, Moid *union_, Node *at, String in);
  // Add the names of the parts of what the name V refers to, a value of mode M.
  void name(StringBuilder &b, String v, Moid *m, Moid *union_, Node *at, String in);
  // Begin a loop over the elements of the row V; yields the index of the element.
  String loop(StringBuilder &b, String v, String in);
  // Add the item V of mode M, a member of the union; it is only evaluated when there is a row of items.
  void leaf(StringBuilder &b, Moid *m, String v, Node *at, String in);
};

}  // namespace a68c
