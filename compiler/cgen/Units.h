// a68c C backend: units and coercions.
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

// Units and coercions.
class Units {
 public:
  // What the C value of a unit that yields a name is.
  enum class Holder {
    // Any name, which must be checked.
    NAME,
    // The location of a variable, which needs no checks.
    LOCATION,
    // The same on the stack, which needs no write barrier either.
    CELL,
    // A parameter, which must be checked and may be the name of a location on the stack.
    PLACE,
    // The row itself, in the C variable of a row variable without a location; 0 before its declaration.
    ROW
  };

  CGen *g = nullptr;
  Units(CGen *g);
  String denotation(Node *p);
  String identifier(Node *p);
  String formula(Node *p);
  String monadicFormula(Node *p);
  String call(Node *p);
  // The call without arguments of the procedure that the coerced unit yields.
  String deproceduring(Node *p);
  String callUnit(Node *primary, const List<Node *> &args, Node *at);
  // Call the procedure or operator that ID denotes: directly, if it is one with a routine text.
  String callTag(Node *id, const List<Node *> &args, Node *at);
  String callValue(String proc, Moid *mode, const List<Node *> &args, Node *at);
  // Call the procedure or operator ID of a module.
  String callModule(Node *id, const List<Node *> &args, Node *at);
  // The values of ARGS, each after a comma.
  String arguments(const List<Node *> &args, Moid *proc);
  String invoke(String call, Moid *result, Node *at);
  Holder holder(Node *p);
  Holder holder(Tag *t);
  bool isOwnLocation(Node *p);
  // The place that NAME, of a mode REF M with values of the type T, refers to, as a C lvalue.
  String slot(String name, Holder holder, JType t, Node *at);
  // Store the value of the unit SOURCE in the location NAME for values of mode M.
  void assignUnit(String name, Holder holder, Node *source, Moid *m, Node *at);
  // Store VALUE of mode M in the location NAME. A row, which nothing else
  // may hold, replaces the old one.
  void assign(String name, Holder holder, String value, Moid *m, Node *at);
  String checked(String name, Node *at);
  // The value that NAME refers to, of mode M.
  String value(String name, Holder holder, Moid *m, Node *at);
  // destination := source; the value is the destination, if it is WANTED.
  String assignation(Node *p, bool wanted);
  // The name that the GENERATOR makes, with the value of SOURCE in it: the
  // value, which is copied unless it is new, becomes the location, so that
  // no first value is made. Null if the generator has to make its value.
  String generated(Node *generator, Node *source, Node *at);
  // Whether P selects a field, which is not a row of fields, through the name of a structure.
  bool isFieldOfName(Node *p);
  // The value, of mode M, of the field that P selects (isFieldOfName), without making its name.
  String field(Node *p, Moid *m);
  // The structure from which the SELECTION P selects a field through a name.
  String structure(Node *p);
  static Moid *fieldMode(Node *selection, int i);
  String selection(Node *p);
  String identityRelation(Node *p);
  String logicFunction(Node *p);
  String dereferencing(Node *p);
  // The value of the location NAME, for the assigning operators.
  String value(String name, Node *unit, Moid *m, Node *at);
  String voiding(Node *p);
  String uniting(Node *p);
  String widening(Node *p);
};

}  // namespace a68c
