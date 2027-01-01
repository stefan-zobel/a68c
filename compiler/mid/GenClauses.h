// a68j JVM backend: clauses (reference: a68-low-clauses.cc).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

// Clauses.
namespace GenClauses {

// Flatten the phrases of a serial clause (units, declarations, labeled units, EXIT) in order.
void phrases(Node *p, const List<Node *> &out);
// The tags of the labels in a LABEL subtree (a unit can have several labels).
List<Tag *> labelTags(Node *label, const List<Tag *> &out);
bool isDeclaration(Node *q);
// Pairs {SPECIFIER, UNIT} below P, in order.
void specifiedUnits(Node *p, const List<List<Node *>> &out);

}  // namespace GenClauses

}  // namespace a68c
