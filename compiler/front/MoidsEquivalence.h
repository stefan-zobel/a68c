// C++ port of a68j's MoidsEquivalence.java, itself a port of ga68's
// a68-parser-moids-equivalence.cc: prove equivalence of modes.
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

// Routines for establishing equivalence of modes.
//
// After I made this mode equivalencer (in 1993), I found:
//
// Algol Bulletin 30.3.3 C.H.A. Koster: On infinite modes, 86-89 [1969],
//
// which essentially concurs with this test on mode equivalence I wrote.
// It is elementary logic anyway: prove equivalence, assuming equivalence.
namespace MoidsEquivalence {

// Whether two modes are structurally equivalent (a68_prove_moid_equivalence).
bool proveMoidEquivalence(A68 &a68, Moid *p, Moid *q);

}  // namespace MoidsEquivalence

}  // namespace a68c
