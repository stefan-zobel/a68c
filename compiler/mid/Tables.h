// C++ port of the parts of a68j's Tables.java that the C back end uses: the
// values of constant units.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

namespace Tables {

// The value of the unit U if it is a constant, in the representation of its
// mode as GenUnits::denotationValue gives it, else nothing: a denotation, a
// widening of a constant, or the standard monadic - or + of a constant. The
// value is the one the code for U would compute.
Value constant(Gen *g, Node *u);

// -fgenie: the value of the widening P to a LONG or DOUBLE representation
// if its operand is an INT, BITS or REAL denotation, or the standard
// monadic - or + applied to one, through further widenings: the value is
// taken from the text of the denotation at the wider length, as Algol 68
// Genie gives it (its INT and REAL have 64 bits). So `LONG INT n :=
// 3000000000` does not wrap at 32 bits and `LONG REAL r := 0.1` is the
// double nearest to 0.1, not a float widened. An INT or BITS denotation
// that does not fit into 64 bits is a compile-time error. Nothing
// otherwise. Without -fgenie no widening leads from such a denotation to a
// wider representation, so the code is the same as before.
Value widenedDenotation(Gen *g, Node *p);

}  // namespace Tables

}  // namespace a68c
