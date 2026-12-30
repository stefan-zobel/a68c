/* a68j runtime of the C back end: the heap and its statistics.
 *
 * Copyright (C) 2026 The a68j authors
 * SPDX-License-Identifier: GPL-3.0-or-later WITH GCC-exception-3.1
 *
 * This file is part of a68j. It is licensed under the GNU General Public
 * License, version 3 or later. Under Section 7 of GPL version 3, you are
 * granted additional permissions described in the GCC Runtime Library
 * Exception, version 3.1, as published by the Free Software Foundation; see
 * the files COPYING and COPYING.RUNTIME.
 *
 * Additional permission under GNU GPL version 3 section 7: for this file, a
 * Compilation Process done with a68j, alone or with other GPL-compatible
 * software, is an Eligible Compilation Process in the sense of the GCC
 * Runtime Library Exception, version 3.1.
 */

/* Create the heap, with an event listener that counts the collections. */

#ifndef A68_STATS_H
#define A68_STATS_H

#include "gc-options.h"
#include "gc-stack-addr.h"

#ifdef __cplusplus
extern "C" {
#endif

int a68_gc_init(const struct gc_options *options, struct gc_stack_addr base,
                struct gc_heap **heap, struct gc_mutator **mut);
void a68_print_stats(void);

#ifdef __cplusplus
}
#endif

#endif
