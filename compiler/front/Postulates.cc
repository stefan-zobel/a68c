// C++ port of a68j's Postulates.java, itself a port of ga68's
// a68-postulates.cc: postulates needed for improving.
// equivalence of modes.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/Postulates.h"

#include "front/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

namespace Postulates {

// a68_init_postulates: initialise use of postulate-lists.
void initPostulates(A68 &a68) {
  a68.topPostulate = nullptr;
  a68.topPostulateList = nullptr;
}

// a68_free_postulate_list: make old postulates available for new use.
void freePostulateList(A68 &a68, Postulate *start, Postulate *stop) {
  if (start == stop) {
    return;
  }

  Postulate *last = start;
  for (; last->next != stop; last = last->next) {
    ;
  }

  last->next = a68.topPostulateList;
  a68.topPostulateList = start;
}

// a68_make_postulate: add postulates to postulate-list.
void makePostulate(A68 &a68, Ref<Postulate *> p, Moid *a, Moid *b) {
  Postulate *newOne;

  if (a68.topPostulateList != nullptr) {
    newOne = a68.topPostulateList;
    a68.topPostulateList = a68.topPostulateList->next;
  } else {
    // C: ggc_cleared_alloc<POSTULATE_T> ().
    newOne = new Postulate();
    a68.newPostulates++;
  }

  newOne->a = a;
  newOne->b = b;
  newOne->next = p.get();
  p.set(newOne);
}

// a68_is_postulated_pair: where postulates are in the list.
Postulate *isPostulatedPair(A68 &a68, Postulate *p, Moid *a, Moid *b) {
  for (; p != nullptr; p = p->next) {
    if (p->a == a && p->b == b) {
      return p;
    }
  }

  return nullptr;
}

// a68_is_postulated: where postulate is in the list.
Postulate *isPostulated(A68 &a68, Postulate *p, Moid *a) {
  for (; p != nullptr; p = p->next) {
    if (p->a == a) {
      return p;
    }
  }

  return nullptr;
}

}  // namespace Postulates
}  // namespace a68c
