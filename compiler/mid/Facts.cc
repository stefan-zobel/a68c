// a68j JVM backend: the analyses that the C backend shares.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/Facts.h"

#include "front/All.h"
#include "mid/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

// Analyse the particular program or the module of A68, which was parsed without errors.
Facts::Facts(A68 &a68, String sourceFile) {
  g = new Gen(a68, "Program", sourceFile);
  Node *top = a68.job.topNode;
  programRoutine = new Gen::Routine(0, top, nullptr, "program");
  Routine *program = programRoutine;
  g->routines.add(program);
  g->checkLowering(top);
  g->routineOf.put(top, program);
  g->moduleDef = Gen::findModuleDef(top);
  g->moduleText = Gen::findModuleText(top);
  Capture::analyse(g, top, program);
  g->moduleFrame(program);
  g->direct = Direct::analyse(g, top, true);
  g->hoistable = Hoist::analyse(g, top);
}

Routine *Facts::program() {
  return programRoutine;
}

// The clause with the declarations of a module, or null for a particular program.
Node *Facts::moduleClause() {
  return g->moduleDef == nullptr ? nullptr : Gen::son(g->moduleDef, Attribute::ENQUIRY_CLAUSE);
}

// The part A of the text of the module, or null.
Node *Facts::modulePart(Attribute a) {
  return g->moduleText == nullptr ? nullptr : Gen::son(g->moduleText, a);
}

// The modules that the module accesses, or null.
Node *Facts::revelation() {
  return modulePart(Attribute::REVELATION_PART);
}

// The serial clause of the postlude of the module, or null.
Node *Facts::postlude() {
  Node *p = modulePart(Attribute::POSTLUDE_PART);
  return p == nullptr || p->sub == nullptr ? nullptr : p->sub->next;
}

// The name of the module that the MODULE_INDICANT P denotes, or null for one without a prelude.
String Facts::moduleOf(Node *p) {
  Tag *t = Taxes::findTagGlobal(g->a68, p->symbolTable, Attribute::MODULE_SYMBOL, p->symbol());
  return t == nullptr || t->moif == nullptr || Intrinsics::ludeClass(t->moif->name) == nullptr
             ? nullptr
             : t->moif->name;
}

// The public tags of the module, in order.
List<Tag *> Facts::publicTags() {
  return g->pubTags;
}

// The name and the mode of a public tag, the same in the module and in the programs that use it.
String Facts::moduleKey(Tag *t) {
  return Intrinsics::moduleKey(g, t);
}

// The routine of the node P (a routine text), or null if it has none of its own.
Routine *Facts::routineOf(Node *p) {
  return g->routineOf.get(p);
}

// The routine in which T is declared, or null for a tag of the standard environment.
Routine *Facts::owner(Tag *t) {
  return g->owner(t);
}

// The slot of T in the frame of its routine, or -1 if no inner routine uses it.
int Facts::frameSlot(Tag *t) {
  Routine *r = g->owner(t);
  return r == nullptr || !r->frameSlots.containsKey(t) ? -1 : r->frameSlots.get(t);
}

bool Facts::hasFrame(Routine *r) {
  return r->hasFrame();
}

// Whether the variable T is kept without a location (see Direct).
bool Facts::isDirect(Tag *t) {
  return g->direct.contains(t);
}

// The direct variable denoted by P, or null.
Tag *Facts::directVariable(Node *p) {
  return Direct::of(g, p);
}

// Whether T is a row variable whose name is never a value and that no inner routine uses (see Hoist).
bool Facts::isDirectRow(Tag *t) {
  return g->hoistable.contains(t);
}

// The rows that the loop clause LOOP subscripts and cannot change (see Hoist).
List<Tag *> Facts::unchangedRows(Node *loop) {
  return Hoist::unchanged(g, loop);
}

// The routine text of T if it is a procedure or operator that cannot change, or null.
Node *Facts::staticProc(Tag *t) {
  return t == nullptr ? nullptr : g->staticProcs.get(t);
}

// The formal hole for C of T if it is a procedure or operator declared with one, or null.
Node *Facts::foreignProc(Tag *t) {
  return t == nullptr ? nullptr : g->foreignProcs.get(t);
}

// The formal hole for Java of T if it is a procedure or operator declared with one, or null.
Node *Facts::javaProc(Tag *t) {
  return t == nullptr ? nullptr : g->javaProcs.get(t);
}

// What the formal hole P names.
String Facts::holeText(Node *p) {
  return GenJava::text(p);
}

// Whether the variable T gets its location when its range is entered.
bool Facts::cellAtEntry(Tag *t) {
  return GenDecls::cellAtEntry(t);
}

bool Facts::isIntrinsic(Tag *t) {
  return g->isIntrinsic(t);
}

// Whether T comes from a module other than POSIX.
bool Facts::isModuleTag(Tag *t) {
  return Intrinsics::isModuleTag(t);
}

String Facts::name(Tag *t) {
  return Intrinsics::name(t);
}

// The name of a standard operator with the codes of its operands, such as opabs_i.
String Facts::method(String prefix, String name, Moid *proc) {
  return Intrinsics::method(g, prefix, name, proc);
}

String Facts::mangle(String name) {
  return Intrinsics::mangle(name);
}

String Facts::code(Moid *m) {
  return Intrinsics::code(g, m);
}

bool Facts::isBits(Moid *m) {
  return Intrinsics::isBits(g, m);
}

// The operator that the assigning operator N applies ("+" for "+:="), or null.
String Facts::assigningName(String n) {
  return Intrinsics::assigningName(n);
}

// The operator of the FORMULA x op:= y if it is a standard assigning operator, or null.
String Facts::assigningOperator(Node *formula) {
  return formula->sub == nullptr || formula->sub->next == nullptr ? nullptr
                                                                  : Direct::assigningOperator(g, formula);
}

