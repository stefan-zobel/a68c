// a68c runtime of the C back end: start, errors, structures and output.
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

// The runtime of compiled Algol 68 programs.

#include "a68.h"

#include "a68_io.h"
#include "a68_par.h"
#include "a68_stats.h"
#include "a68_threads.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace {

// The statuses with which a shell reports the signals of a native program:
// they are the same on all systems.
constexpr int kAborted = 128 + 6;        // SIGABRT
constexpr int kDivisionError = 128 + 8;  // SIGFPE
constexpr int kSegmentFault = 128 + 11;  // SIGSEGV

// Standard output is written through this buffer rather than stdio, so that
// it can also be flushed after a stack overflow.
char out_buffer[1 << 16];
size_t out_used = 0;
Lock out_lock;

Lock random_lock;

// Guards the entries of all callbacks.
Lock callback_lock;
// The open ones of this thread, the innermost first.
thread_local constinit a68_callback *callbacks = nullptr;

bool print_stats = false;

void write_buffer() {
  a68_write_all(1, out_buffer, out_used);
  out_used = 0;
}

// Only one thread ends the program: another one that gets here waits for the
// end of the process.
void claim_end() {
  static void *owner = nullptr;
  static thread_local char self;
  void *other = nullptr;
  // std::atomic would need the C++ library in builds with assertions.
  if (!__atomic_compare_exchange_n(&owner, &other, static_cast<void *>(&self),
                                   false, __ATOMIC_ACQ_REL,
                                   __ATOMIC_ACQUIRE) &&
      other != &self)
    for (;;)
      a68_sleep(1000);
}

[[noreturn]] void end(int status) {
  claim_end();
  // After a stack overflow this thread itself may hold the lock.
  for (int i = 0; a68_threads_run && !out_lock.try_lock() && i < 1000; i++)
    a68_sleep(1);
  write_buffer();
  std::fflush(stderr);
  std::_Exit(status);
}

void *out_of_memory(gc_heap *, size_t) {
  claim_end();
  a68_flush_output();
  std::fputs("Virtual memory exhausted\n", stderr);
  end(kAborted);
}

void *run(struct gc_stack_addr base, void *) {
  gc_options *options = gc_allocate_options();
  gc_options_set_int(options, GC_OPTION_HEAP_SIZE_POLICY,
                     GC_HEAP_SIZE_GROWABLE);
  gc_options_set_size(options, GC_OPTION_HEAP_SIZE, size_t{16} << 20);
  // For example A68_GC=heap-size-policy=fixed,heap-size=8000000
  const char *settings = std::getenv("A68_GC");
  if (settings && *settings &&
      !gc_options_parse_and_set_many(options, settings)) {
    std::fprintf(stderr, "invalid settings in A68_GC: %s\n", settings);
    std::_Exit(2);
  }
  print_stats = std::getenv("A68_GC_STATS") != nullptr;

  gc_heap *heap;
  a68_mut *mut;
  if (!a68_gc_init(options, base, &heap, &mut)) {
    std::fputs("cannot create the heap\n", stderr);
    std::_Exit(2);
  }
  gc_heap_set_allocation_failure_handler(heap, out_of_memory);
#if GC_GENERATIONAL
  a68_small_objects = gc_small_object_reservation_low_address(heap);
  a68_small_objects_size =
      gc_small_object_reservation_high_address(heap) - a68_small_objects;
#endif
  a68_stop_flag = gc_safepoint_flag_loc(mut);
  a68_this_mutator = mut;
  a68_program(mut);
  a68_exit(0);
}

void run_program(void *) { gc_call_with_stack_addr(run, nullptr); }

constexpr uint16_t kFirstSlot[] = {0};
constexpr uint16_t kSecondSlot[] = {1};

}  // namespace

const char A68_COLLECTOR_NAME = 0;

#if GC_GENERATIONAL
uintptr_t a68_small_objects, a68_small_objects_size;

void a68_barrier(a68_mut *mut, a68_obj *obj, a68_slot *slot, void *value) {
  gc_write_barrier(mut, gc_ref_from_heap_object(obj),
                   a68_object_size(obj, obj->header), gc_edge(&slot->p),
                   gc_ref_from_heap_object(value));
}
#endif

