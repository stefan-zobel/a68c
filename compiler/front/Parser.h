// C++ port of a68j's Parser.java, itself a port of ga68's
// a68-parser.cc: parser driver and utilities.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include <initializer_list>
#include <stdexcept>

namespace a68c {

// Mailloux-type parser driver and parser utilities (a68-parser.cc).
// See the long comment at the top of a68-parser.cc for an overview of the
// parser phases.
namespace Parser {

// A negated attribute in a whether pattern: C's -ATTR.
struct Not {
  Attribute attribute;
};

// An element of a whether pattern: an attribute, or a negated attribute.
struct Pat {
  Attribute attribute;
  bool negated;
  Pat(Attribute a) : attribute(a), negated(false) {}
  Pat(Not n) : attribute(n.attribute), negated(true) {}
};

// a68.h
inline const int MOID_ERROR_WIDTH = 80;
inline const int PRIMAL_SCOPE = 0;
// gcc_assert
void gccAssert(bool cond);
// gcc_unreachable
InternalError gccUnreachable();
// a68_is_ref_refety_flex
bool isRefRefetyFlex(A68 &a68, Moid *m);
// a68_count_operands: number of operands in an operator parameter list.
int countOperands(A68 &a68, Node *p);
// a68_count_formal_bounds
int countFormalBounds(A68 &a68, Node *p);
// a68_count_pictures
void countPictures(A68 &a68, Node *p, int *k);
// a68_is_semicolon_less: whether token cannot follow semicolon or EXIT.
bool isSemicolonLess(A68 &a68, Node *p);
// a68_is_formal_bounds
bool isFormalBounds(A68 &a68, Node *p);
// a68_is_unit_terminator
bool isUnitTerminator(A68 &a68, Node *p);
// a68_is_loop_keyword
bool isLoopKeyword(A68 &a68, Node *p);
// a68_is_declaration
bool isDeclaration(A68 &a68, Node *p);
// a68_yields_value
bool yieldsValue(A68 &a68, Node *p);
// a68_get_good_attribute
Attribute getGoodAttribute(A68 &a68, Node *p);
// a68_dont_mark_here: preferably don't put intelligible diagnostic here.
bool dontMarkHere(A68 &a68, Node *p);
// renumber_nodes: renumber nodes in subtree P, starting with n[0].
void renumberNodes(A68 &a68, Node *p, int *n);
// a68_new_node_info
NodeInfo *newNodeInfo(A68 &a68);
// a68_new_genie_info
GInfo *newGenieInfo(A68 &a68);
// a68_new_node: a new parse tree node with proper defaults.
Node *newNode(A68 &a68);
// a68_some_node
Node *someNode(A68 &a68, String t);
// a68_new_symbol_table
Table *newSymbolTable(A68 &a68, Table *p);
// a68_new_moid
Moid *newMoid(A68 &a68);
// a68_new_pack
Pack *newPack(A68 &a68);
// a68_new_tag
Tag *newTag(A68 &a68);
// make_special_mode: make a special, internal mode with number M.
Moid *makeSpecialMode(A68 &a68, int m);
// -a in an a68_whether argument list.
Not not_(Attribute a);
// a68_whether: whether attributes match in subsequent nodes. Pattern
// elements are Attributes (WILDCARD and KEYWORD have their special
// meaning) or not for a negated attribute. The terminating STOP of
// the C version is omitted.
bool whether(A68 &a68, Node *p, std::initializer_list<Pat> pattern);
template <typename... T>
inline bool whether(A68 &a68, Node *p, T... pattern) {
  return whether(a68, p, {Pat(pattern)...});
}
// a68_is_one_of: whether one of a series of attributes matches a node (STOP omitted).
bool isOneOf(A68 &a68, Node *p, std::initializer_list<Attribute> as);
template <typename... T>
inline bool isOneOf(A68 &a68, Node *p, T... as) {
  return isOneOf(a68, p, {Attribute(as)...});
}
// a68_make_sub: isolate nodes p-q making p a branch to p-q.
//
//
// From x - p - a - b - c - q - y
// To   x - t - y
//          |
//          p - a - b - c - q
//
void makeSub(A68 &a68, Node *p, Node *q, Attribute t);
// find_level: find symbol table at level I.
Table *findLevel(A68 &a68, Node *n, int i);
// a68_is_new_lexical_level: whether P is top of lexical level.
bool isNewLexicalLevel(A68 &a68, Node *p);
// a68_new_string: concatenation of the arguments; null if the first is null.
String newString(std::initializer_list<String> parts);
template <typename... T>
inline String newString(T... parts) {
  return newString({String(parts)...});
}
// tie_label_to_serial: tie label to the clause it is defined in.
void tieLabelToSerial(A68 &a68, Node *p);
// tie_label
void tieLabel(A68 &a68, Node *p, Node *unit);
// tie_label_to_unit
void tieLabelToUnit(A68 &a68, Node *p);
// a68_attribute_name
String attributeName(Attribute attr);

}  // namespace Parser

}  // namespace a68c
