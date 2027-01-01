// C++ port of a68j's Victal.java, itself a port of ga68's
// a68-parser-victal.cc: syntax check for formal, actual and virtual declarers.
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

// Syntax check for formal, actual and virtual declarers
// (a68-parser-victal.cc).
//
// The C int x parameters hold one of the attributes
// ACTUAL_DECLARER_MARK, FORMAL_DECLARER_MARK or VIRTUAL_DECLARER_MARK and are
// therefore Attributes here; bool *z is boolean[1].
namespace Victal {

// a68_victal_checker: driver for checking VICTALITY of declarers.
void victalChecker(A68 &a68, Node *p);

}  // namespace Victal

}  // namespace a68c
