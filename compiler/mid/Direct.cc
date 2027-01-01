// a68j JVM backend: variables kept in JVM locals (docs/BACKEND.md section 3).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/Direct.h"

#include "front/All.h"
#include "mid/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

namespace Direct {

static bool candidate(Gen *g, Tag *t);
static void walk(Gen *g, Node *p, const Set<Tag *> &candidates, const Set<Tag *> &escaped);
static void visit(Gen *g, Node *p, const Set<Tag *> &candidates, const Set<Tag *> &escaped);

// Find the direct variables of the program P (after Capture::analyse).
Set<Tag *> analyse(Gen *g, Node *p) {
  return analyse(g, p, false);
}

// The same; POINTERS: also the variables that hold names and procedures.
Set<Tag *> analyse(Gen *g, Node *p, bool pointers) {
  Set<Tag *> candidates;
  Set<Tag *> escaped;
  walk(g, p, candidates, escaped);
  candidates.removeAll(escaped);
  candidates.removeIf(
      [&](auto t) { return !pointers && !JType::of(g->a68, JType::base(t->type)->sub).isPrimitive(); });
  candidates.removeIf([&](auto t) {
    Routine *owner = g->owner(t);
    return owner == nullptr || owner->frameSlots.containsKey(t);
  });
  if (std::getenv("A68J_DEBUG_DIRECT") != nullptr) {
    for (Tag *t : candidates.items()) {
      std::fprintf(stderr, "a68j: direct variable %s at %s\n", t->node->symbol().str().c_str(),
                   Gen::where(t->node).str().c_str());
    }
  }
  return candidates;
}

// Whether the variable TAG may be direct by its declaration.
static bool candidate(Gen *g, Tag *t) {
  if (t == nullptr || t->heap == Attribute::HEAP_SYMBOL || t->heap == Attribute::STATIC_SYMBOL) {
    return false;
  }
  Moid *m = JType::base(t->type);
  if (m == nullptr || m->attribute != Attribute::REF_SYMBOL || !GenDecls::cellAtEntry(t)) {
    return false;
  }
  switch (JType::of(g->a68, m->sub)) {
    case BOOL:
    case INT:
    case LONG:
    case FLOAT:
    case DOUBLE:
    case REF:
    case PROC: return true;
    default: return false;
  }
}

static void walk(Gen *g, Node *p, const Set<Tag *> &candidates, const Set<Tag *> &escaped) {
  for (; p != nullptr; p = p->next) {
    visit(g, p, candidates, escaped);
  }
}

static void visit(Gen *g, Node *p, const Set<Tag *> &candidates, const Set<Tag *> &escaped) {
  switch (p->attribute) {
    case VARIABLE_DECLARATION: {
      List<Node *> defs;
      GenDecls::definitions(p, defs);
      for (Node *d : defs) {
        if (candidate(g, d->tag)) {
          candidates.add(d->tag);
        }
      }
      walk(g, p->sub, candidates, escaped);
    } break;
    case DEREFERENCING: {
      Node *s = GenUnits::strip(p->sub);
      if (s->attribute == Attribute::FORMULA && assigningOperator(g, s) != nullptr &&
          GenUnits::strip(s->sub)->attribute == Attribute::IDENTIFIER) {
        // (x +:= e) used for its new value.
        walk(g, s->sub->next->next, candidates, escaped);
      } else if (s->attribute != Attribute::IDENTIFIER) {
        walk(g, p->sub, candidates, escaped);
      }
    } break;
    case VOIDING: {
      Node *s = GenUnits::strip(p->sub);
      if (s->attribute == Attribute::ASSIGNATION &&
          GenUnits::strip(s->sub)->attribute == Attribute::IDENTIFIER) {
        walk(g, s->sub->next->next, candidates, escaped);
      } else if (s->attribute == Attribute::FORMULA && assigningOperator(g, s) != nullptr &&
                 GenUnits::strip(s->sub)->attribute == Attribute::IDENTIFIER) {
        walk(g, s->sub->next->next, candidates, escaped);
      } else {
        walk(g, p->sub, candidates, escaped);
      }
    } break;
    case IDENTIFIER: {
      if (p->tag != nullptr) {
        escaped.add(p->tag);
      }
      walk(g, p->sub, candidates, escaped);
    } break;
    default: walk(g, p->sub, candidates, escaped); break;
  }
}

// The operator of FORMULA (without ":=", e.g. "+") if it is a standard
// assigning operator REF M op M, otherwise null.
String assigningOperator(Gen *g, Node *formula) {
  Node *op = formula->sub->next;
  if (op == nullptr || op->tag == nullptr || !g->isIntrinsic(op->tag) || Intrinsics::isModuleTag(op->tag)) {
    return nullptr;
  }
  Moid *proc = JType::base(op->tag->type);
  if (proc == nullptr || proc->pack == nullptr || proc->pack->next == nullptr ||
      JType::of(g->a68, proc->pack->type) != JType::REF) {
    return nullptr;
  }
  return Intrinsics::assigningName(Intrinsics::name(op->tag));
}

// The direct variable denoted by P (an identifier, possibly wrapped), or null.
Tag *of(Gen *g, Node *p) {
  Node *s = GenUnits::strip(p);
  return s->attribute == Attribute::IDENTIFIER && s->tag != nullptr && g->direct.contains(s->tag) ? s->tag
                                                                                                  : nullptr;
}

}  // namespace Direct
}  // namespace a68c
