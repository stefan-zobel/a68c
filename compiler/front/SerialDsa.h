// C++ port of a68j's SerialDsa.java, itself a port of ga68's
// a68-parser-serial-dsa.cc: check dynamic stack usage in serial clauses.
// Original: Copyright (C) 2025 Jose E. Marchesi.
// Written by Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// This file implements a phase that determines what serial clauses contain
// phrases whose elaboration may involve dynamic stack allocation. It
// annotates the SERIAL_CLAUSE parse nodes by setting the DYNAMIC_STACK_ALLOCS
// flag (Node::dynamicStackAllocs).
//
// Porting notes: the bool *dsa out-parameter is a
// boolean[1]. The debugging traces (compiled only with
// SERIAL_DSA_DEBUG defined, which it is not) are omitted.
namespace SerialDsa {

// a68_serial_dsa.
void serialDsa(A68 &a68, Node *p);

}  // namespace SerialDsa

}  // namespace a68c
