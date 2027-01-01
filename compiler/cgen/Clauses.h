// a68c C backend: clauses.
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

// Clauses. A range becomes a block, so that the C compiler knows how long its values are needed.
class Clauses {
 public:
  // A label: the K-th one (from 1) of the clause with the number CLAUSE.
  struct Target {
    int clause;
    int k;

    String name() { return String("label_") << clause << String("_") << k; }
  };

  CGen *g = nullptr;
  Clauses(CGen *g);
  // The mode of the value of P. As an operand of UPB, for example, a clause
  // can yield rows of several modes; then the mode of one of them.
  Moid *mode(Node *p);
  String closed(Node *p);
  // The serial clause P with a value of mode WANT, in a block of its own.
  String serial(Node *p, Moid *want);
  // The phrases of a serial or enquiry clause, in the current block: what
  // an enquiry clause declares is visible in the parts that follow it.
  String phrases(Node *p, Moid *want);
  // Whether P is in the standard postlude, whose only unit is stop: SKIP.
  static bool inPostlude(Node *p);
  // The modes of the clauses with labels that are functions of their own.
  Map<Node *, Moid *> yields;
  Map<Node *, int> clauseNumbers;
  Map<Tag *, Target *> targets;
  // The clauses to which other functions jump, and the routines that they are in.
  Set<int> caught;
  Set<Routine *> catching;
  // The clauses of CAUGHT that enclose the current place in the current function, the outermost first.
  List<int> active;
  // The number of them at the labels of a clause.
  Map<int, int> depths;
  // At the start of a function.
  void start();
  // Whether other functions jump into the function of R.
  bool catches(Routine *r);
  bool catchesHere();
  // Find the labels and the jumps between functions in P, which is in the routine IN.
  void findJumps(Node *p, Routine *in);
  void findLabels(Node *p);
  void findJumps(Node *p, Routine *in, bool procedure);
  // The serial clause P with labels. A label is one of C, and a jump in the
  // same function a goto. For a jump from another function the clause is
  // entered in a list, from which a68_jump comes back with longjmp.
  String labeled(Node *p, const List<Node *> &phrases, Moid *want);
  String jump(Node *p);
  // A jump as a procedure.
  String proceduring(Node *p);
  String enquiry(Node *part, Moid *mode);
  String conditional(Node *p);
  // IF_PART, THEN_PART and an optional ELSE_PART or ELIF_PART, or their brief forms.
  void conditional(Node *ifPart, Moid *want, String r);
  String integerCase(Node *p);
  void integerCase(Node *part, Moid *want, String r);
  String conformity(Node *p);
  void conformity(Node *part, Moid *want, String r);
  // [FOR i] [FROM a] [BY b] [TO c] [WHILE e] DO s OD.
  String loop(Node *p);
  String collateral(Node *p);
  // A parallel clause. With -fpar-threads every unit is a function that the
  // runtime calls in a thread of its own; otherwise the units are
  // elaborated one after the other.
  String parallel(Node *p);
  // ACCESS_CLAUSE: a revelation and the controlled clause.
  String access(Node *p);
  String assertion(Node *p);
};

}  // namespace a68c
