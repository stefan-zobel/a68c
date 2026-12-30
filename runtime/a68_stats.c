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
