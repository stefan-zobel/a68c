// The dumps of the a68c compiler: the tokens and the syntax tree of a
// program, for comparisons.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "support/String.h"

namespace a68c {

// Tokenise an Algol 68 source file and print one line per token:
//
//   file:line:column ATTRIBUTE "symbol" [pragmat=TYPE:"text"] [comment=TYPE:"text"]
//
// The arguments are [-fstropping=upper|supper] [-std=algol68] [-Idir]
// file.a68.  Returns the exit status.
int tokenDump(const List<String> &args);

}  // namespace a68c
