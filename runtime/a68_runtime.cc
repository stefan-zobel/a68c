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

#include "a68_stats.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#else
#include <csignal>
#include <pthread.h>
#include <unistd.h>
#endif

namespace {

// The statuses with which a shell reports the signals of a native program:
// they are the same on all systems.
constexpr int kAborted = 128 + 6;        // SIGABRT
constexpr int kDivisionError = 128 + 8;  // SIGFPE
constexpr int kSegmentFault = 128 + 11;  // SIGSEGV

// Deep recursion is common in Algol 68 programs.
constexpr size_t kStackSize = size_t{128} << 20;

// Standard output is written through this buffer rather than stdio, so that
// it can also be flushed after a stack overflow.
char out_buffer[1 << 16];
size_t out_used = 0;

bool print_stats = false;

void write_all(int fd, const char *data, size_t length) {
  while (length > 0) {
#ifdef _WIN32
    auto n = _write(fd, data, static_cast<unsigned>(length));
#else
    auto n = write(fd, data, length);
#endif
    if (n <= 0)
      return;
    data += n;
    length -= static_cast<size_t>(n);
  }
}

void flush_output() {
  write_all(1, out_buffer, out_used);
  out_used = 0;
}

void put(const char *data, size_t length) {
  if (length > sizeof out_buffer - out_used) {
    flush_output();
    if (length > sizeof out_buffer) {
      write_all(1, data, length);
      return;
    }
  }
  memcpy(out_buffer + out_used, data, length);
  out_used += length;
}

[[noreturn]] void end(int status) {
  flush_output();
  std::fflush(stderr);
  std::_Exit(status);
}

void *out_of_memory(gc_heap *, size_t) {
  flush_output();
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
  a68_stop_flag = gc_safepoint_flag_loc(mut);
  a68_program(mut);
  a68_exit(0);
}

void run_program() { gc_call_with_stack_addr(run, nullptr); }

#ifdef _WIN32

LONG CALLBACK on_exception(EXCEPTION_POINTERS *info) {
  if (info->ExceptionRecord->ExceptionCode == EXCEPTION_STACK_OVERFLOW)
    end(kSegmentFault);
  return EXCEPTION_CONTINUE_SEARCH;
}

DWORD WINAPI program_thread(void *) {
  // Room for the handler above after an overflow.
  ULONG reserve = 64 << 10;
  SetThreadStackGuarantee(&reserve);
  AddVectoredExceptionHandler(1, on_exception);
  run_program();
  return 0;
}

void start() {
  _setmode(1, _O_BINARY);
  _setmode(2, _O_BINARY);
  HANDLE thread = CreateThread(nullptr, kStackSize, program_thread, nullptr,
                               STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
  if (thread)
    WaitForSingleObject(thread, INFINITE);
}

#else

void on_signal(int) { end(kSegmentFault); }

void *program_thread(void *) {
  // A stack of its own for the handler: the other one may be full.
  static char signal_stack[1 << 16];
  stack_t stack = {};
  stack.ss_sp = signal_stack;
  stack.ss_size = sizeof signal_stack;
  sigaltstack(&stack, nullptr);
  struct sigaction action = {};
  action.sa_handler = on_signal;
  action.sa_flags = SA_ONSTACK;
  sigaction(SIGSEGV, &action, nullptr);
  sigaction(SIGBUS, &action, nullptr);  // on macOS
  run_program();
  return nullptr;
}

void start() {
  pthread_attr_t attr;
  pthread_t thread;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, kStackSize);
  if (pthread_create(&thread, &attr, program_thread, nullptr) == 0)
    pthread_join(thread, nullptr);
}

#endif

constexpr uint16_t kFirstSlot[] = {0};
constexpr uint16_t kSecondSlot[] = {1};

}  // namespace

