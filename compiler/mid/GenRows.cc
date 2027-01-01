// C++ port of the parts of a68j's GenRows.java that the C back end uses:
// the bounds of declarers and the subscripts of slices.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/GenRows.h"

#include <cstdlib>

#include "front/All.h"
#include "mid/All.h"

namespace a68c {
namespace GenRows {

static BoundPair noBounds = {nullptr, nullptr};
BoundPair *const NO_BOUNDS = &noBounds;

// Whether a generator whose bounds do not fit its mode is an error of the
// compiler (the environment variable A68J_GEN_CHECK is "error").
static bool check() {
  const char *v = std::getenv("A68J_GEN_CHECK");
  return v != nullptr && String(v).equals("error");
}

// The number of bounds pairs that the description of mode M with bounds
// takes: one for each dimension of a row, one for a STRING, none for a
// union or a name.
static int pairs(Gen *g, Moid *m, int depth) {
  m = JType::base(m);
  if (depth > 50) {
    return 0;
  }
  Modes &md = g->a68.modes;
  if (m == md.STRING) {
    return 1;
  }
  if (m == md.CHAR) {
    return 0;
  }
  switch (JType::of(g->a68, m)) {
    case JType::ROW: {
      Moid *r = m->attribute == Attribute::FLEX_SYMBOL ? JType::base(m->sub) : m;
      return r->dim + pairs(g, r->sub, depth + 1);
    }
    case JType::STRUCT: {
      int n = 0;
      for (Pack *q = m->pack; q != nullptr; q = q->next) {
        n += pairs(g, q->type, depth + 1);
      }
      return n;
    }
    default: return 0;
  }
}

static void collectBounds(Node *p, List<BoundPair *> &out) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute == Attribute::BOUNDS_LIST || p->attribute == Attribute::BOUND) {
      collectBounds(p->sub, out);
    } else if (p->attribute == Attribute::UNIT) {
      Node *lower = nullptr;
      if (p->next != nullptr && p->next->attribute == Attribute::COLON_SYMBOL) {
        lower = p;
        p = p->next->next;
      }
      out.add(new BoundPair{lower, p});
    }
  }
}

// collect_declarer_bounds_1: pairs {lower or null, upper}. With GA68
// exactly the pairs that ga68 collects; otherwise the pairs that the
// description of the mode takes (declarerBounds): also NO_BOUNDS for a
// STRING and for the rows of a mode whose declarer is not at hand (a mode
// of an accessed module), and the pairs of a declarer shared by several
// fields once for each field.
static void collectDeclarerBounds(Gen *g, Node *p, List<BoundPair *> &out, int depth, bool ga68) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute == Attribute::BOUNDS) {
      collectBounds(p->sub, out);
    } else if (p->attribute == Attribute::INDICANT && String("STRING").equals(p->info->symbol)) {
      if (!ga68) {
        out.add(NO_BOUNDS);
      }
      return;
    } else if (p->attribute == Attribute::INDICANT) {
      if (p->tag != nullptr && p->tag->type != nullptr && p->tag->type->hasRows && depth < 50) {
        Node *declarer = p->tag->node->next->next;
        if (!ga68 && declarer->attribute != Attribute::DECLARER) {
          // The mode comes from a module, whose interface has no bounds:
          // empty rows.
          for (int n = pairs(g, p->tag->type, 0); n > 0; n--) {
            out.add(NO_BOUNDS);
          }
        } else {
          collectDeclarerBounds(g, declarer, out, depth + 1, ga68);
        }
      }
    } else if (p->attribute == Attribute::DECLARER && p->type != nullptr &&
               (JType::base(p->type)->attribute == Attribute::UNION_SYMBOL || !p->type->hasRows)) {
      return;
    } else if (!ga68 && p->attribute == Attribute::STRUCTURED_FIELD) {
      // DECLARER a, b, c: the pairs of the declarer for each field.
      int fields = 1;
      Node *f = p;
      while (f->sub != nullptr && f->sub->attribute == Attribute::STRUCTURED_FIELD) {
        f = f->sub;
        fields++;
      }
      List<BoundPair *> one;
      collectDeclarerBounds(g, f->sub, one, depth, false);
      for (int k = 0; k < fields; k++) {
        out.addAll(one);
      }
    } else {
      collectDeclarerBounds(g, p->sub, out, depth, ga68);
    }
  }
}

const List<BoundPair *> *declarerBounds(Gen *g, Node *declarer, Moid *m) {
  if (declarer == nullptr) {
    return nullptr;
  }
  List<BoundPair *> *bounds = new List<BoundPair *>();
  if (JType::base(m)->attribute != Attribute::UNION_SYMBOL) {
    collectDeclarerBounds(g, declarer->sub, *bounds, 0, false);
  }
  int expected = pairs(g, m, 0);
  if (bounds->size() != expected) {
    if (check()) {
      throw InternalError(String("generator: ")
                          << bounds->size() << " bounds pairs collected, " << expected << " expected");
    }
    return nullptr;
  }
  return bounds;
}

bool isElementAccess(Gen *g, Node *p) {
  Node *prim = p->sub;
  List<Node *> subs;
  if (!subscripts(prim->next, subs)) {
    return false;
  }
  Moid *pm = JType::base(Gen::mode(prim));
  Moid *rowMode = JType::of(g->a68, pm) == JType::REF ? JType::base(pm->sub) : pm;
  if (rowMode->attribute == Attribute::FLEX_SYMBOL) {
    rowMode = JType::base(rowMode->sub);
  }
  return subs.size() == rowMode->dim;
}

void indexerItems(Node *p, const List<Node *> &out) {
  for (Node *q = p->sub; q != nullptr; q = q->next) {
    switch (q->attribute) {
      case Attribute::UNIT:
      case Attribute::TRIMMER: out.add(q); break;
      case Attribute::GENERIC_ARGUMENT_LIST:
      case Attribute::GENERIC_ARGUMENT: indexerItems(q, out); break;
      default: break;
    }
  }
}

bool subscripts(Node *p, const List<Node *> &out) {
  for (Node *q = p->sub; q != nullptr; q = q->next) {
    switch (q->attribute) {
      case Attribute::UNIT: out.add(q); break;
      case Attribute::GENERIC_ARGUMENT_LIST:
        if (!subscripts(q, out)) {
          return false;
        }
        break;
      case Attribute::TRIMMER: return false;
      default: break;
    }
  }
  return true;
}

}  // namespace GenRows
}  // namespace a68c
