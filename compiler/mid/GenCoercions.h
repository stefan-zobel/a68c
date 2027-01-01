// a68j JVM backend: coercions (reference: a68-low-coercions.cc).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

// Coercions inserted by the coercion inserter (stage 2).
namespace GenCoercions {

// Whether the UNITING P makes the parts of a straightened item: the
// union is one of the items of print, printf, read or readf
// (A68#itemUnions), and its value is not of a mode of it
// (MoidsMisc#straightens, -fgenie, -fformats).
bool isSpread(Gen *g, Node *p);
// Add to OUT the UNITINGs that make the parts of a straightened item
// (isSpread) and can yield the value of the item U: U itself, or
// units of the clause that it is, as in print ((b | point | 0)).
void spreads(Gen *g, Node *u, const List<Node *> &out);
// Whether the item U can be a straightened one, see spreads.
bool canSpread(Gen *g, Node *u);

}  // namespace GenCoercions

}  // namespace a68c
