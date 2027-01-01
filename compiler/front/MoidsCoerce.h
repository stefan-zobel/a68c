// C++ port of a68j's MoidsCoerce.java, itself a port of ga68's
// a68-parser-moids-coerce.cc: mode coercion driver.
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

// Mode coercion driver (a68-parser-moids-coerce.cc): inserts the coercions
// determined by the mode checker into the syntax tree.
//
// <h2>Porting notes</h2>
//
// - SOID_T locals on the C stack are fresh Soid objects.
// - PACK_T ** parameters are Ref<Pack>.
// - The C forward declarations of coerce_unit, coerce_formula,
// coerce_operand and coerce_enclosed are not needed in Java.
//
namespace MoidsCoerce {

// Driver for coercion insertions (a68_coercion_inserter).
void coercionInserter(A68 &a68, Node *p);

}  // namespace MoidsCoerce

}  // namespace a68c
