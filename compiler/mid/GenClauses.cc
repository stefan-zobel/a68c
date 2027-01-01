// a68j JVM backend: clauses (reference: a68-low-clauses.cc).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/GenClauses.h"

#include "front/All.h"
#include "mid/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

namespace GenClauses {

// Flatten the phrases of a serial clause (units, declarations, labeled units, EXIT) in order.
void phrases(Node *p, const List<Node *> &out) {
  for (Node *q = p->sub; q != nullptr; q = q->next) {
    switch (q->attribute) {
      case SERIAL_CLAUSE:
      case INITIALISER_SERIES:
      case ENQUIRY_CLAUSE: phrases(q, out); break;
      case SEMI_SYMBOL:
      case COMMA_SYMBOL: break;
      default: out.add(q); break;
    }
  }
}

// The tags of the labels in a LABEL subtree (a unit can have several labels).
List<Tag *> labelTags(Node *label, const List<Tag *> &out) {
  for (Node *q = label->sub; q != nullptr; q = q->next) {
    if (q->attribute == Attribute::DEFINING_IDENTIFIER) {
      out.add(q->tag);
    } else if (q->attribute == Attribute::LABEL) {
      labelTags(q, out);
    }
  }
  return out;
}

bool isDeclaration(Node *q) {
  switch (q->attribute) {
    case DECLARATION_LIST:
    case IDENTITY_DECLARATION:
    case VARIABLE_DECLARATION:
    case PROCEDURE_DECLARATION:
    case PROCEDURE_VARIABLE_DECLARATION:
    case OPERATOR_DECLARATION:
    case BRIEF_OPERATOR_DECLARATION:
    case MODE_DECLARATION:
    case PRIORITY_DECLARATION: return true;
    default: return false;
  }
}

// Pairs {SPECIFIER, UNIT} below P, in order.
void specifiedUnits(Node *p, const List<List<Node *>> &out) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute == Attribute::SPECIFIER) {
      out.add(List<Node *>{p, p->next->next});
      p = p->next->next;
    } else if (p->sub != nullptr && p->attribute != Attribute::UNIT) {
      specifiedUnits(p->sub, out);
    }
  }
}

}  // namespace GenClauses
}  // namespace a68c