thread_local constinit a68_mut *a68_this_mutator = nullptr;

void a68_leave_callbacks(const a68_catch *target) {
  while (callbacks) {
    if (target) {
      const a68_catch *c = callbacks->catches;
      while (c && c != target)
        c = c->up;
      if (!c)
        return;  // it was opened before the clause was entered
    }
    a68_close_callback(callbacks);
  }
}

bool a68_write_all(int fd, const char *data, size_t length) {
  while (length > 0) {
#ifdef _WIN32
    size_t part = length < (1u << 30) ? length : (1u << 30);
    auto n = _write(fd, data, static_cast<unsigned>(part));
#else
    auto n = write(fd, data, length);
    if (n < 0 && errno == EINTR)
      continue;
#endif
    if (n <= 0)
      return false;
    data += n;
    length -= static_cast<size_t>(n);
  }
  return true;
}

void a68_flush_output() {
  Guard guard(out_lock);
  write_buffer();
}

void a68_write_output(const char *data, size_t length) {
  Guard guard(out_lock);
  if (length > sizeof out_buffer - out_used) {
    write_buffer();
    if (length > sizeof out_buffer) {
      a68_write_all(1, data, length);
      return;
    }
  }
  memcpy(out_buffer + out_used, data, length);
  out_used += length;
}

void a68_stack_overflow() { end(kSegmentFault); }

void a68_no_threads() {
  claim_end();
  a68_flush_output();
  std::fputs("cannot start the threads of a parallel clause\n", stderr);
  end(kAborted);
}

