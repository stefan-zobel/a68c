// C++ port of a68j's MoidsDiagnostics.java, itself a port of ga68's
// a68-moids-diagnostics.cc: MOID diagnostics routines.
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

// MOID diagnostics routines (a68-moids-diagnostics.cc).
//
// <h2>Porting notes</h2>
//
// - The function-static BUFFER txt of a68_mode_error_text is
// per-compilation state (State). Its C semantics (writes through
// snprintf with a size limit, writes at the start of the buffer that
// discard what was there) are reproduced by snprintf.
// - The snprintf format strings are kept verbatim and rendered with
// String::format, which treats %% and %s like C.
// The resulting text contains %< and %> and is used as
// (part of) a diagnostic format string, as in C.
// - Sorts (int context, int c) and attributes
// (int att, int u) are Attributes; deflexing stays
// int (MoidsMisc::NO_DEFLEXING ...).
//
namespace MoidsDiagnostics {

// Per-compilation state: the static buffer of a68_mode_error_text.
struct State {
  // static BUFFER txt;
  StringBuilder txt;
};

// Give accurate error message (a68_mode_error_text).
String modeErrorText(A68 &a68, Node *n, Moid *p, Moid *q, Attribute context, int deflex, int depth);
// Cannot coerce error (a68_cannot_coerce).
void cannotCoerce(A68 &a68, Node *p, Moid *from, Moid *to, Attribute context, int deflex, Attribute att);
// Give a warning when a value is silently discarded (a68_warn_for_voiding).
void warnForVoiding(A68 &a68, Node *p, Soid *x, Soid *y, Attribute c);
// Warn for things that are likely unintended (a68_semantic_pitfall).
void semanticPitfall(A68 &a68, Node *p, Moid *m, Attribute c, Attribute u);

}  // namespace MoidsDiagnostics

}  // namespace a68c
