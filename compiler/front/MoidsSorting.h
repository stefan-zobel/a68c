// C++ port of a68j's MoidsSorting.java, itself a port of ga68's
// a68-moids-sorting.cc: MOID sorting routines.
// Original: Copyright (C) 2026 James Bohl.
//
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// Routines for ordering modes (a68-moids-sorting.cc).
//
// Attribute differences use Attribute::ordinal(), which equals the
// numeric value of the C enumerator. Symbol texts are interned token texts,
// so the C pointer comparisons on TEXT are kept as reference comparisons.
namespace MoidsSorting {

// Sort modes in UNION packs (a68_sort_union_packs).
void sortUnionPacks(A68 &a68, Moid *m);

}  // namespace MoidsSorting

}  // namespace a68c
