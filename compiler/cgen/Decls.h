// a68c C backend: declarations.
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

// Declarations.
class Decls {
 public:
  CGen *g = nullptr;
  // The variables that get their location from their declaration, see takesFirst.
  Set<Tag *> taking;
  Decls(CGen *g);
  static List<Node *> definitions(Node *p);
  // At the start of a range, for its declaration D: the identifiers get
  // the values they have before their declarations are elaborated, SKIP
  // for identities and the variables that exist in the whole range, NIL
  // for other variables. Procedures can be called from here on.
  // LABELS: the range has labels, so that a jump can skip the declaration.
  void prologue(Node *d, bool labels);
  void declaration(Node *p);
  // The declarer of the VARIABLE_DECLARATION P.
  static Node *declarer(Node *p);
  void variable(Node *q, const List<List<String>> &bounds);
  // What the C variable of the row variable T holds for the row V.
  String location(Tag *t, String v);
  // Whether the row variable T of mode REF M, declared with the value of
  // SOURCE, can take the row of this value: it is new, or M is flexible
  // and the value is copied anyway. The source must not use the variable,
  // which has no row yet.
  bool takesValue(Tag *t, Moid *m, Node *source);
  // Whether the variable T of mode REF M can take the structure of SOURCE, or a copy of it, as its location.
  bool takesStruct(Tag *t, Moid *m, Node *source);
  // Whether the variable defined at Q, which exists in its whole range,
  // can do without a first value, because nothing sees it before its
  // declaration gives it the structure or united value of the source.
  bool takesFirst(Node *q);
  static bool uses(Node *p, Tag *t);
};

}  // namespace a68c