extern "C" {

const a68_desc a68_plain_cell = {A68_SIZE(1), 1, 0, 0, 0,
                                 nullptr, nullptr, nullptr, 0};
const a68_desc a68_pointer_cell = {A68_SIZE(1), 1, 1, 0, 0,
                                   kFirstSlot, nullptr, nullptr};
const a68_desc a68_field_name = {A68_SIZE(2), 2, 1, 0, 0,
                                 kFirstSlot, nullptr, nullptr};
const a68_desc a68_elem_name = {A68_SIZE(2), 2, 1, 0, 0,
                                kFirstSlot, nullptr, nullptr};
const a68_desc a68_no_value = {A68_SIZE(1), 1, 0, 0, 0,
                               nullptr, nullptr, nullptr, 0, -1};
const a68_desc a68_ints = {0, 0, 0, 0, 0, nullptr, nullptr, nullptr, 4};
const a68_desc a68_longs = {0, 0, 0, 0, 0, nullptr, nullptr, nullptr, 8};
const a68_desc a68_pointers = {0, 0, 1, 0, 0, nullptr, nullptr, nullptr, 8};
// Slot 0 is the address of a function.
const a68_desc a68_proc_desc = {A68_SIZE(2), 2, 1, 0, 0,
                                kSecondSlot, nullptr, nullptr};

int *a68_stop_flag;
a68_catch *a68_catches;

// ---------------------------------------------------------------------------
// Errors and the end of the program.
// ---------------------------------------------------------------------------

void a68_jump(a68_obj *frame, int clause, int label) {
  a68_catch *c = a68_catches;
  while (c && (c->frame != frame || c->clause != clause))
    c = c->up;
  if (!c) {
    flush_output();
    std::fputs("jump to a label of a clause that has been left\n", stderr);
    end(kAborted);
  }
  a68_catches = c;
#ifdef _WIN32
  longjmp(c->state, label);
#else
  _longjmp(c->state, label);
#endif
}

int32_t a68_rand(void) {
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
      a68_rand();
  }
  uint32_t value = state[next] += state[(next + 28) % 31];
  next = (next + 1) % 31;
  return static_cast<int32_t>(value >> 1);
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
  flush_output();
  if (print_stats)
    a68_print_stats();
  end(status);
}

void a68_error(const char *file, int line, const char *text) {
  flush_output();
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

void a68_puts(const char *text, size_t length) { put(text, length); }

// A string with a character that UTF-8 cannot represent is not written.
void a68_puts_row(a68_obj *string) {
  auto row = reinterpret_cast<a68_row *>(string);
  int64_t n = a68_elems(string), stride = row->dim[0].stride;
  auto at = [&](int64_t i) {
    return *static_cast<int32_t *>(a68_elem_at(string, i * stride, 4));
  };
  for (int64_t i = 0; i < n; i++) {
    auto u = static_cast<uint32_t>(at(i));
    if (u > 0x10ffff || (u >= 0xd800 && u < 0xe000))
      return;
  }
  for (int64_t i = 0; i < n; i++)
    a68_putchar(at(i));
}

int32_t a68_putchar(int32_t c) {
  char b[4];
  size_t n;
  auto u = static_cast<uint32_t>(c);
  if (u < 0x80) {
    b[0] = static_cast<char>(u);
    n = 1;
  } else if (u < 0x800) {
    b[0] = static_cast<char>(0xc0 | u >> 6);
    b[1] = static_cast<char>(0x80 | (u & 0x3f));
    n = 2;
  } else if (u < 0x10000) {
    b[0] = static_cast<char>(0xe0 | u >> 12);
    b[1] = static_cast<char>(0x80 | (u >> 6 & 0x3f));
    b[2] = static_cast<char>(0x80 | (u & 0x3f));
    n = 3;
  } else {
    b[0] = static_cast<char>(0xf0 | u >> 18);
    b[1] = static_cast<char>(0x80 | (u >> 12 & 0x3f));
    b[2] = static_cast<char>(0x80 | (u >> 6 & 0x3f));
    b[3] = static_cast<char>(0x80 | (u & 0x3f));
    n = 4;
  }
  put(b, n);
  return c;
}

}  // extern "C"

int main() {
  start();
  // The program ends the process itself.
  std::fputs("cannot start the program\n", stderr);
  return 2;
}
