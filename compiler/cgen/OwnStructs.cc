// a68c C backend: structure variables whose names are never values.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/OwnStructs.h"

#include "front/All.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

OwnStructs::OwnStructs(CGen *g) : g(g) {}

bool OwnStructs::contains(Tag *t) {
  return variables.contains(t) && !held.contains(t) && g->facts->frameSlot(t) < 0;
}

// Find the variables, and the uses that can make a name, in P and the nodes after it.
void OwnStructs::analyse(Node *p) {
  for (; p != nullptr; p = p->next) {
    visit(p);
  }
}

void OwnStructs::visit(Node *p) {
  switch (p->attribute) {
    case VARIABLE_DECLARATION: {
      List<Node *> defs;
      Facts::definitions(p, defs);
      for (Node *d : defs) {
        if (JType::of(g->a68, JType::base(d->tag->type)->sub) == JType::STRUCT) {
          variables.add(d->tag);
        }
      }
      analyse(p->sub);
    } break;
    case DEREFERENCING: {
      Node *s = Facts::strip(p->sub);
      if (s->attribute == Attribute::FORMULA && g->facts->assigningOperator(s) != nullptr) {
        place(s->sub);
        analyse(s->sub->next->next);
      } else {
        place(p->sub);
      }
    } break;
    case VOIDING: {
      Node *s = Facts::strip(p->sub);
      if (s->attribute == Attribute::ASSIGNATION ||
          (s->attribute == Attribute::FORMULA && g->facts->assigningOperator(s) != nullptr)) {
        place(s->sub);
        analyse(s->sub->next->next);
      } else {
        analyse(p->sub);
      }
    } break;
    case IDENTIFIER: {
      if (p->tag != nullptr) {
        held.add(p->tag);
      }
      analyse(p->sub);
    } break;
    default: analyse(p->sub); break;
  }
}

// P is used as a place only.
void OwnStructs::place(Node *p) {
  Node *s = Rows::inner(p);
  if (s->attribute == Attribute::SELECTION && JType::of(g->a68, Gen::mode(s->sub->next)) == JType::REF) {
    place(s->sub->next);
  } else if (s->attribute == Attribute::SLICE && g->facts->isElement(s) &&
             JType::of(g->a68, Gen::mode(s->sub)) == JType::REF) {
    place(s->sub);
    analyse(s->sub->next);
  } else if (s->attribute != Attribute::IDENTIFIER) {
    visit(s);
  }
}

}  // namespace a68c
