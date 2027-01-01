// a68j JVM backend: coercions (reference: a68-low-coercions.cc).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/GenCoercions.h"

#include "front/All.h"
#include "mid/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

namespace GenCoercions {

// Whether the UNITING P makes the parts of a straightened item: the
// union is one of the items of print, printf, read or readf
// (A68#itemUnions), and its value is not of a mode of it
// (MoidsMisc#straightens, -fgenie, -fformats).
bool isSpread(Gen *g, Node *p) {
  return p != nullptr && p->attribute == Attribute::UNITING && p->sub != nullptr && p->sub->type != nullptr &&
         g->a68.itemUnions.contains(JType::base(p->type)) &&
         JType::of(g->a68, p->sub->type) != JType::UNION &&
         !MoidsMisc::isUnitable(g->a68, JType::base(p->sub->type), JType::base(p->type),
                                MoidsMisc::SAFE_DEFLEXING);
}

// Add to OUT the UNITINGs that make the parts of a straightened item
// (isSpread) and can yield the value of the item U: U itself, or
// units of the clause that it is, as in print ((b | point | 0)).
void spreads(Gen *g, Node *u, List<Node *> &out) {
  if (isSpread(g, u)) {
    out.add(u);
    return;
  }
  switch (u->attribute) {
    case CALL:
    case FORMULA:
    case MONADIC_FORMULA:
    case ASSIGNATION:
    case GENERATOR:
    case CAST:
    case SLICE:
    case SELECTION:
    case ROUTINE_TEXT:
    case FORMAT_TEXT:
    case COLLATERAL_CLAUSE:
    case VOIDING:
    case ROWING:
    case DEREFERENCING:
    case IDENTITY_DECLARATION:
    case VARIABLE_DECLARATION:
    case PROCEDURE_DECLARATION:
    case PROCEDURE_VARIABLE_DECLARATION:
    case OPERATOR_DECLARATION:
    case BRIEF_OPERATOR_DECLARATION:
    case MODE_DECLARATION:
    case UNITING: {
    } break;
    default: {
      for (Node *p = u->sub; p != nullptr; p = p->next) {
        spreads(g, p, out);
      }
    } break;
  }
}

// Whether the item U can be a straightened one, see spreads.
bool canSpread(Gen *g, Node *u) {
  List<Node *> found;
  spreads(g, u, found);
  return !found.isEmpty();
}

}  // namespace GenCoercions
}  // namespace a68c
