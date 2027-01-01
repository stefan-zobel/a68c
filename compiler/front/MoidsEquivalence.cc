// C++ port of a68j's MoidsEquivalence.java, itself a port of ga68's
// a68-parser-moids-equivalence.cc: prove equivalence of modes.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/MoidsEquivalence.h"

#include "front/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

namespace MoidsEquivalence {

static bool arePacksEquivalent(A68 &a68, Pack *s, Pack *t);
static bool arePacksEquivalent(A68 &a68, Pack *s, Pack *t, bool compareNames);
static bool isUnitedSubset(A68 &a68, Pack *s, Pack *t);
static bool areUnitedPacksEquivalent(A68 &a68, Pack *s, Pack *t);
static bool areModesEquivalent(A68 &a68, Moid *a, Moid *b);

// Forward declarations of some of the functions defined below: not needed
// in Java (are_modes_equivalent).

// Whether packs are equivalent, same sequence of equivalence modes
// (are_packs_equivalent), with the default compare_names = true.
static bool arePacksEquivalent(A68 &a68, Pack *s, Pack *t) {
  return arePacksEquivalent(a68, s, t, true);
}

// Whether packs are equivalent, same sequence of equivalence modes (are_packs_equivalent).
static bool arePacksEquivalent(A68 &a68, Pack *s, Pack *t, bool compareNames) {
  for (; s != nullptr && t != nullptr; s = s->next, t = t->next) {
    if (!areModesEquivalent(a68, s->type, t->type)) {
      return false;
    }
    if (compareNames) {
      // Note that a name in a pack of a struct may be NULL if the
      // corresponding field is supposed to not be accessible by the user.
      // There is at present one instance of this: the standard prelude
      //
      // TEXT (s) != TEXT (t) is a pointer comparison in C.
      if (s->text.differs(t->text) &&
          !(s->text != nullptr && t->text != nullptr && s->text.equals(t->text))) {
        return false;
      }
    }
  }

  return s == nullptr && t == nullptr;
}

// Whether packs are subsets (is_united_subset).
static bool isUnitedSubset(A68 &a68, Pack *s, Pack *t) {
  // For all modes in 's' there must be an equivalent in 't'.
  for (Pack *p = s; p != nullptr; p = p->next) {
    bool f = false;
    for (Pack *q = t; q != nullptr && !f; q = q->next) {
      f = areModesEquivalent(a68, p->type, q->type);
    }

    if (!f) {
      return false;
    }
  }

  return true;
}

// Whether packs are subsets (are_united_packs_equivalent).
static bool areUnitedPacksEquivalent(A68 &a68, Pack *s, Pack *t) {
  return isUnitedSubset(a68, s, t) && isUnitedSubset(a68, t, s);
}

// Whether moids A and B are structurally equivalent (are_modes_equivalent).
static bool areModesEquivalent(A68 &a68, Moid *a, Moid *b) {
  // First lets try some cheap heuristics.

  if (a == nullptr || b == nullptr) {
    // Modes can be NO_MOID in partial argument lists.
    return false;
  } else if (a == a68.modes.ERROR || b == a68.modes.ERROR) {
    return false;
  } else if (a == b) {
    return true;
  } else if (a->attribute != b->attribute) {
    return false;
  } else if (a->dim != b->dim) {
    return false;
  } else if (a->attribute == STANDARD) {
    return (a == b);
  } else if (a->equivalentMode == b || b->equivalentMode == a) {
    return true;
  } else if (Postulates::isPostulatedPair(a68, a68.topPostulate, a, b) != nullptr ||
             Postulates::isPostulatedPair(a68, a68.topPostulate, b, a) != nullptr) {
    return true;
  } else if (a->attribute == INDICANT) {
    if (a->node == nullptr || b->node == nullptr) {
      return false;
    } else {
      return a->node == b->node;
    }
  }

  // Investigate structure.

  // We now know that 'a' and 'b' have same attribute, dimension, ...
  if (a->attribute == REF_SYMBOL) {
    // REF MODE
    return areModesEquivalent(a68, a->sub, b->sub);
  } else if (a->attribute == ROW_SYMBOL) {
    // [] MODE
    return areModesEquivalent(a68, a->sub, b->sub);
  } else if (a->attribute == FLEX_SYMBOL) {
    // FLEX [...] MODE
    return areModesEquivalent(a68, a->sub, b->sub);
  } else if (a->attribute == STRUCT_SYMBOL) {
    // STRUCT (...)
    Postulate *save = a68.topPostulate;
    Postulates::makePostulate(a68, ref(&a68.topPostulate), a, b);
    bool z = arePacksEquivalent(a68, a->pack, b->pack);
    Postulates::freePostulateList(a68, a68.topPostulate, save);
    a68.topPostulate = save;
    return z;
  } else if (a->attribute == UNION_SYMBOL) {
    // UNION (...)
    return areUnitedPacksEquivalent(a68, a->pack, b->pack);
  } else if (a->attribute == PROC_SYMBOL && a->pack == nullptr && b->pack == nullptr) {
    // PROC MOID
    return areModesEquivalent(a68, a->sub, b->sub);
  } else if (a->attribute == PROC_SYMBOL && a->pack != nullptr && b->pack != nullptr) {
    // PROC (...) MOID
    Postulate *save = a68.topPostulate;
    Postulates::makePostulate(a68, ref(&a68.topPostulate), a, b);
    bool z = areModesEquivalent(a68, a->sub, b->sub);
    if (z) {
      z = arePacksEquivalent(a68, a->pack, b->pack, false /* compare_names */);
    }
    Postulates::freePostulateList(a68, a68.topPostulate, save);
    a68.topPostulate = save;
    return z;
  } else if (a->attribute == SERIES_MODE || a->attribute == STOWED_MODE) {
    // Modes occurring in displays.
    return arePacksEquivalent(a68, a->pack, b->pack);
  }

  return false;
}

// Whether two modes are structurally equivalent (a68_prove_moid_equivalence).
bool proveMoidEquivalence(A68 &a68, Moid *p, Moid *q) {
  // Prove two modes to be equivalent under assumption that they indeed are.
  Postulate *save = a68.topPostulate;
  bool z = areModesEquivalent(a68, p, q);
  Postulates::freePostulateList(a68, a68.topPostulate, save);
  a68.topPostulate = save;
  return z;
}

}  // namespace MoidsEquivalence
}  // namespace a68c
