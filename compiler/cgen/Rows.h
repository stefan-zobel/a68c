// a68c C backend: rows and strings.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include "mid/GenRows.h"
#include "mid/Gen.h"
#include "mid/JType.h"
#include "mid/Facts.h"
#include "cgen/Forward.h"

namespace a68c {

// Rows: generators, displays, slices and selections.
class Rows {
 public:
  // The C variable with the place of the first element, and the bounds.
  struct Fixed {
    String first;
    String lwb;
    String upb;
  };

  // A68_MAX_DIMS in the runtime.
  static inline const int MAX_DIMS = 8;
  CGen *g = nullptr;
  // The C variables with the place and the bounds of the rows that the current loops keep.
  Map<Tag *, String> kept;
  // The rows on the stack whose bounds the compiler knows.
  Map<Tag *, Fixed *> fixed;
  Rows(CGen *g);
  // The row mode M without FLEX; null for STRING.
  Moid *rigid(Moid *m);
  int dims(Moid *m);
  Moid *elementMode(Moid *m);
  bool isFlexible(Moid *m);
  // Elaborate the bounds in DECLARER (null for none) for a value of mode
  // M: pairs of C values in the order in which initial takes them.
  List<List<String>> bounds(Node *declarer, Moid *m, Node *at);
  // Check that the row V has the BOUNDS of a declarer.
  void checkBounds(String v, const List<List<String>> &bounds, Node *at);
  // The initial value of a location of mode M whose rows have BOUNDS, or are empty when there are no more.
  String initial(Moid *m, Iterator<List<String>> bounds, Node *at);
  // The row of the variable T with values of mode M, the bounds B and ROOM
  // for its elements on the stack (see StackRows). If its first
  // value SOURCE is a display, the values of the units become the
  // elements; returns whether the variable has its first value.
  bool onStack(Tag *t, Moid *m, const List<String> &b, int room, Node *source, Node *at);
  // The COLLATERAL_CLAUSE that the unit P is, or null.
  static Node *collateral(Node *p);
  bool isDisplay(Node *p);
  // The row of the characters TEXT.
  String string(const List<int> &text);
  // The row of the characters of the UTF-8 text TEXT.
  String string(String text);
  // The row of the values of UNITS.
  String display(Node *p, const List<Node *> &units);
  // A new row [1 : n] of mode M with the n VALUES, which nothing else holds.
  String vector(Moid *m, const List<String> &values, Node *at);
  // On entry of the loop clause LOOP: keep the place and the bounds of the
  // rows that it subscripts and cannot change in C variables, which the C
  // compiler need not load again in each round. Returns the rows for
  // forget.
  List<Tag *> keep(Node *loop);
  // At the end of the loop clause.
  void forget(const List<Tag *> &rows);
  // The bound LWB or UPB, or the number of elements for ELEMS, of the row
  // that is the operand ARG, or null if the compiler does not know it.
  String knownBound(String operator_, Node *arg);
  // The place of the element, of type T, that the SLICE P selects from a
  // row that is fixed or that a loop keeps, or null for any other row. The
  // subscript is evaluated and checked here.
  String keptPlace(Node *p, JType t);
  static String elementPlace(String row, String index, JType t);
  bool isName(Node *p);
  // Whether P selects an element through the name of a row, so that it yields
  // the name of the element. An element of a row that is a value can be a
  // name as well, but that one is stored in the row.
  bool isElementOfName(Node *p);
  // The mode of the row that PRIMARY yields or refers to.
  Moid *rowMode(Node *primary);
  // P without wrappers and parentheses around a unit of the same mode, as in (x OF p)[i].
  static Node *inner(Node *p);
  // The row that PRIMARY yields or refers to.
  String row(Node *primary, Node *at);
  // The index of the element that the SLICE P selects from ROW.
  String index(Node *p, String row);
  // The value of the element, of mode M, that the SLICE P selects.
  String element(Node *p, Moid *m);
  // The place of the element, of type T, that the SLICE P selects; the row and the index are evaluated here.
  String place(Node *p, JType t);
  // a[i] := e without making the name of the element.
  void assignElement(Node *p, Node *source, Node *at);
  // Store the elements of the row FROM, the value of SOURCE, in those of TO; both of mode M.
  void assign(String to, String from, Node *source, Moid *m, Node *at);
  String slice(Node *p);
  String trimmed(Node *p);
  // [lower] : [upper] [AT at], or an empty trimmer.
  void trimmer(String t, Node *p);
  // The row of the fields that the SELECTION P selects from a row of structures.
  String selection(Node *p);
  String rowing(Node *p);
};

}  // namespace a68c
