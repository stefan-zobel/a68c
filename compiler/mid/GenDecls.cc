// a68j JVM backend: declarations (reference: a68-low-decls.cc).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/GenDecls.h"

#include "front/All.h"
#include "mid/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

namespace GenDecls {

// The defining identifiers and operators of a declaration or declaration list.
void allDefinitions(Node *d, const List<Node *> &out) {
  if (d->attribute == Attribute::DECLARATION_LIST) {
    for (Node *q = d->sub; q != nullptr; q = q->next) {
      if (GenClauses::isDeclaration(q)) {
        allDefinitions(q, out);
      }
    }
  } else if (GenClauses::isDeclaration(d) && d->attribute != Attribute::MODE_DECLARATION &&
             d->attribute != Attribute::PRIORITY_DECLARATION) {
    definitions(d, out);
  }
}

// Whether the defining identifier (operator) DEF is declared PUB.
bool isPublic(Node *def) {
  return def->tag != nullptr && def->tag->publicized;
}

// ------------------------------------------------------------------
// Serial clause prologue.
// ------------------------------------------------------------------

// The defining identifiers (operators) of a declaration of one kind:
// K: K , defining, =, unit or [PUBLIC] [qualifier] [PROC|OP|declarer] defining ....
void definitions(Node *p, const List<Node *> &out) {
  if (p->sub->attribute == p->attribute) {
    definitions(p->sub, out);
    out.add(p->sub->next->next);
    return;
  }
  for (Node *q = p->sub; q != nullptr; q = q->next) {
    if (q->attribute == Attribute::DEFINING_IDENTIFIER || q->attribute == Attribute::DEFINING_OPERATOR) {
      out.add(q);
      return;
    }
  }
}

// Whether the variable TAG (of mode REF M) gets its location when its
// range is entered: LOC variables without rows are C variables of the
// range in ga68, so they exist (with a SKIP value) before their
// declaration; HEAP variables and those with rows are generated at the
// declaration.
bool cellAtEntry(Tag *t) {
  Moid *m = JType::base(t->type);
  return t->heap != Attribute::HEAP_SYMBOL && m->sub != nullptr && !JType::base(m->sub)->hasRows;
}

}  // namespace GenDecls
}  // namespace a68c
