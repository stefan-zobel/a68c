// a68j JVM backend: units (reference: a68-low-units.cc).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include <cstdlib>
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

// Units. Each leaves a value of JType.of(p.type) on the stack.
namespace GenUnits {

// Whether the unit P yields a value that needs no copy when it is bound
// to an identity or a parameter: the value of an identity or parameter
// of a row, structure or union mode (Gen#valueConsts), or a slice or
// field of one. No name refers to such a value and nothing changes it,
// and the identity or parameter it goes to cannot change it either, so
// sharing it cannot be observed.
bool ownedValue(Gen *g, Node *p);
// Whether the unit P yields a new value that nothing else refers to: a
// display (GenRows#collateral makes a new row or structure of copies
// of the values of its units, or of new values) or a string denotation
// (Row#ofString). Wherever such a value goes it needs no copy:
// Rt.copyValue would make a second new value and drop the first. This
// saves 6 bytes of code for each string or row in a display
// (docs/optimizations.md, section 12) and the time of the copy.
bool freshValue(Node *p);
// The innermost node below wrappers (UNIT, TERTIARY, SECONDARY, PRIMARY, ENCLOSED_CLAUSE...).
Node *strip(Node *p);
// collect_call_arguments: the UNITs below P.
void collectArguments(Node *p, const List<Node *> &args);
// The value of the denotation P (see denotation) in the
// representation of its mode: an Integer (INT, CHAR, BITS and the
// shorter modes), Long, Float, Double or Boolean, a String for a
// STRING or [] CHAR (Row#ofString makes the row of it), or null for
// EMPTY. Also used for the constants of a display (Tables).
Value denotationValue(Gen *g, Node *p);
// a68_string_process_breaks: expand the string breaks 'n 't 'r 'f '' and
// '(u..., U...), then decode the result as UTF-8 like ga68 does
// (a68_u8_to_u32): the source text is read byte by byte (ISO 8859-1), so a
// non-ASCII character of the source is a sequence of UTF-8 bytes here,
// and a character point break is appended in UTF-8.
List<int> processBreaks(String str);
// The arguments of a call in their order: the UNIT of each argument, or
// null for an empty argument (a TRIMMER without a unit, as the front end
// leaves it in a partial parametrization).
void collectArgumentSlots(Node *p, const List<Node *> &slots);
// The parameters of the routine text RT, in order.
List<Tag *> parameters(Node *rt);

}  // namespace GenUnits

}  // namespace a68c
