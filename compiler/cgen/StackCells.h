// a68c C backend: variables whose locations are on the C stack.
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

// Locations on the C stack: no object in the heap may refer to the stack,
// so the location of a variable can be there only if its name is never
// stored. That holds for a variable that no inner routine uses, if every
// applied occurrence of it is
//
// - dereferenced;
// - the destination of a voided assignation;
// - the left operand of a standard assigning operator that is voided or
//     dereferenced;
// - an argument or operand, without a coercion, of a procedure or operator
//     that cannot change (Facts::staticProc), if the same holds for
//     the parameter.
//
// Only variables for values of primitive modes, names and procedures are
// considered. Those that are never arguments need no location at all
// (Facts::isDirect).
class StackCells {
 public:
  CGen *g = nullptr;
  Set<Tag *> variables;
  Set<Tag *> parameters;
  // The variables and parameters whose names may be stored.
  Set<Tag *> held;
  // For a parameter: the variables and parameters that are arguments for it.
  Map<Tag *, List<Tag *>> arguments;
  StackCells(CGen *g);
  // Whether the location of the variable T can be on the stack.
  bool contains(Tag *t);
  // Whether T is a parameter that may be the name of a location on the stack.
  bool isPlace(Tag *t);
  // Analyse the program or module TOP.
  void analyse(Node *top);
  void walk(Node *p);
  void visit(Node *p);
  bool isAssigning(Node *p);
  // The ASSIGNATION or assigning FORMULA P, whose value is not used as a name.
  void place(Node *p);
  // Visit the ARGS for the procedure or operator T, if its parameters are known.
  bool passed(Tag *t, const List<Node *> &args);
  // Whether M is REF to a primitive mode, a name or a procedure.
  bool isSimpleName(Moid *m);
};

}  // namespace a68c
