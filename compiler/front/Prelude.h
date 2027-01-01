// C++ port of a68j's Prelude.java, itself a port of ga68's
// a68-parser-prelude.cc: standard prelude definitions.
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

// Standard prelude definitions (a68-parser-prelude.cc): enters the standard
// modes, identifiers, priorities and operators in the standard environ.
//
// <h2>Porting notes</h2>
//
// - The lowerer arguments (a68_lower_*) of a68_idf and
// a68_op and the LOWERER_T parameter of
// add_a68_standenv are GCC-specific and omitted. Every entry is kept,
// in the original order, since the order in which tags are inserted into the
// standard environ matters.
// - The variadic a68_proc takes Java varargs; the terminating
// NO_MOID is omitted.
// - &TOP_MOID (&A68_JOB) is passed as
// Ref.of(() -> a68.job.topMoid, v -> a68.job.topMoid = v), a mode
// slot &M_X as Ref.of(() -> a68.modes.X, v -> a68.modes.X = v).
//
namespace Prelude {

// a68_make_standard_environ
void makeStandardEnviron(A68 &a68);

}  // namespace Prelude

}  // namespace a68c
