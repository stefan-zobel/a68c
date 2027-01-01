// C++ port of a68j's Keywords.java, itself a port of ga68's
// a68-parser-keywords.cc.
//
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>

#include "front/Types.h"

namespace a68c {

// Keyword and token tables.
//
// Both are unbalanced binary search trees, exactly as in C.  The order of
// insertion matters: when the same text is inserted twice (for example "{"),
// findKeyword returns the entry inserted first, as in the original.
namespace Keywords {

// a68_strop_keyword: apply stropping to a keyword (given in upper case) and
// return its written form.
String stropKeyword(A68 &a68, const String &keyword);
// a68_add_token: intern T in the token tree and return its node.
Token *addToken(A68 &a68, const String &t);
// a68_find_keyword: find a keyword from its text.
Keyword *findKeyword(A68 &a68, const String &t);
// a68_find_keyword_from_attribute.
Keyword *findKeywordFromAttribute(Keyword *p, Attribute a);
// a68_set_up_tables: make tables of keywords and non-terminals.
void setUpTables(A68 &a68);

}  // namespace Keywords

}  // namespace a68c
