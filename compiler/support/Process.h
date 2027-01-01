// Running other programs for the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "support/String.h"

namespace a68c {
namespace Process {

// Runs the program COMMAND[0], a path or a name in the search path, with the
// arguments after it, and waits for it.  It has the standard files and the
// environment of the compiler.  The result is its exit status, or -1 if it
// cannot be started or is stopped by a signal.
int run(const List<String> &command);

// Prepares the environment of the compiler so that the C compiler CC works.
void prepareFor(const String &cc);

}  // namespace Process
}  // namespace a68c
