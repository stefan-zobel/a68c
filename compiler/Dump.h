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

// Parse an Algol 68 program up to the end of syntax analysis, or with
// SEMANTIC up to the end of the semantic analysis, and print the syntax
// tree, one node per line, indented by depth:
//
//   ATTRIBUTE "symbol" file:line:column [prio=N] [annotation=ATTR]
//
// The arguments are [-fstropping=upper|supper] [-std=algol68|gnu68]
// [-fbrackets] [-Idir] [-Ldir] [-W...] file.a68.  Returns the exit status.
int syntaxDump(const List<String> &args, bool semantic);

}  // namespace a68c
