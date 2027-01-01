// C++ port of a68j's Sprops.java, itself a port of ga68's
// a68-parser-sprops.cc: compute some static properties of values.
// Original: Copyright (C) 2026 Jose E. Marchesi.
// Written by Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// This parser pass computes a set of static properties of certain parse tree
// nodes and symtab entries representing source constructs. It is somewhat
// inspired on the treatment of static properties described in
//
//
//   An Optimized Translation Process and Its Application to ALGOL 68
//   P. Branquart et al.
//
//
// However, the compilation system described in Branquart et al translates
// constructs to an IR which is considerably lower in abstraction compared to
// GENERIC, and therefore our management of static properties is different.
// The underlying ideas, however, are very similar.
//
// <h2>Porting notes</h2>
//
// - ORIGIN_T * is Origin, NO_ORIGIN is null;
// ACCESS_T is Access.
// - ORIGIN (p) is p.origin, ACCESS (p) is
// p.access; KINDO (p), BNO (p), DEREFO (p),
// GENO (p) are p.origin.kindo, p.origin.bno,
// p.origin.derefo, p.origin.geno (likewise for tags).
// - diago (C: location_t from a68_get_node_location)
// is a Location from Location::of(Node).
//
namespace Sprops {

// a68_sprops: entry point for the sprops parser pass.
void sprops(A68 &a68, Node *p);

}  // namespace Sprops

}  // namespace a68c
