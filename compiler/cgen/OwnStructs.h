// a68c C backend: structure variables whose names are never values.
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

// Finds the structure variables to which nothing but their identifier
// refers, so that a clause or a routine that declares one and yields its
// value can yield the structure itself (NewValues). These are
// variables that no inner routine uses and of which every applied
// occurrence is a place: the variable, a field of a place, or an element of
// a place that is a row, where the place is
//
// - dereferenced, which yields a value that is copied where it is kept;
// - the destination of a voided assignation;
// - the left operand of a standard assigning operator that is voided or
//     dereferenced.
//
// Any other use may make a name of the structure or of a part of it.
class OwnStructs {
 public:
  CGen *g = nullptr;
  Set<Tag *> variables;
  Set<Tag *> held;
  OwnStructs(CGen *g);
  bool contains(Tag *t);
  // Find the variables, and the uses that can make a name, in P and the nodes after it.
  void analyse(Node *p);
  void visit(Node *p);
  // P is used as a place only.
  void place(Node *p);
};

}  // namespace a68c
