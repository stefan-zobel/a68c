// a68j JVM backend: declarations (reference: a68-low-decls.cc).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

// Declarations. Each declaration leaves nothing on the stack.
namespace GenDecls {

// The defining identifiers and operators of a declaration or declaration list.
void allDefinitions(Node *d, const List<Node *> &out);
// Whether the defining identifier (operator) DEF is declared PUB.
bool isPublic(Node *def);
// The defining identifiers (operators) of a declaration of one kind:
// K: K , defining, =, unit or [PUBLIC] [qualifier] [PROC|OP|declarer] defining ....
void definitions(Node *p, const List<Node *> &out);
// Whether the variable TAG (of mode REF M) gets its location when its
// range is entered: LOC variables without rows are C variables of the
// range in ga68, so they exist (with a SKIP value) before their
// declaration; HEAP variables and those with rows are generated at the
// declaration.
bool cellAtEntry(Tag *t);

}  // namespace GenDecls

}  // namespace a68c
