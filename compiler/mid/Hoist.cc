// C++ port of the analysis of a68j's Hoist.java: the rows whose descriptors
// a loop can read once.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/Hoist.h"

#include <cstdio>
#include <cstdlib>

#include "front/All.h"
#include "mid/All.h"

namespace a68c {
namespace Hoist {

static bool on() {
  const char *v = std::getenv("A68J_HOIST_ROWS");
  return !(v != nullptr && String(v).equals("off"));
}

static void walk(Gen *g, Node *p, Set<Tag *> &candidates, Set<Tag *> &escaped);

// Whether M is a one-dimensional row mode (FLEX allowed) of a primitive
// element.
static bool rowElem(Gen *g, Moid *m) {
  m = JType::base(m);
  if (m != nullptr && m->attribute == Attribute::FLEX_SYMBOL) {
    m = JType::base(m->sub);
  }
  if (m == nullptr || m->attribute != Attribute::ROW_SYMBOL || m->dim != 1 || m->sub == nullptr) {
    return false;
  }
  JType t = JType::of(g->a68, JType::base(m->sub));
  switch (t) {
    case JType::BOOL:
    case JType::INT:
    case JType::LONG:
    case JType::FLOAT:
    case JType::DOUBLE: return true;
    default: return false;
  }
}

// Whether X is a variable declared in this compilation unit and not a
// direct one, whose location holds a value that is not primitive.
static bool ownCell(Gen *g, Tag *x) {
  if (x == nullptr || !x->variable || g->direct.contains(x) || g->isIntrinsic(x) ||
      Intrinsics::isModuleTag(x) || g->owner(x) == nullptr) {
    return false;
  }
  Moid *m = JType::base(x->type);
  if (JType::of(g->a68, m) != JType::REF || m->sub == nullptr) {
    return false;
  }
  return !JType::of(g->a68, JType::base(m->sub)).isPrimitive();
}

static bool candidate(Gen *g, Tag *t) {
  if (t == nullptr || !t->variable || t->heap == Attribute::STATIC_SYMBOL) {
    return false;
  }
  Moid *m = JType::base(t->type);
  return m != nullptr && m->attribute == Attribute::REF_SYMBOL && rowElem(g, m->sub) && ownCell(g, t);
}

static void visit(Gen *g, Node *p, Set<Tag *> &candidates, Set<Tag *> &escaped) {
  switch (p->attribute) {
    case Attribute::VARIABLE_DECLARATION: {
      List<Node *> defs;
      GenDecls::definitions(p, defs);
      for (Node *d : defs) {
        if (candidate(g, d->tag)) {
          candidates.add(d->tag);
        }
      }
      walk(g, p->sub, candidates, escaped);
      break;
    }
    case Attribute::DEREFERENCING:
      if (GenUnits::strip(p->sub)->attribute != Attribute::IDENTIFIER) {
        walk(g, p->sub, candidates, escaped);
      }
      break;
    case Attribute::SLICE:
      if (GenUnits::strip(p->sub)->attribute == Attribute::IDENTIFIER) {
        walk(g, p->sub->next, candidates, escaped);  // the indexer only
      } else {
        walk(g, p->sub, candidates, escaped);
      }
      break;
    case Attribute::VOIDING: {
      Node *s = GenUnits::strip(p->sub);
      if ((s->attribute == Attribute::ASSIGNATION ||
           (s->attribute == Attribute::FORMULA && Direct::assigningOperator(g, s) != nullptr)) &&
          GenUnits::strip(s->sub)->attribute == Attribute::IDENTIFIER) {
        walk(g, s->sub->next->next, candidates, escaped);
      } else {
        walk(g, p->sub, candidates, escaped);
      }
      break;
    }
    case Attribute::IDENTIFIER:
      if (p->tag != nullptr) {
        escaped.add(p->tag);
      }
      walk(g, p->sub, candidates, escaped);
      break;
    default: walk(g, p->sub, candidates, escaped); break;
  }
}

static void walk(Gen *g, Node *p, Set<Tag *> &candidates, Set<Tag *> &escaped) {
  for (; p != nullptr; p = p->next) {
    visit(g, p, candidates, escaped);
  }
}

Set<Tag *> analyse(Gen *g, Node *p) {
  Set<Tag *> candidates;
  Set<Tag *> escaped;
  walk(g, p, candidates, escaped);
  candidates.removeAll(escaped);
  candidates.removeIf([&](Tag *t) {
    Routine *owner = g->owner(t);
    return owner == nullptr || owner->frameSlots.containsKey(t);
  });
  if (std::getenv("A68J_DEBUG_HOIST") != nullptr) {
    for (Tag *t : candidates.items()) {
      std::fprintf(stderr, "a68j: hoistable row variable %s at %s\n", t->node->symbol().str().c_str(),
                   Gen::where(t->node).str().c_str());
    }
  }
  return candidates;
}

// Whether P contains an assignation to the variable T or an assigning
// operator applied to it.
static bool assigns(Gen *g, Node *p, Tag *t) {
  for (Node *q = p->sub; q != nullptr; q = q->next) {
    if (q->attribute == Attribute::ASSIGNATION ||
        (q->attribute == Attribute::FORMULA && Direct::assigningOperator(g, q) != nullptr)) {
      Node *d = GenUnits::strip(q->sub);
      if (d->attribute == Attribute::IDENTIFIER && d->tag == t) {
        return true;
      }
    }
    if (assigns(g, q, t)) {
      return true;
    }
  }
  return false;
}

// The tag of the row subscripted by the element access P if it may be
// hoisted in some loop, else null.
static Tag *subscripted(Gen *g, Node *p) {
  if (p->attribute != Attribute::SLICE || !GenRows::isElementAccess(g, p)) {
    return nullptr;
  }
  Node *prim = GenUnits::strip(p->sub);
  if (prim->attribute != Attribute::IDENTIFIER || prim->tag == nullptr) {
    return nullptr;
  }
  Tag *t = prim->tag;
  if (g->hoistable.contains(t)) {
    return t;
  }
  // An identity of a row mode, in a local of this routine.
  if (!t->variable && JType::of(g->a68, t->type) == JType::ROW && rowElem(g, t->type)) {
    Routine *owner = g->owner(t);
    if (owner != nullptr && !owner->frameSlots.containsKey(t)) {
      return t;
    }
  }
  return nullptr;
}

static void accesses(Gen *g, Node *p, List<Tag *> &out) {
  for (Node *q = p->sub; q != nullptr; q = q->next) {
    if (g->routineOf.containsKey(q)) {
      continue;
    }
    Tag *t = subscripted(g, q);
    if (t != nullptr && !out.contains(t)) {
      out.add(t);
    }
    accesses(g, q, out);
  }
}

// The tags declared inside P (identifiers, operators, labels, the FOR
// identifier).
static void definitions(Node *p, Set<Tag *> &out) {
  for (Node *q = p->sub; q != nullptr; q = q->next) {
    if (q->tag != nullptr &&
        (q->attribute == Attribute::DEFINING_IDENTIFIER || q->attribute == Attribute::DEFINING_OPERATOR ||
         q->attribute == Attribute::DEFINING_INDICANT)) {
      out.add(q->tag);
    }
    definitions(q, out);
  }
}

List<Tag *> unchanged(Gen *g, Node *loop) {
  if (!on()) {
    return List<Tag *>();
  }
  List<Tag *> tags;
  accesses(g, loop, tags);
  if (tags.isEmpty()) {
    return tags;
  }
  Set<Tag *> defined;
  definitions(loop, defined);
  List<Tag *> kept;
  for (Tag *t : tags) {
    if (!(defined.contains(t) || (t->variable && assigns(g, loop, t)))) {
      kept.add(t);
    }
  }
  return kept;
}

}  // namespace Hoist
}  // namespace a68c
