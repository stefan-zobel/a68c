/* a68c runtime of the C back end: the object model for Whippet.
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

/* The object model of the runtime, as Whippet needs to know it.  Whippet is
   compiled together with this file. */

#ifndef A68_EMBEDDER_H
#define A68_EMBEDDER_H

#include "gc-atomics.h"
#include "gc-config.h"
#include "gc-embedder-api.h"
#include "a68_object.h"

#define GC_EMBEDDER_EPHEMERON_HEADER uintptr_t header;
#define GC_EMBEDDER_FINALIZER_HEADER uintptr_t header;

static inline size_t gc_finalizer_priority_count(void) { return 1; }

static inline int
gc_is_valid_conservative_ref_displacement(uintptr_t displacement) {
  return displacement == 0;
}

/* Only the names of C variables refer to an object outside of the heap. */
static inline int gc_extern_space_visit(struct gc_extern_space *space,
                                        struct gc_ref ref) {
  if (((a68_obj *)gc_ref_heap_object(ref))->s[0].l != A68_FOREIGN)
    GC_CRASH();
  return 0;
}
static inline void gc_extern_space_start_gc(struct gc_extern_space *space,
                                            int is_minor_gc) {}
static inline void gc_extern_space_finish_gc(struct gc_extern_space *space,
                                             int is_minor_gc) {}

static inline uintptr_t *a68_header_loc(struct gc_ref ref) {
  return &((a68_obj *)gc_ref_heap_object(ref))->header;
}

static inline size_t
gc_trace_object(struct gc_ref ref,
                void (*trace_edge)(struct gc_edge edge, struct gc_heap *heap,
                                   void *trace_data),
                struct gc_heap *heap, void *trace_data) {
  a68_obj *obj = (a68_obj *)gc_ref_heap_object(ref);
  const a68_desc *desc = a68_header_desc(obj->header);
  if (desc->elem) {
    int64_t i = 0, n;
    if (obj->header & A68_JOINED) {
      a68_row *row = (a68_row *)obj;
      /* The object may have moved. */
      if (trace_edge)
        row->elements = obj;
      i = a68_joined_offset(row->dims, desc->elem);
      n = i + row->count;
    } else {
      n = obj->s[0].l;
    }
    if (trace_edge && desc->npointers)
      for (; i < n; i++) {
        a68_slot *slot = &obj->s[1 + i];
        if (slot->p)
          trace_edge(gc_edge(&slot->p), heap, trace_data);
      }
    return a68_object_size(obj, obj->header);
  }
  if (trace_edge)
    for (uint32_t i = 0; i < desc->npointers; i++) {
      a68_slot *slot = &obj->s[desc->pointers[i]];
      if (slot->p)
        trace_edge(gc_edge(&slot->p), heap, trace_data);
    }
  return desc->size;
}

/* The roots are on the stacks, which are scanned conservatively. */
static inline void
gc_trace_mutator_roots(struct gc_mutator_roots *roots,
                       void (*trace_edge)(struct gc_edge edge,
                                          struct gc_heap *heap,
                                          void *trace_data),
                       struct gc_heap *heap, void *trace_data) {}
static inline void
gc_trace_heap_roots(struct gc_heap_roots *roots,
                    void (*trace_edge)(struct gc_edge edge,
                                       struct gc_heap *heap,
                                       void *trace_data),
                    struct gc_heap *heap, void *trace_data) {}
static inline void
gc_trace_mutator_pinned_roots(struct gc_mutator_roots *roots,
                              void (*trace_pinned)(struct gc_ref ref,
                                                   struct gc_heap *heap,
                                                   void *data),
                              void (*trace_ambiguous)(uintptr_t start,
                                                      uintptr_t end,
                                                      int possibly_interior,
                                                      struct gc_heap *heap,
                                                      void *data),
                              struct gc_heap *heap, void *data) {}
static inline void
gc_trace_heap_pinned_roots(struct gc_heap_roots *roots,
                           void (*trace_pinned)(struct gc_ref ref,
                                                struct gc_heap *heap,
                                                void *data),
                           void (*trace_ambiguous)(uintptr_t start,
                                                   uintptr_t end,
                                                   int possibly_interior,
                                                   struct gc_heap *heap,
                                                   void *data),
                           struct gc_heap *heap, void *data) {}

/* Moving objects.  The header of a moved object is its new address; its
   lowest bit is clear, unlike that of a header with a descriptor.  Zero marks
   an object that a thread is moving. */

static inline uintptr_t gc_object_forwarded_nonatomic(struct gc_ref ref) {
  uintptr_t header = *a68_header_loc(ref);
  return (header & A68_LIVE) ? 0 : header;
}

static inline void gc_object_forward_nonatomic(struct gc_ref ref,
                                               struct gc_ref new_ref) {
  *a68_header_loc(ref) = gc_ref_value(new_ref);
}

static inline enum gc_forwarding_state a68_forwarding_state(uintptr_t header) {
  if (!header)
    return GC_FORWARDING_STATE_BUSY;
  return (header & A68_LIVE) ? GC_FORWARDING_STATE_NOT_FORWARDED
                             : GC_FORWARDING_STATE_FORWARDED;
}

static inline struct gc_atomic_forward
gc_atomic_forward_begin(struct gc_ref ref) {
  uintptr_t header = gc_atomic_load(a68_header_loc(ref));
  return (struct gc_atomic_forward){ ref, header,
                                     a68_forwarding_state(header) };
}

static inline int gc_atomic_forward_retry_busy(struct gc_atomic_forward *fwd) {
  GC_ASSERT(fwd->state == GC_FORWARDING_STATE_BUSY);
  uintptr_t header = gc_atomic_load(a68_header_loc(fwd->ref));
  if (!header)
    return 0;
  fwd->data = header;
  fwd->state = a68_forwarding_state(header);
  return 1;
}

static inline void gc_atomic_forward_acquire(struct gc_atomic_forward *fwd) {
  GC_ASSERT(fwd->state == GC_FORWARDING_STATE_NOT_FORWARDED);
  if (gc_atomic_cmpxchg_strong(a68_header_loc(fwd->ref), &fwd->data, 0))
    fwd->state = GC_FORWARDING_STATE_ACQUIRED;
  else
    fwd->state = a68_forwarding_state(fwd->data);
}

static inline void gc_atomic_forward_abort(struct gc_atomic_forward *fwd) {
  GC_ASSERT(fwd->state == GC_FORWARDING_STATE_ACQUIRED);
  gc_atomic_store(a68_header_loc(fwd->ref), fwd->data);
  fwd->state = GC_FORWARDING_STATE_NOT_FORWARDED;
}

static inline size_t
gc_atomic_forward_object_size(struct gc_atomic_forward *fwd) {
  GC_ASSERT(fwd->state == GC_FORWARDING_STATE_ACQUIRED);
  return a68_object_size((a68_obj *)gc_ref_heap_object(fwd->ref),
                         fwd->data);
}

static inline void gc_atomic_forward_commit(struct gc_atomic_forward *fwd,
                                            struct gc_ref new_ref) {
  GC_ASSERT(fwd->state == GC_FORWARDING_STATE_ACQUIRED);
  *a68_header_loc(new_ref) = fwd->data;
  gc_atomic_store(a68_header_loc(fwd->ref), gc_ref_value(new_ref));
  fwd->state = GC_FORWARDING_STATE_FORWARDED;
}

static inline uintptr_t
gc_atomic_forward_address(struct gc_atomic_forward *fwd) {
  GC_ASSERT(fwd->state == GC_FORWARDING_STATE_FORWARDED);
  return fwd->data;
}

#endif
