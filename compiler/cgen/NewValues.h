// a68c C backend: units that yield a new value.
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

// Finds the units whose value nothing else holds, so that it can be taken
// over instead of copied: besides displays and denotations
// (Facts::isFresh) these are
//
// - the results of the standard operators that make a string or a complex
//     number, and the strings of standard procedures;
// - the row of a direct row variable (Facts::isDirectRow) that a
//     clause or a routine yields, if the variable is declared in it: its
//     name is never a value, so the row has no other holder afterwards;
// - likewise the structure of a variable of OwnStructs;
// - clauses all of whose parts yield such values;
// - calls of routines that are known and yield such values.
//
class NewValues {
 public:
  CGen *g = nullptr;
  Map<Node *, bool> routines;
  Set<Node *> active;
  NewValues(CGen *g);
  // Whether the value of the unit P is new.
  bool isNew(Node *p);
  // Whether P, whose value is that of the clause or routine text WHOLE, yields a new value.
  bool isNew(Node *p, Node *whole);
  // Whether the serial clause P yields a new value.
  bool serial(Node *p, Node *whole);
  // The IF_PART or ELIF part IFPART with the parts after it.
  bool conditional(Node *ifPart, Node *whole);
  // The CASE_PART PART with the parts after it.
  bool choice(Node *part, Node *whole);
  // What follows a THEN or IN part: nothing, which means SKIP, an ELSE or OUT part, or another choice.
  bool rest(Node *p, Node *whole, bool condition);
  // Whether the variable T is declared in P.
  static bool declares(Node *p, Tag *t);
  // Whether the routine that ID denotes is known and yields a new value.
  bool call(Node *id);
};

}  // namespace a68c
