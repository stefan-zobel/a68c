// Java port of the driver function a68_parser in ga68's a68-parser.cc
// (the syntax-analysis part, stage 1 of the port).
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// The parser driver (a68_parser). Stage 1 of the port runs the phases up to
// and including the victal checker, i.e. the end of syntax analysis.
namespace ParserDriver {

// Parse FILENAME up to the end of syntax analysis. Returns true if the
// point after the victal checker was reached (where the C version with the
// a68j patch dumps the syntax tree), false if an earlier phase reported
// errors.
bool parseSyntax(A68 &a68, String filename);
// The complete a68_parser: syntax analysis (parseSyntax) followed
// by the semantic passes (symbol tables, modes, mode checker, coercions,
// application checker, scope checker, serial DSA, static properties).
void parse(A68 &a68, String filename);

}  // namespace ParserDriver

}  // namespace a68c
