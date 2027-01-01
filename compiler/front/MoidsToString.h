// C++ port of a68j's MoidsToString.java, itself a port of ga68's
// a68-moids-to-string.cc: pretty-print a MOID.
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

// A pretty printer for moids (a68-moids-to-string.cc).
//
// For example "PROC (REF STRUCT (REF SELF, UNION (INT, VOID))) REF SELF"
// for a procedure yielding a pointer to an object of its own mode.
//
// <h2>Porting notes</h2>
//
// - The text is built in a StringBuilder standing for a C buffer of
// BUFFER_SIZE chars, appended to with the semantics of a68_bufcat, i.e. the
// text is silently truncated to BUFFER_SIZE - 1 characters.
// - The width w is a C size_t. It can wrap around below
// zero, after which every width test succeeds. To reproduce this it is kept
// in a long (64 bits, like size_t on the reference platform) and
// compared unsigned; see ge.
// - The C version returns one of MAX_MTS static buffers used round-robin;
// the Java version returns an immutable copy of the text, so the reuse of the
// buffers is not observable.
//
namespace MoidsToString {

// File-static variables of a68-moids-to-string.cc.
struct State {
  // static int mts_buff_ptr in a68_moid_to_string.
  int mtsBuffPtr = 0;
};

// Pretty-formatted mode N; W is a measure of width (a68_moid_to_string),
// with the default indicant_value = false.
String moidToString(A68 &a68, Moid *n, int w, Node *idf);
// Pretty-formatted mode N; W is a measure of width (a68_moid_to_string).
String moidToString(A68 &a68, Moid *n, int w, Node *idf, bool indicantValue);

}  // namespace MoidsToString

}  // namespace a68c
