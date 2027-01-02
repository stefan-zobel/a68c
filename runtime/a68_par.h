// a68c runtime of the C back end: units of parallel clauses, internal.
//
// Copyright (C) 2026 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later WITH GCC-exception-3.1
//
// This file is part of a68c. It is licensed under the GNU General Public
// License, version 3 or later. Under Section 7 of GPL version 3, you are
// granted additional permissions described in the GCC Runtime Library
// Exception, version 3.1, as published by the Free Software Foundation; see
// the files COPYING and COPYING.RUNTIME.
//
// Additional permission under GNU GPL version 3 section 7: for this file, a
// Compilation Process done with a68c, alone or with other GPL-compatible
// software, is an Eligible Compilation Process in the sense of the GCC
// Runtime Library Exception, version 3.1.

#ifndef A68_PAR_H
#define A68_PAR_H

#include "a68.h"

// The mutator of the current thread, or null if the program did not start it.
extern thread_local constinit a68_mut *a68_this_mutator;
// Close the callbacks of the current thread that were opened after CATCH was
// entered, or all of them if it is null: a jump leaves them.
void a68_leave_callbacks(const a68_catch *target);
// Whether the current thread is that of a unit.
bool a68_in_unit();
// Jump to a label outside the parallel clause of the current unit.
[[noreturn]] void a68_jump_out_of_unit(a68_obj *frame, int clause, int label);
// End the program, because a thread cannot be started.
[[noreturn]] void a68_no_threads();

#endif
