// a68c C backend: modes, frames, identifiers and dispatch.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include <climits>
#include <cmath>
#include <algorithm>
#include "mid/Gen.h"
#include "mid/JType.h"
#include "mid/Facts.h"
#include "cgen/Forward.h"
#include "cgen/Clauses.h"
#include "cgen/Decls.h"
#include "cgen/ForeignC.h"
#include "cgen/FormatTexts.h"
#include "cgen/Modules.h"
#include "cgen/NewValues.h"
#include "cgen/Operators.h"
#include "cgen/OwnStructs.h"
#include "cgen/PartialCalls.h"
#include "cgen/Rows.h"
#include "cgen/RuntimeCalls.h"
#include "cgen/StackCells.h"
#include "cgen/StackRows.h"
#include "cgen/Straightening.h"
#include "cgen/Units.h"

namespace a68c {

// Generates C from the tree of a particular program, for the runtime in the
// directory runtime (see runtime/a68.h and runtime/a68_object.h). The
// semantics are those of the JVM back end (Gen), whose analyses are
// shared through Facts.
//
// The methods for units emit statements and return an operand: a constant
// or the name of a C variable that nothing changes afterwards, or null for a
// value of mode VOID. So every intermediate value has a variable of its own,
// and the units are elaborated from left to right, an order that C leaves
// open within an expression.
//
// Every routine text becomes a C function with the parameters mut
// (the connection of the thread to the heap), env (the frame of the
// enclosing routine) and those of the routine text. Its variable fr
// is its frame, or env if it needs none (Facts::hasFrame).
class CGen {
 public:
  A68 &a68;
  Facts *facts = nullptr;
  Units *units = new Units(this);
  Clauses *clauses = new Clauses(this);
  Decls *decls = new Decls(this);
  Operators *operators = new Operators(this);
  Rows *rows = new Rows(this);
  StackRows *stackRows = new StackRows(this);
  OwnStructs *ownStructs = new OwnStructs(this);
  StackCells *stackCells = new StackCells(this);
  Modules *modules = new Modules(this);
  NewValues *newValues = new NewValues(this);
  PartialCalls *partialCalls = new PartialCalls(this);
  FormatTexts *formatTexts = new FormatTexts(this);
  Straightening *straightening = new Straightening(this);
  ForeignC *foreignC = new ForeignC(this);
  RuntimeCalls *runtimeCalls = new RuntimeCalls(this);
  // The routine that is being generated.
  Routine *cur = nullptr;
  StringBuilder types;
  StringBuilder prototypes;
  StringBuilder functions;
  StringBuilder body;
  int indent = 0;
  int temps = 0;
  List<Routine *> work;
  Set<Routine *> scheduled;
  // The C variables of the tags that live in one.
  Map<Tag *, String> variables;
  // The variables (of a mode REF M) whose name is their own location, never NIL.
  Set<Tag *> ownLocations;
  // The variables whose location is on the stack, see StackCells.
  Set<Tag *> ownCells;
  Map<Moid *, String> descriptors;
  Map<Moid *, String> elementDescriptors;
  Map<int, String> unitedDescriptors;
  Set<String> helpers;
  Map<String, String> files;
  Map<Node *, int> order;
  Map<Tag *, int> firstUse;
  CGen(A68 &a68, String sourceFile);
  // The C source of the program or module.
  String compile();
  void number(Node *p);
  // Whether the identifier defined at DEF can be seen before its declaration is elaborated.
  bool visibleBefore(Node *def);
  void line(String s);
  // A line that ends with an opening brace.
  void open(String s);
  void close(String s);
  // A line between two parts of a block, such as "} else {".
  void middle(String s);
  // The number of the open blocks.
  int depth();
  // A new variable for the value EXPR of the type T.
  String temp(JType t, String expr);
  // The name of a new C variable.
  String name();
  // A new variable for an index, EXPR.
  String int64(String expr);
  // A new variable that the branches of a clause set to its value of mode M; null for VOID.
  String result(Moid *m, Node *at);
  void set(String result, String value);
  // The representation of the mode M, if the C back end has it.
  JType type(Moid *m, Node *at);
  static String ctype(JType t);
  static String declarator(JType t, String name);
  // The member of a68_slot for values of the type T.
  static String member(JType t);
  // The C lvalue of type T at ADDRESS.
  static String place(JType t, String address);
  // The descriptor of the structures of mode M.
  String descriptor(Moid *m, Node *at);
  // Whether values of the type T belong to the object that holds them.
  static bool isPart(JType t);
  String part(int slot, Moid *m, Node *at);
  // The mode of SKIP of the union M.
  static Moid *firstMode(Moid *m, Node *at);
  // The descriptor of united values that have the mode M, which is no union.
  String united(Moid *m, Node *at);
  // The descriptor of the elements of the rows of mode M.
  String elements(Moid *m, Node *at);
  // The descriptor NAME of objects with SLOTS slots.
  void describe(String name, int slots, const List<int> &pointers, const List<String> &parts,
                const List<int> &chars);
  template <typename T>
  static String array(String type, const List<T> &elements) {
    if (elements.isEmpty()) {
      return "0";
    }
    StringBuilder sb;
    for (int i = 0; i < elements.size(); i++) {
      sb.append(i == 0 ? "" : ", ").append(elements.get(i));
    }
    return String("(const ") << type << String("[]){") << sb.toString() << String("}");
  }
  static String constant(const Value &v);
  static String quote(String text);
  // The arguments "file, line" for a runtime error at P.
  String where(Node *p);
  static String function(Routine *r);
  // The C function of the routine text (or clause with labels) TEXT, which is generated if it is not yet.
  Routine *routineFor(Node *text);
  String signature(Routine *r);
  static List<Tag *> parameters(Routine *r);
  // The mode of the value that R yields.
  Moid *valueMode(Routine *r);
  // Declare the external function with the signature TEXT, if it is not yet declared.
  void external(String text);
  // The static function NAME with the text TEXT, if it is not yet defined.
  void define(String name, String text);
  void routine(Routine *r);
  void makeFrame(Routine *r);
  // The frame of the routine OWNER, which encloses the current one.
  String frame(Routine *owner);
  bool encloses(Routine *r);
  String variable(Tag *t);
  // The type of the C variable (or slot) of T: a direct variable holds the value itself.
  JType holder(Tag *t, Node *at);
  // The value of T; that of the variable itself if it is direct.
  String load(Tag *t, Node *at);
  // Whether the current function holds T in a C variable.
  bool isLocal(Tag *t);
  // At the start of the range of T: its C variable with an initial value.
  void declare(Tag *t, String value, Node *at);
  void store(Tag *t, String value, Node *at);
  // VALUE of mode FROM where a value of mode TO is needed.
  String adjust(String value, Moid *from, Moid *to, Node *at);
  // The value SKIP of mode M.
  String skip(Moid *m, Node *at);
  // The value of the unit P for an identity or a parameter: a structure or
  // a row is copied, unless it is new or can never change.
  String copy(String value, Node *p, Moid *m);
  // The value of the unit P for a new holder that can change it.
  String own(String value, Node *p, Moid *m);
  String copyValue(String value, Moid *m, Node *at);
  // The name that a generator for mode M makes, with the BOUNDS of the
  // declarer (Rows::bounds). The first value is that of
  // Rows::initial.
  String generate(Moid *m, const List<List<String>> &bounds, Node *at);
  // The same as skipLocation, on the stack; in the block of the variable.
  String stackLocation(Moid *m);
  // The name of a variable of mode M without rows that holds SKIP.
  String skipLocation(Moid *m, Node *at);
  // A structure or united value of mode M without rows as a generator makes it: filled with zeroes.
  String zero(Moid *m, Node *at);
  String unit(Node *p);
};

}  // namespace a68c
