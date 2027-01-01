// a68j JVM backend: the analyses that the C backend shares.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include "mid/GenFormats.h"
#include "mid/GenRows.h"
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

// What the analyses of the JVM back end (Capture, Direct) and
// its naming of the standard operators (Intrinsics) know about a
// program, for the C back end (a68j.c), which shares them. No class file is
// generated.
class Facts {
 public:
  // The parts of a format text (see GenFormats): the text for the module
  // Genie_Formats, and its dynamic parts, which yield INT and FORMAT.
  struct FormatParts {
    String text_;
    List<Node *> ints_;
    List<Node *> formats_;

    // The text, in UTF-8.
    String text() const { return text_; }
    const List<Node *> &ints() const { return ints_; }
    const List<Node *> &formats() const { return formats_; }
    bool isDynamic() const { return !ints_.isEmpty() || !formats_.isEmpty(); }
  };

  Gen *g = nullptr;
  Routine *programRoutine = nullptr;
  // Analyse the particular program or the module of A68, which was parsed without errors.
  Facts(A68 &a68, String sourceFile);
  Routine *program();
  // The clause with the declarations of a module, or null for a particular program.
  Node *moduleClause();
  // The part A of the text of the module, or null.
  Node *modulePart(Attribute a);
  // The modules that the module accesses, or null.
  Node *revelation();
  // The serial clause of the postlude of the module, or null.
  Node *postlude();
  // The name of the module that the MODULE_INDICANT P denotes, or null for one without a prelude.
  String moduleOf(Node *p);
  // The public tags of the module, in order.
  List<Tag *> publicTags();
  // The name and the mode of a public tag, the same in the module and in the programs that use it.
  String moduleKey(Tag *t);
  // The routine of the node P (a routine text), or null if it has none of its own.
  Routine *routineOf(Node *p);
  // The routine in which T is declared, or null for a tag of the standard environment.
  Routine *owner(Tag *t);
  // The slot of T in the frame of its routine, or -1 if no inner routine uses it.
  int frameSlot(Tag *t);
  bool hasFrame(Routine *r);
  // Whether the variable T is kept without a location (see Direct).
  bool isDirect(Tag *t);
  // The direct variable denoted by P, or null.
  Tag *directVariable(Node *p);
  // Whether T is a row variable whose name is never a value and that no inner routine uses (see Hoist).
  bool isDirectRow(Tag *t);
  // The rows that the loop clause LOOP subscripts and cannot change (see Hoist).
  List<Tag *> unchangedRows(Node *loop);
  // The routine text of T if it is a procedure or operator that cannot change, or null.
  Node *staticProc(Tag *t);
  // The formal hole for C of T if it is a procedure or operator declared with one, or null.
  Node *foreignProc(Tag *t);
  // The formal hole for Java of T if it is a procedure or operator declared with one, or null.
  Node *javaProc(Tag *t);
  // What the formal hole P names.
  static String holeText(Node *p);
  // Whether the variable T gets its location when its range is entered.
  static bool cellAtEntry(Tag *t);
  bool isIntrinsic(Tag *t);
  // Whether T comes from a module other than POSIX.
  static bool isModuleTag(Tag *t);
  static String name(Tag *t);
  // The name of a standard operator with the codes of its operands, such as opabs_i.
  String method(String prefix, String name, Moid *proc);
  static String mangle(String name);
  String code(Moid *m);
  bool isBits(Moid *m);
  // The operator that the assigning operator N applies ("+" for "+:="), or null.
  static String assigningName(String n);
  // The operator of the FORMULA x op:= y if it is a standard assigning operator, or null.
  String assigningOperator(Node *formula);
  // Whether the FORMULA a[i] op:= y can do without a name of the element (see Intrinsics#isElementAssigning).
  bool isElementAssigning(Node *formula);
  // The value of the plain denotation P (see GenUnits#denotationValue).
  Value denotationValue(Node *p);
  // The value of a widened denotation, if it is converted from its text directly, or null.
  Value widenedDenotation(Node *widening);
  // The rewrite of each source file of a program for Algol 68 Genie (-fgenie),
  // which leaves the format texts to the front end, or null if the class of the
  static Node *strip(Node *p);
  static void arguments(Node *p, const List<Node *> &out);
  // The arguments of a call in their order, null for one that is left out.
  static void argumentSlots(Node *p, const List<Node *> &out);
  static List<Tag *> parameters(Node *routineText);
  static void phrases(Node *p, const List<Node *> &out);
  // The labels in the LABEL subtree P.
  static List<Tag *> labels(Node *p);
  static bool isDeclaration(Node *p);
  static void definitions(Node *p, const List<Node *> &out);
  // Whether the value of P is new, or held by an identity, so that it need not be copied.
  bool needsNoCopy(Node *p);
  // Whether the value of P is new, so that nothing else can hold it.
  static bool isFresh(Node *p);
  // The bounds in a declarer for a value of mode M (see GenRows#declarerBounds), or null.
  const List<BoundPair *> *declarerBounds(Node *declarer, Moid *m);
  // Whether the SLICE P selects one element.
  bool isElement(Node *p);
  // The subscripts of an indexer P; false if there are trimmers.
  static bool subscripts(Node *p, const List<Node *> &out);
  // The subscripts (UNIT) and trimmers (TRIMMER) of an indexer.
  static void indexerItems(Node *p, const List<Node *> &out);
  // The number of the mode M in united values.
  int unionTag(Moid *m);
  // The pairs {SPECIFIER, UNIT} of a conformity clause below P.
  static void specifiedUnits(Node *p, const List<List<Node *>> &out);
  FormatParts *formatParts(Node *formatText);
  // The procedure of Genie_Formats that makes a format of PARTS, or null without access to the module.
  static Tag *formatProcedure(Node *formatText, FormatParts *parts);
  // Whether R is the function of a unit of a parallel clause that runs in a thread.
  static bool isParallelUnit(Routine *r);
  // The units of the parallel clause P.
  static List<Node *> parallelUnits(Node *p);
  // Whether R is the function of a dynamic part of a format text, whose value has the mode R.want.
  static bool isFormatPart(Routine *r);
  // Whether the parts of the value of the UNITING P are items of their own (see GenCoercions#isSpread).
  bool isSpread(Node *p);
  // The UNITINGs for which isSpread holds and that can yield the value of the item U.
  List<Node *> spreads(Node *u);
  // Whether a value of mode M can be united to the union U of the items of the transput.
  bool isMember(Moid *m, Moid *u);
  // The member REF M of the union U, or null.
  Moid *nameMember(Moid *m, Moid *u);
  // The index of the field that the SELECTION P selects from a structure or its name, or -1.
  static int fieldIndex(Node *p);
};

}  // namespace a68c
