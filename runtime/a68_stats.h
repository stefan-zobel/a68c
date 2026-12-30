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