extern "C" {

const a68_desc a68_plain_cell = {A68_SIZE(1), 1, 0, 0, 0,
                                 nullptr, nullptr, nullptr, 0};
const a68_desc a68_pointer_cell = {A68_SIZE(1), 1, 1, 0, 0,
                                   kFirstSlot, nullptr, nullptr};
const a68_desc a68_parts = {A68_SIZE(1), 1, 1, 0, 0,
                            kFirstSlot, nullptr, nullptr};
const a68_desc a68_stack_cell = {A68_SIZE(1), 1, 0, 0, 0,
                                 nullptr, nullptr, nullptr};
const a68_desc a68_field_name = {A68_SIZE(2), 2, 1, 0, 0,
                                 kFirstSlot, nullptr, nullptr};
const a68_desc a68_elem_name = {A68_SIZE(2), 2, 1, 0, 0,
                                kFirstSlot, nullptr, nullptr};
const a68_desc a68_no_value = {A68_SIZE(1), 1, 0, 0, 0,
                               nullptr, nullptr, nullptr, 0, -1};
const a68_desc a68_ints = {0, 0, 0, 0, 0, nullptr, nullptr, nullptr, 4};
const a68_desc a68_longs = {0, 0, 0, 0, 0, nullptr, nullptr, nullptr, 8};
const a68_desc a68_pointers = {0, 0, 1, 0, 0, nullptr, nullptr, nullptr, 8};
constexpr a68_part kStringPart[] = {{0, A68_ROW, 1, &a68_ints}};
const a68_desc a68_strings = {0, 0, 1, 1, 0, nullptr, kStringPart, nullptr, 8};
// Slot 0 is the address of a function.
const a68_desc a68_proc_desc = {A68_SIZE(2), 2, 1, 0, 0,
                                kSecondSlot, nullptr, nullptr};

int *a68_stop_flag;
__thread a68_catch *a68_catches;

// ---------------------------------------------------------------------------
// Errors and the end of the program.
// ---------------------------------------------------------------------------

void a68_jump(a68_obj *frame, int clause, int label) {
  a68_catch *c = a68_catches;
  while (c && (c->frame != frame || c->clause != clause))
    c = c->up;
  if (!c && a68_in_unit())
    a68_jump_out_of_unit(frame, clause, label);
  if (!c) {
    claim_end();
    a68_flush_output();
    std::fputs("jump to a label of a clause that has been left\n", stderr);
    end(kAborted);
  }
  a68_leave_callbacks(c);
  a68_catches = c;
#ifdef _WIN32
  longjmp(c->state, label);
#else
  _longjmp(c->state, label);
#endif
}

static int32_t next_random() {
  // The generator of degree 31 and separation 3, with the seed 1.
  static uint32_t state[31];
  static int next = -1;
  if (next < 0) {
    state[0] = 1;
    for (int i = 1; i < 31; i++)
      state[i] = static_cast<uint32_t>(uint64_t{16807} * state[i - 1] %
                                       2147483647);
    // The first values depend too much on the seed.
    next = 3;
    for (int i = 0; i < 310; i++)
      next_random();
  }
  uint32_t value = state[next] += state[(next + 28) % 31];
  next = (next + 1) % 31;
  return static_cast<int32_t>(value >> 1);
}

int32_t a68_rand(void) {
  Guard guard(random_lock);
  return next_random();
}

double a68_cx_abs(a68_cx z) { return sqrt(z.re * z.re + z.im * z.im); }

double a68_cx_arg(a68_cx z) {
  constexpr double kHalfPi = 3.14159265358979323846 / 2;
  auto sign = [](double x) { return x > 0 ? 1.0 : x < 0 ? -1.0 : 0.0; };
  if (z.re == 0 && z.im == 0)
    return 0;
  if (fabs(z.re) > fabs(z.im))
    return atan(z.im / z.re) +
           kHalfPi * (z.im < 0 ? sign(z.re) - 1 : 1 - sign(z.re));
  return -atan(z.re / z.im) + kHalfPi * sign(z.im);
}

void a68_stop(a68_mut *, a68_obj *) { a68_exit(0); }

void a68_exit(int status) {
  claim_end();
  a68_flush_output();
  if (print_stats)
    a68_print_stats();
  end(status);
}

void a68_error(const char *file, int line, const char *text) {
  claim_end();
  a68_flush_output();
  std::fprintf(stderr, "%s:%d: runtime error: %s\n", file, line, text);
  end(kAborted);
}

void a68_nil(const char *file, int line) {
  a68_error(file, line, "attempt to dereference NIL");
}

void a68_assert_failure(const char *file, int line) {
  a68_error(file, line, "ASSERT failure");
}

void a68_bad_char(int32_t c, const char *file, int line) {
  char text[64];
  std::snprintf(text, sizeof text,
                c < 0 ? "%d is not a valid character point"
                      : "U+%x is not a valid character point",
                static_cast<unsigned>(c));
  a68_error(file, line, text);
}

void a68_bad_elem(int32_t i, const char *file, int line) {
  char text[64];
  std::snprintf(text, sizeof text, "bound %d out of range in ELEM",
                static_cast<int>(i));
  a68_error(file, line, text);
}

void a68_division_error() { end(kDivisionError); }

void a68_no_procedure() { end(kSegmentFault); }

// ---------------------------------------------------------------------------
// Procedures that C functions call.
// ---------------------------------------------------------------------------

void *a68_open_callback(a68_callback *callback, a68_callbacks *set,
                        a68_obj *proc, const char *file, int line) {
  int entry;
  {
    Guard guard(callback_lock);
    // The entry that was free for the longest time, more or less: a call
    // that comes too late then often finds that it has no procedure.
    int tried = 0;
    entry = set->next;
    while (set->active[entry] && ++tried < A68_ENTRIES)
      entry = (entry + 1) % A68_ENTRIES;
    if (tried == A68_ENTRIES)
      entry = -1;
    else {
      set->active[entry] = callback;
      set->next = (entry + 1) % A68_ENTRIES;
    }
  }
  if (entry < 0)
    a68_error(file, line, "too many procedures for C functions at a time");
  *callback = {proc, set, entry, a68_catches, callbacks, file, line};
  callbacks = callback;
  return set->entries[entry];
}

void a68_close_callback(a68_callback *callback) {
  // The C code may have left inner ones with longjmp.
  a68_callback *c;
  do {
    c = callbacks;
    Guard guard(callback_lock);
    c->set->active[c->entry] = nullptr;
    callbacks = c->up;
  } while (c != callback);
  a68_catches = callback->catches;
}

a68_obj *a68_called_back(a68_callbacks *set, int i, a68_mut **mut) {
  const a68_callback *callback = set->active[i];
  if (!callback) {
    claim_end();
    a68_flush_output();
    std::fputs("runtime error: C code called a procedure after the function "
               "that got it had returned\n", stderr);
    end(kAborted);
  }
  *mut = a68_this_mutator;
  if (!*mut)
    a68_error(callback->file, callback->line,
              "C code called a procedure in a thread of its own");
  return a68_callee(callback->proc);
}

// ---------------------------------------------------------------------------
// Structures.
// ---------------------------------------------------------------------------

a68_obj *a68_skip_struct(a68_mut *mut, const a68_desc *desc) {
  a68_obj *obj = a68_new(mut, desc);
  for (uint32_t i = 0; i < desc->nchars; i++)
    obj->s[desc->chars[i]].i = ' ';
  for (uint32_t i = 0; i < desc->nparts; i++) {
    const a68_part &part = desc->parts[i];
    a68_store(mut, obj, &obj->s[part.slot],
              part.kind == A68_ROW ? a68_empty_row(mut, part.desc, part.dims)
                                   : a68_skip_struct(mut, part.desc));
  }
  return obj;
}

a68_obj *a68_zero_struct(a68_mut *mut, const a68_desc *desc) {
  a68_obj *obj = a68_new(mut, desc);
  for (uint32_t i = 0; i < desc->nparts; i++) {
    const a68_part &part = desc->parts[i];
    a68_store(mut, obj, &obj->s[part.slot], a68_zero_struct(mut, part.desc));
  }
  return obj;
}

a68_obj *a68_copy_struct(a68_mut *mut, const a68_obj *from) {
  const a68_desc *desc = a68_desc_of(from);
  a68_obj *obj = a68_new(mut, desc);
  std::memcpy(obj->s, from->s, desc->nslots * sizeof(a68_slot));
  for (uint32_t i = 0; i < desc->nparts; i++) {
    const a68_part &part = desc->parts[i];
    a68_slot *slot = &obj->s[part.slot];
    auto value = static_cast<a68_obj *>(slot->p);
    a68_store(mut, obj, slot,
              part.kind == A68_ROW     ? a68_copy_row(mut, value, part.desc)
              : part.kind == A68_UNION ? a68_copy_union(mut, value)
                                       : a68_copy_struct(mut, value));
  }
  return obj;
}

a68_obj *a68_copy_union(a68_mut *mut, a68_obj *from) {
  return a68_desc_of(from)->nparts ? a68_copy_struct(mut, from) : from;
}

void a68_assign_struct(a68_mut *mut, a68_obj *to, const a68_obj *from) {
  if (to == from)
    return;
  // The slots in their order; the lists of parts and pointers are sorted.
  const a68_desc *desc = a68_desc_of(to);
  uint32_t part = 0, pointer = 0;
  for (uint32_t i = 0; i < desc->nslots; i++) {
    bool is_pointer = pointer < desc->npointers && desc->pointers[pointer] == i;
    pointer += is_pointer;
    if (part < desc->nparts && desc->parts[part].slot == i) {
      const a68_part &p = desc->parts[part++];
      auto value = static_cast<a68_obj *>(from->s[i].p);
      if (p.kind == A68_ROW)
        a68_store(mut, to, &to->s[i], a68_copy_row(mut, value, p.desc));
      else if (p.kind == A68_UNION)
        a68_store(mut, to, &to->s[i], a68_copy_union(mut, value));
      else
        a68_assign_struct(mut, static_cast<a68_obj *>(to->s[i].p), value);
    } else if (is_pointer) {
      a68_store(mut, to, &to->s[i], from->s[i].p);
    } else {
      to->s[i] = from->s[i];
    }
  }
}

// ---------------------------------------------------------------------------
// Output.
// ---------------------------------------------------------------------------

int a68_main(int argc, char **argv) {
  a68_set_arguments(argc, argv);
#ifdef _WIN32
  _setmode(1, _O_BINARY);
  _setmode(2, _O_BINARY);
#endif
  Thread thread;
  // The program ends the process itself.
  if (thread.start(run_program, nullptr))
    thread.join();
  std::fputs("cannot start the program\n", stderr);
  return 2;
}

}  // extern "C"
