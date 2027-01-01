// C++ port of a68j's TopDown.java, itself a port of ga68's
// a68-parser-top-down.cc: top-down parser for control structure.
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

// Top-down parser for control structure (a68-parser-top-down.cc).
//
// <h2>Porting notes</h2>
//
// - longjmp (A68_PARSER (top_down_crash_exit), 1) throws
// CrashExit, caught in topDownParser where C calls
// setjmp.
// - Integer parameters holding attributes (clause,
// expected of top_down_diagnose) are Attributes; C's 0 is
// Attribute::STOP.
// - The function-static buffer of a68_phrase_to_text and the
// scratch buffer A68 (edit_line) (not a field of A68) are
// local buffers; both are overwritten before use in C.
//
namespace TopDown {

// longjmp (A68_PARSER (top_down_crash_exit), 1).
struct CrashExit : std::exception {
  CrashExit() {}
};

// Substitute brackets.
//
// Traditional ALGOL 68 syntax allows ( .. ) to replace [ .. ] in bounds
// and slices. This top-down pass substitutes [ .. ] occurrences into ( .. ).
void substituteBrackets(A68 &a68, Node *p);
// Intelligible diagnostic from syntax tree branch. W may be null (NO_VAR).
String phraseToText(A68 &a68, Node *p, Ref<Node *> w);
// Make branches of phrases for the bottom-up parser.
void topDownParser(A68 &a68, Node *p);

}  // namespace TopDown

}  // namespace a68c
