// a68j JVM backend: capture analysis (docs/BACKEND.md section 3).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

// Finds the routine texts, the routine that owns each symbol table, and the
// identifiers that are used in a routine other than the one declaring them.
// Those are stored in the declaring routine's frame.
namespace Capture {

struct Use {
  Tag *tag;
  Routine *in;
};

void analyse(Gen *g, Node *top, Routine *program);
bool hasLabels(Node *p);

}  // namespace Capture

}  // namespace a68c
