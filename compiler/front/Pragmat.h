// C++ port of a68j's Pragmat.java, itself a port of ga68's
// a68-parser-pragmat.cc: handling of compiler pragmats.
// Original: Copyright (C) 2025 Jose E. Marchesi.
// Written by Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// Handling of compiler pragmats (a68-parser-pragmat.cc).
//
// <h2>Porting notes</h2>
//
// - A C const char * pointing into the pragmat text
// NPRAGMAT (p) is represented by an int index into that
// string; a NULL pointer result is represented by -1. Reading past the
// end of the string yields '\0', as reading the terminator in C.
// - parse_string_denotation gets the string its pointer points into
// as an additional parameter.
//
namespace Pragmat {

// Parse a string denotation and return its value in an allocated buffer in
// *STR. It is up to the caller to dispose of the allocated memory.
//
// This function returns a pointer to the character following the string
// denotation in P, or P in case of parse error.
//
// In case of parse error *STR is also set to NULL.
//
// Here: P is an index into TEXT.
int parseStringDenotation(A68 &a68, String text, int p, Ref<String> str);
// PR access MODULE in "filename" PR
//
// Here: PRAGMAT is an index into NPRAGMAT (p); returns an index into
// it, or -1 for NULL.
int handleAccessInPragmat(A68 &a68, Node *p, int pragmat, int pos);
// Parse and action on a pragmat.
void handlePragmat(A68 &a68, Node *p);
// Entry point: handle all pragmats in the given parse tree.
void handlePragmats(A68 &a68, Node *p);

}  // namespace Pragmat

}  // namespace a68c
