// a68j JVM backend: variables kept in JVM locals (docs/BACKEND.md section 3).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include <cstdio>
#include <cstdlib>
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

// Direct variables: a LOC variable of a primitive mode (INT, REAL, BOOL,
// CHAR, BITS, ...) whose name is never used as a value is kept unboxed in a
// JVM local instead of a Cell. Its name is "not used as a
// value" when every applied occurrence of the identifier is
//
// - dereferenced (DEREFERENCING of the identifier),
// - the destination of a voided assignation x := e, or
// - the left operand of a standard assigning operator (x +:= e,
//     ...) that is voided or dereferenced (its new value used, as in
//     a[i +:= 1]),
//
// and the variable is not captured by an inner routine (it has no frame
// slot). The code generator then compiles exactly these patterns to
// loads and stores of the local.
namespace Direct {

// Find the direct variables of the program P (after Capture::analyse).
Set<Tag *> analyse(Gen *g, Node *p);
// The same; POINTERS: also the variables that hold names and procedures.
Set<Tag *> analyse(Gen *g, Node *p, bool pointers);
// The operator of FORMULA (without ":=", e.g. "+") if it is a standard
// assigning operator REF M op M, otherwise null.
String assigningOperator(Gen *g, Node *formula);
// The direct variable denoted by P (an identifier, possibly wrapped), or null.
Tag *of(Gen *g, Node *p);

}  // namespace Direct

}  // namespace a68c
