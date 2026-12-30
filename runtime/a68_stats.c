/* a68c runtime of the C back end: the heap and its statistics.
 *
 * Copyright (C) 2026 The a68c authors
 * SPDX-License-Identifier: GPL-3.0-or-later WITH GCC-exception-3.1
 *
 * This file is part of a68c. It is licensed under the GNU General Public
 * License, version 3 or later. Under Section 7 of GPL version 3, you are
 * granted additional permissions described in the GCC Runtime Library
 * Exception, version 3.1, as published by the Free Software Foundation; see
 * the files COPYING and COPYING.RUNTIME.
 *
 * Additional permission under GNU GPL version 3 section 7: for this file, a
 * Compilation Process done with a68c, alone or with other GPL-compatible
 * software, is an Eligible Compilation Process in the sense of the GCC
 * Runtime Library Exception, version 3.1.
 */

/* The statistics of the collector (A68_GC_STATS).  The header of Whippet with
   them is for C only. */

#include <stdio.h>

#include "a68.h"
#include "a68_stats.h"
#include "gc-basic-stats.h"

static struct gc_basic_stats stats;

int a68_gc_init(const struct gc_options *options, struct gc_stack_addr base,
                struct gc_heap **heap, struct gc_mutator **mut) {
  return gc_init(options, base, heap, mut, GC_BASIC_STATS, &stats);
}

void a68_print_stats(void) {
  gc_basic_stats_finish(&stats);
  gc_basic_stats_print(&stats, stderr);
}
