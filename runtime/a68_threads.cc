// a68c runtime of the C back end: threads of the system.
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

#include "a68_threads.h"

#include <cstddef>

#ifndef _WIN32
#include <csignal>
#include <cstdlib>
#include <unistd.h>
#endif

// Deep recursion is common in Algol 68 programs.
static constexpr size_t kStackSize = size_t{128} << 20;

#ifdef _WIN32

static LONG CALLBACK on_exception(EXCEPTION_POINTERS *info) {
  if (info->ExceptionRecord->ExceptionCode == EXCEPTION_STACK_OVERFLOW)
    a68_stack_overflow();
  return EXCEPTION_CONTINUE_SEARCH;
}

DWORD WINAPI Thread::main(void *data) {
  auto thread = static_cast<Thread *>(data);
  // Room for the handler above after an overflow.
  ULONG reserve = 64 << 10;
  SetThreadStackGuarantee(&reserve);
  thread->run_(thread->data_);
  return 0;
}

bool Thread::start(void (*run)(void *), void *data) {
  // The first thread is started before there are others.
  static bool handled = false;
  if (!handled) {
    handled = true;
    AddVectoredExceptionHandler(1, on_exception);
  }
  run_ = run;
  data_ = data;
  thread_ = CreateThread(nullptr, kStackSize, main, this,
                         STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
  return thread_ != nullptr;
}

void Thread::join() {
  WaitForSingleObject(thread_, INFINITE);
  CloseHandle(thread_);
}

void a68_sleep(int milliseconds) { Sleep(milliseconds); }

#else

static void on_signal(int) { a68_stack_overflow(); }

void *Thread::main(void *data) {
  auto thread = static_cast<Thread *>(data);
  // A stack of its own for the handler: the other one may be full.
  constexpr size_t kSignalStack = 1 << 16;
  stack_t stack = {};
  stack.ss_sp = std::malloc(kSignalStack);
  stack.ss_size = kSignalStack;
  if (stack.ss_sp)
    sigaltstack(&stack, nullptr);
  thread->run_(thread->data_);
  stack_t none = {};
  none.ss_flags = SS_DISABLE;
  none.ss_size = kSignalStack;  // macOS checks it
  sigaltstack(&none, nullptr);
  std::free(stack.ss_sp);
  return nullptr;
}

bool Thread::start(void (*run)(void *), void *data) {
  // The first thread is started before there are others.
  static bool handled = false;
  if (!handled) {
    handled = true;
    struct sigaction action = {};
    action.sa_handler = on_signal;
    action.sa_flags = SA_ONSTACK;
    sigaction(SIGSEGV, &action, nullptr);
    sigaction(SIGBUS, &action, nullptr);  // on macOS
  }
  run_ = run;
  data_ = data;
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, kStackSize);
  bool started = pthread_create(&thread_, &attr, main, this) == 0;
  pthread_attr_destroy(&attr);
  return started;
}

void Thread::join() { pthread_join(thread_, nullptr); }

void a68_sleep(int milliseconds) {
  usleep(static_cast<useconds_t>(milliseconds) * 1000);
}

#endif