// Whether the FORMULA a[i] op:= y can do without a name of the element (see Intrinsics#isElementAssigning).
bool Facts::isElementAssigning(Node *formula) {
  return formula->sub != nullptr && formula->sub->next != nullptr &&
         Intrinsics::isElementAssigning(g, formula);
}

// The value of the plain denotation P (see GenUnits#denotationValue).
Value Facts::denotationValue(Node *p) {
  return GenUnits::denotationValue(g, p);
}

// The value of a widened denotation, if it is converted from its text directly, or null.
Value Facts::widenedDenotation(Node *widening) {
  return Tables::widenedDenotation(g, widening);
}

Node *Facts::strip(Node *p) {
  return GenUnits::strip(p);
}

void Facts::arguments(Node *p, const List<Node *> &out) {
  GenUnits::collectArguments(p, out);
}

// The arguments of a call in their order, null for one that is left out.
void Facts::argumentSlots(Node *p, const List<Node *> &out) {
  GenUnits::collectArgumentSlots(p, out);
}

List<Tag *> Facts::parameters(Node *routineText) {
  return GenUnits::parameters(routineText);
}

void Facts::phrases(Node *p, const List<Node *> &out) {
  GenClauses::phrases(p, out);
}

// The labels in the LABEL subtree P.
List<Tag *> Facts::labels(Node *p) {
  List<Tag *> out;
  return GenClauses::labelTags(p, out);
}

bool Facts::isDeclaration(Node *p) {
  return GenClauses::isDeclaration(p);
}

void Facts::definitions(Node *p, const List<Node *> &out) {
  GenDecls::definitions(p, out);
}

// Whether the value of P is new, or held by an identity, so that it need not be copied.
bool Facts::needsNoCopy(Node *p) {
  return GenUnits::ownedValue(g, p) || GenUnits::freshValue(p);
}

// Whether the value of P is new, so that nothing else can hold it.
bool Facts::isFresh(Node *p) {
  return GenUnits::freshValue(p);
}

// The bounds in a declarer for a value of mode M (see GenRows#declarerBounds), or null.
const List<BoundPair *> *Facts::declarerBounds(Node *declarer, Moid *m) {
  return GenRows::declarerBounds(g, declarer, m);
}

// Whether the SLICE P selects one element.
bool Facts::isElement(Node *p) {
  return GenRows::isElementAccess(g, p);
}

// The subscripts of an indexer P; false if there are trimmers.
bool Facts::subscripts(Node *p, const List<Node *> &out) {
  return GenRows::subscripts(p, out);
}

// The subscripts (UNIT) and trimmers (TRIMMER) of an indexer.
void Facts::indexerItems(Node *p, const List<Node *> &out) {
  GenRows::indexerItems(p, out);
}

// The number of the mode M in united values.
int Facts::unionTag(Moid *m) {
  return JType::unionTag(g, m);
}

// The pairs {SPECIFIER, UNIT} of a conformity clause below P.
void Facts::specifiedUnits(Node *p, const List<List<Node *>> &out) {
  GenClauses::specifiedUnits(p, out);
}

Facts::FormatParts *Facts::formatParts(Node *formatText) {
  GenFormats::Parts p = GenFormats::parts(g, formatText);
  return new FormatParts{p.text, p.ints, p.formats};
}

// The procedure of Genie_Formats that makes a format of PARTS, or null without access to the module.
Tag *Facts::formatProcedure(Node *formatText, FormatParts *parts) {
  return MoidsCheck::genieFormatsTag(formatText->symbolTable, parts->isDynamic() ? "gfmtd" : "gfmt");
}

// Whether R is the function of a unit of a parallel clause that runs in a thread.
bool Facts::isParallelUnit(Routine *r) {
  return r->parUnit;
}

// The units of the parallel clause P.
List<Node *> Facts::parallelUnits(Node *p) {
  List<Node *> units;
  GenUnits::collectArguments(p->sub->next->sub, units);
  return units;
}

// Whether R is the function of a dynamic part of a format text, whose value has the mode R.want.
bool Facts::isFormatPart(Routine *r) {
  return r->valueUnit;
}

// Whether the parts of the value of the UNITING P are items of their own (see GenCoercions#isSpread).
bool Facts::isSpread(Node *p) {
  return GenCoercions::isSpread(g, p);
}

// The UNITINGs for which isSpread holds and that can yield the value of the item U.
List<Node *> Facts::spreads(Node *u) {
  List<Node *> found;
  GenCoercions::spreads(g, u, found);
  return found;
}

// Whether a value of mode M can be united to the union U of the items of the transput.
bool Facts::isMember(Moid *m, Moid *u) {
  return MoidsMisc::isUnitable(g->a68, m, u, MoidsMisc::SAFE_DEFLEXING);
}

// The member REF M of the union U, or null.
Moid *Facts::nameMember(Moid *m, Moid *u) {
  return MoidsMisc::nameMember(g->a68, m, u);
}

// The index of the field that the SELECTION P selects from a structure or its name, or -1.
int Facts::fieldIndex(Node *p) {
  Moid *m = JType::base(Gen::mode(p->sub->next));
  if (m->attribute == Attribute::REF_SYMBOL) {
    m = JType::base(m->sub);
  }
  if (m->attribute != Attribute::STRUCT_SYMBOL) {
    return -1;
  }
  String field = Gen::son(p->sub, Attribute::FIELD_IDENTIFIER)->info->symbol;
  int i = 0;
  for (Pack *q = m->pack; q != nullptr; q = q->next, i++) {
    if (field.equals(q->text)) {
      return i;
    }
  }
  return -1;
}

}  // namespace a68c
