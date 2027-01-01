// C++ port of a68j's MoidsCheck.java, itself a port of ga68's
// a68-parser-moids-check.cc: mode checker routines.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC and
// fixes by Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// Mode checker routines (a68-parser-moids-check.cc).
//
// ALGOL 68 contexts are SOFT, WEAK, MEEK, FIRM and STRONG.
// These contexts are increasing in strength:
//
//
//   SOFT: Deproceduring
//
//   WEAK: Dereferencing to REF [] or REF STRUCT
//
//   MEEK: Deproceduring and dereferencing
//
//   FIRM: MEEK followed by uniting
//
//   STRONG: FIRM followed by rowing, widening or voiding
//
//
// Furthermore you will see in this file next switches:
//
//
//   (1) FORCE_DEFLEXING allows assignment compatibility between FLEX and non FLEX
//   rows. This can only be the case when there is no danger of altering bounds of a
//   non FLEX row.
//
//   (2) ALIAS_DEFLEXING prohibits aliasing a FLEX row to a non FLEX row (vice versa
//   is no problem) so that one cannot alter the bounds of a non FLEX row by
//   aliasing it to a FLEX row. This is particularly the case when passing names as
//   parameters to procedures:
//
//      PROC x = (REF STRING s) VOID: ..., PROC y = (REF [] CHAR c) VOID: ...;
//
//      x (LOC STRING);    # OK #
//
//      x (LOC [10] CHAR); # Not OK, suppose x changes bounds of s! #
//
//      y (LOC STRING);    # OK #
//
//      y (LOC [10] CHAR); # OK #
//
//   (3) SAFE_DEFLEXING sets FLEX row apart from non FLEX row. This holds for names,
//   not for values, so common things are not rejected, for instance
//
//      STRING x = read string;
//
//      [] CHAR y = read string
//
//   (4) NO_DEFLEXING sets FLEX row apart from non FLEX row.
//
//
// In the RR grammar:
//
//
//    SORT: strong; firm; weak; meek; soft.
//    SORT MOID serial clause;
//      strong void unit, go on token, SORT MOID serial clause;
//      declaration, go on token, SORT MOID serial clause;
//      SORT MOID unit
//
//
// And it is the SORT MOID sequence of metanotions, which shall evaluate the
// same in the complete rule, that control the balancing! o_O
//
// Also, it denotes how the SORT MOID of the serial clause gets "passed" to the
// last unit in the serial clause.  Other units have SOID `strong void'.
//
// It is used to pass down the required mode on whatever context.  Like,
// PARTICULAR_PROGRAM evaluates in strong context and requires VOID.
//
// The ATTRIBUTE in the soid is used to pass down the kind of construct that
// introduces the context+required mode.  This is used in
// a68_determine_unique_mode in order to know whether balancing shall be
// performed or not.
//
// <h2>Porting notes</h2>
//
// - SOID_T locals become fresh Soid objects; SOID_T **
// soid lists are Ref<Soid>, PACK_T ** are
// Ref<Pack>, int * counters are int[1].
// - An attribute argument 0 (no attribute) is Attribute::STOP,
// whose ordinal is 0.
// - The macros IS_FLEX, IS_ROW, IS_REF,
// IS_FLEXETY_ROW and A68_IF_MODE_IS_WELL are private helpers.
// - mode_check_specified_unit_list and mode_check_collateral
// are not static in C (although not declared in a68.h); they are public here.
//
// Quirks of the original are preserved on purpose and marked with "Sic".
namespace MoidsCheck {

// Driver for mode checker (a68_mode_checker).
void modeChecker(A68 &a68, Node *p);
// Mode check specified unit list (mode_check_specified_unit_list).
// Not static in C.
void modeCheckSpecifiedUnitList(A68 &a68, Ref<Soid *> r, Node *p, Soid *x, Moid *u);
// Mode check collateral (mode_check_collateral).
// Not static in C.
void modeCheckCollateral(A68 &a68, Node *p, Soid *x, Soid *y);
// a68j: -fformats. The identifier NAME of the module Genie_Formats as
// revealed in the range of TABLE, or null; a declaration of the program
// with the same name does not hide it. The back end calls gfmt and gfmtd
// through these tags.
Tag *genieFormatsTag(Table *table, String name);
// Whether the formal hole P names something in Java (a68j, -fnest-java) or
// in the runtime, which the JVM back end has in Java too.
bool isJavaHole(Node *p);
// Whether the formal hole P names a function of the runtime (nest Runtime).
bool isRuntimeHole(Node *p);

}  // namespace MoidsCheck

}  // namespace a68c
