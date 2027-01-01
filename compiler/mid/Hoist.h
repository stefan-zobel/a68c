// C++ port of the analysis of a68j's Hoist.java: the rows whose descriptors
// a loop can read once.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

namespace Hoist {

// The row variables of the program P whose names never escape: a variable
// of a one-dimensional row mode with elements of a primitive mode that is
// only subscripted, dereferenced or assigned to, and that no inner routine
// uses.
Set<Tag *> analyse(Gen *g, Node *p);

// The rows that the loop clause LOOP subscripts and cannot change, declared
// outside the loop.  The environment variable A68J_HOIST_ROWS=off gives
// none (for measurements).
List<Tag *> unchanged(Gen *g, Node *loop);

}  // namespace Hoist

}  // namespace a68c
