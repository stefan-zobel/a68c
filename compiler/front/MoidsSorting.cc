// C++ port of a68j's MoidsSorting.java, itself a port of ga68's
// a68-moids-sorting.cc: MOID sorting routines.
// Original: Copyright (C) 2026 James Bohl.
//
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/MoidsSorting.h"

#include "front/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

namespace MoidsSorting {

static int packsOrdering(A68 &a68, Pack *a, Pack *b);
static int packsOrdering(A68 &a68, Pack *a, Pack *b, bool compareNames);
static int modeOrdering(A68 &a68, Moid *a, Moid *b);
static void addModeToPackSorted(A68 &a68, Ref<Pack *> p, Moid *m, String text, Node *node);
static Pack *sortUnionPack(A68 &a68, Pack *u);

// Forward references: not needed in Java (mode_ordering, sort_union_pack).

// packs_ordering with the default compare_names = true.
static int packsOrdering(A68 &a68, Pack *a, Pack *b) {
  return packsOrdering(a68, a, b, true);
}

// Returns a negative value if 'a' should be ordered after 'b'.
// Returns a positive value if 'a' should be ordered before 'b'.
// Returns zero if 'a' and 'b' are equivalent (packs_ordering).
static int packsOrdering(A68 &a68, Pack *a, Pack *b, bool compareNames) {
  for (; a != nullptr && b != nullptr; a = a->next, b = b->next) {
    int order = modeOrdering(a68, a->type, b->type);
    if (order != 0) {
      return order;
    }
    if (compareNames) {
      if (a->text.differs(b->text)) {
        if (a->text == nullptr) {
          return 1;
        }
        if (b->text == nullptr) {
          return -1;
        }

        int cmp = CType::strcmp(a->text, b->text);
        if (cmp != 0) {
          return -cmp;
        }
      }
    }
  }
  return 0;
}

// Returns a negative value if 'a' should be ordered after 'b'.
// Returns a positive value if 'a' should be ordered before 'b'.
// Returns zero if 'a' and 'b' are equivalent (mode_ordering).
static int modeOrdering(A68 &a68, Moid *a, Moid *b) {
  if (a == b) {
    return 0;
  }
  int r = ordinal(a->attribute) - ordinal(b->attribute);
  if (r != 0) {
    return r;
  }
  r = a->dim - b->dim;
  if (r != 0) {
    return r;
  }
  if (a->attribute == STANDARD) {
    return CType::strcmp(a->node->info->symbol, b->node->info->symbol);
  } else if (a->equivalentMode == b || b->equivalentMode == a) {
    return 0;
  } else if (Postulates::isPostulatedPair(a68, a68.topPostulate, a, b) != nullptr ||
             Postulates::isPostulatedPair(a68, a68.topPostulate, b, a) != nullptr) {
    return 0;
  } else if (a->attribute == INDICANT) {
    if (a->node == nullptr) {
      return 1;
    }
    if (b->node == nullptr) {
      return -1;
    }
    if (a->node == b->node) {
      return 0;
    }
    return CType::strcmp(a->node->info->symbol, b->node->info->symbol);
  } else if (a->attribute == REF_SYMBOL) {
    return modeOrdering(a68, a->sub, b->sub);
  } else if (a->attribute == ROW_SYMBOL) {
    return modeOrdering(a68, a->sub, b->sub);
  } else if (a->attribute == FLEX_SYMBOL) {
    return modeOrdering(a68, a->sub, b->sub);
  } else if (a->attribute == STRUCT_SYMBOL) {
    Postulate *save = a68.topPostulate;
    Postulates::makePostulate(a68, ref(&a68.topPostulate), a, b);
    r = packsOrdering(a68, a->pack, b->pack);
    Postulates::freePostulateList(a68, a68.topPostulate, save);
    a68.topPostulate = save;
    return r;
  } else if (a->attribute == UNION_SYMBOL) {
    a->pack = sortUnionPack(a68, a->pack);
    b->pack = sortUnionPack(a68, b->pack);
    return packsOrdering(a68, a->pack, b->pack, false);
  } else if (a->attribute == PROC_SYMBOL) {
    Postulate *save = a68.topPostulate;
    Postulates::makePostulate(a68, ref(&a68.topPostulate), a, b);
    r = modeOrdering(a68, a->sub, b->sub);
    if (r == 0) {
      r = packsOrdering(a68, a->pack, b->pack, false);
    }
    Postulates::freePostulateList(a68, a68.topPostulate, save);
    a68.topPostulate = save;
    return r;
  } else if (a->attribute == SERIES_MODE || a->attribute == STOWED_MODE) {
    return packsOrdering(a68, a->pack, b->pack, false);
  }
  return 0;
}

// Add a moid to a sorted pack, maybe with a (field) name (add_mode_to_pack_sorted).
static void addModeToPackSorted(A68 &a68, Ref<Pack *> p, Moid *m, String text, Node *node) {
  Pack *z = Parser::newPack(a68);

  z->type = m;
  z->text = text;
  z->node = node;

  Pack *next = p.get();
  Pack *previous = nullptr;
  while (next != nullptr) {
    int order = modeOrdering(a68, m, next->type);
    if (order > 0) {
      break;
    }
    previous = next;
    next = next->next;
  }
  z->next = next;
  z->previous = previous;

  if (previous == nullptr) {
    p.set(z);
  } else {
    previous->next = z;
  }

  if (next != nullptr) {
    next->previous = z;
  }
}

// Sort modes in a UNION pack (sort_union_pack).
static Pack *sortUnionPack(A68 &a68, Pack *u) {
  Ref<Pack *> z = box<Pack *>(nullptr);
  for (Pack *t = u; t != nullptr; t = t->next) {
    addModeToPackSorted(a68, z, t->type, nullptr, t->node);
  }
  return z.val();
}

// Sort modes in UNION packs (a68_sort_union_packs).
void sortUnionPacks(A68 &a68, Moid *m) {
  for (; m != nullptr; m = m->next) {
    if (m->attribute == UNION_SYMBOL) {
      m->pack = sortUnionPack(a68, m->pack);
    }
  }
}

}  // namespace MoidsSorting
}  // namespace a68c
