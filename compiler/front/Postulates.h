// C++ port of a68j's Postulates.java, itself a port of ga68's
// a68-postulates.cc: postulates needed for improving.
// equivalence of modes.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// Postulates needed for improving equivalence of modes (a68-postulates.cc).
namespace Postulates {

// a68_init_postulates: initialise use of postulate-lists.
void initPostulates(A68 &a68);
// a68_free_postulate_list: make old postulates available for new use.
void freePostulateList(A68 &a68, Postulate *start, Postulate *stop);
// a68_make_postulate: add postulates to postulate-list.
void makePostulate(A68 &a68, Ref<Postulate *> p, Moid *a, Moid *b);
// a68_is_postulated_pair: where postulates are in the list.
Postulate *isPostulatedPair(A68 &a68, Postulate *p, Moid *a, Moid *b);
// a68_is_postulated: where postulate is in the list.
Postulate *isPostulated(A68 &a68, Postulate *p, Moid *a);

}  // namespace Postulates

}  // namespace a68c
