// a68c C backend: row variables whose rows are on the C stack.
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

// Small rows on the C stack: the row of a variable need not be on the heap
// if nothing can refer to it or to its elements after the range of the
// variable. That holds for a direct row variable (Facts::isDirectRow:
// one dimension, elements of a primitive mode, not used by inner routines)
// that is not flexible, if every applied occurrence of it is
//
// - the row of an element whose value is read, a[i];
// - the row of an element that is the destination of a voided assignation,
//     or of a standard assigning operator that is voided or dereferenced;
// - the destination of a voided assignation, which copies the elements;
// - the operand of LWB, UPB or ELEMS.
//
// Any other use, such as the value of the row or a slice, may hold the
// elements longer, and the row stays on the heap.
class StackRows {
 public:
  CGen *g = nullptr;
  Set<Tag *> held;
  // The depth of the block with the C variable.
  Map<Tag *, int> depths;
  // The variables of ranges with labels: a jump can skip their declarations.
  Set<Tag *> skippable;
  StackRows(CGen *g);
  // Find the uses that do not allow a row on the stack in P and the nodes after it.
  void analyse(Node *p);
  void visit(Node *p);
  // a[i] op:= e.
  void assigning(Node *formula);
  // The destination of the ASSIGNATION or the assigning FORMULA P, whose value is not used.
  void destination(Node *p);
  // Whether P is a[i] for an identifier a.
  bool isElement(Node *p);
  // Whether the operator OP only reads the bounds of ARG, the value of a variable.
  bool isBounds(Node *op, Node *arg);
  // The C variable of T is declared in the current block; LABELS: its range has labels.
  void declared(Tag *t, bool labels);
  // Whether the row on the stack of the variable T with the bounds B is
  // the same wherever T is used after its declaration, so that the C code
  // need not read its bounds and the place of its elements.
  bool isFixed(Tag *t, const List<String> &b);
  static bool isConstant(const List<String> &b);
  // The number of elements for which the variable T with values of mode M
  // and the bounds B gets room on the stack, or -1 if its row must be on
  // the heap. The room is declared where the declaration of T is
  // elaborated, so this must be in the block of the C variable. A jump
  // from another function could find other values in it.
  int room(Tag *t, Moid *m, const List<String> &b);
  // The size of the elements of a row of mode M.
  int size(Moid *m);
};

}  // namespace a68c
