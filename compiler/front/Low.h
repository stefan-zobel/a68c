// Port of a68_demangle_symbol from a68-low.cc (the rest of a68-low.cc is GCC
// GENERIC lowering and is not part of the parser port).
// Original: Copyright (C) 2025 Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// Partial port of a68-low.cc: symbol mangling and demangling.
namespace Low {

// File-static state: the counter of numbered symbols.
struct State {
  int cnt = 0;
};

// a68_get_mangled_identifier.
String getMangledIdentifier(A68 &a68, String name, String mname, bool internal, bool numbered);
// a68_get_mangled_indicant.
String getMangledIndicant(A68 &a68, String name, String mname, bool internal, bool numbered);
// a68_demangle_symbol with the default is_operator = false.
String demangleSymbol(A68 &a68, String mname, String symbol);
// a68_demangle_symbol: Demangle a given SYMBOL.
//
// This function does the reverse operation than
// get_mangled_identifier_or_indicant.
String demangleSymbol(A68 &a68, String mname, String symbol, bool isOperator);

}  // namespace Low

}  // namespace a68c
