// a68c runtime of the C back end: threads and locks of the system, internal.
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

// The runtime does not use those of the C++ library, because the C compiler
// links the programs.

#ifndef A68_THREADS_H
#define A68_THREADS_H

#include "a68.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <pthread.h>
#endif

// A lock is never held while the thread waits for the garbage collector: no
// function allocates or reaches a safepoint while it holds one.  A thread that
// can wait for long is inactive for the collector (gc_deactivate_for_call).
class Lock {
 public:
#ifdef _WIN32
  void lock() { AcquireSRWLockExclusive(&lock_); }
  bool try_lock() { return TryAcquireSRWLockExclusive(&lock_); }
  void unlock() { ReleaseSRWLockExclusive(&lock_); }

 private:
  friend class Condition;
  SRWLOCK lock_ = SRWLOCK_INIT;
#else
  void lock() { pthread_mutex_lock(&lock_); }
  bool try_lock() { return pthread_mutex_trylock(&lock_) == 0; }
  void unlock() { pthread_mutex_unlock(&lock_); }

 private:
  friend class Condition;
  pthread_mutex_t lock_ = PTHREAD_MUTEX_INITIALIZER;
#endif
};

class Condition {
 public:
#ifdef _WIN32
  void wait(Lock &lock) {
    SleepConditionVariableSRW(&condition_, &lock.lock_, INFINITE, 0);
  }
  void signal() { WakeConditionVariable(&condition_); }
  void broadcast() { WakeAllConditionVariable(&condition_); }

 private:
  CONDITION_VARIABLE condition_ = CONDITION_VARIABLE_INIT;
#else
  void wait(Lock &lock) { pthread_cond_wait(&condition_, &lock.lock_); }
  void signal() { pthread_cond_signal(&condition_); }
  void broadcast() { pthread_cond_broadcast(&condition_); }

 private:
  pthread_cond_t condition_ = PTHREAD_COND_INITIALIZER;
#endif
};

// Whether units of a parallel clause run.  It changes only while there is one
// thread, so that programs without parallel clauses need no locks.
extern bool a68_threads_run;

// Holds a lock while other threads run.
class Guard {
 public:
  explicit Guard(Lock &lock) : lock_(a68_threads_run ? &lock : nullptr) {
    if (lock_)
      lock_->lock();
  }
  ~Guard() {
    if (lock_)
      lock_->unlock();
  }
  Guard(const Guard &) = delete;
  Guard &operator=(const Guard &) = delete;

 private:
  Lock *lock_;
};

// A thread with a large stack, whose overflow ends the program.
class Thread {
 public:
  bool start(void (*run)(void *), void *data);
  void join();

 private:
#ifdef _WIN32
  static DWORD WINAPI main(void *thread);
  HANDLE thread_ = nullptr;
#else
  static void *main(void *thread);
  pthread_t thread_ = {};
#endif
  void (*run_)(void *) = nullptr;
  void *data_ = nullptr;
};

// Call F, which can wait for the system and does not use the heap.
template <typename F>
inline void outside(a68_mut *mut, F f) {
  if (!a68_threads_run) {
    f();
    return;
  }
  gc_deactivate_for_call(
      mut,
      [](a68_mut *, void *data) -> void * {
        (*static_cast<F *>(data))();
        return nullptr;
      },
      &f);
}

void a68_sleep(int milliseconds);
// End the program as after a segmentation fault.
[[noreturn]] void a68_stack_overflow();

#endif
