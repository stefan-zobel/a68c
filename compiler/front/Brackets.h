// C++ port of a68j's Brackets.java, itself a port of ga68's
// a68-parser-brackets.cc: recursive-descent parenthesis checker.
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

// Recursive-descent parenthesis checker (a68-parser-brackets.cc).
//
// After this checker, we know that at least brackets are matched. This
// stabilises later parser phases.
//
// Note that this checker operates on a linear list of nodes.
//
// Error diagnostics are placed near offending lines.
//
// <h2>Porting notes</h2>
//
// - longjmp (A68_PARSER (top_down_crash_exit), 1) throws
// CrashExit, caught in checkParenthesis where C calls
// setjmp.
// - A C character buffer that is appended to is a StringBuilder;
// A68 (edit_line) (not a field of A68) is a local buffer, which
// is equivalent since it is cleared before use.
//
namespace Brackets {

// longjmp (A68_PARSER (top_down_crash_exit), 1).
struct CrashExit : std::exception {
  CrashExit() {}
};

// Driver for globally diagnosing non-matching tokens.
void checkParenthesis(A68 &a68, Node *top);

}  // namespace Brackets

}  // namespace a68c
