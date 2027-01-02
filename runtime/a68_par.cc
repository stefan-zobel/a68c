// a68c runtime of the C back end: parallel clauses and semaphores.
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

// Each unit of a parallel clause runs in a thread of its own, which is a
// mutator of the garbage collector.  The clause ends when all of them have
// ended.  A jump out of a unit cancels the others and goes on in the thread of
// the clause; a cancelled unit that waits ends at once, one that computes runs
// to its end.  The behavior is that of the JVM back end (a68j.rt.Par).

#include "a68.h"

#include "a68_io.h"
#include "a68_par.h"
#include "a68_threads.h"
#include "a68c.h"

#include <cstdio>
#include <cstdlib>
#include <new>

bool a68_threads_run = false;
thread_local constinit bool a68_waiting = false;

namespace {

struct Clause;

struct Unit {
  Clause *clause;
  a68_unit_code *code;
  Thread thread;
  jmp_buf start;           // in the outermost function of the thread
  bool cancelled = false;
  Clause *inner = nullptr;  // the clause that this unit elaborates
  // While the unit waits in DOWN: the semaphore, and whether an UP was for it.
  Condition wake;
  const a68_obj *cell = nullptr;
  bool granted = false;
  Unit *next = nullptr;
};

// It is on the stack of the thread that elaborates the clause, where the
// collector finds the frames.
struct Clause {
  Unit *parent;  // the unit that elaborates the clause, or null
  gc_heap *heap;
  a68_obj *env;
  Unit *units;
  int count;
  int remaining;
  Condition done;
  // The first jump out of the clause.
  bool left = false;
  a68_obj *frame = nullptr;
  int target = 0, label = 0;
};

// Guards all that follows, the units and clauses, and the values of the
// semaphores.
Lock lock;
Unit *first_waiting = nullptr;  // in DOWN, the longest first

// The elaboration of modules, by one thread at a time.
Condition modules_free;
bool modules_held = false;
Unit *modules_owner = nullptr;
int modules_depth = 0;

// The unit of the current thread, or null in the main thread.
thread_local constinit Unit *current = nullptr;

void cancel(Clause *clause, const Unit *except) {
  for (int i = 0; i < clause->count; i++) {
    Unit *unit = &clause->units[i];
    if (unit == except)
      continue;
    unit->cancelled = true;
    unit->wake.signal();
    if (unit->inner)
      cancel(unit->inner, nullptr);
  }
}

[[noreturn]] void end_unit() {
  a68_leave_entries(nullptr);
#ifdef _WIN32
  longjmp(current->start, 1);
#else
  _longjmp(current->start, 1);
#endif
}

void *unit_body(struct gc_stack_addr base, void *data) {
  auto unit = static_cast<Unit *>(data);
  a68_mut *mut = gc_init_for_thread(base, unit->clause->heap);
  current = unit;
  a68_this_mutator = mut;
  if (a68_setjmp(unit->start) == 0) {
#ifdef _WIN32
    reinterpret_cast<_JUMP_BUFFER *>(unit->start)->Frame = 0;
#endif
    unit->code(mut, unit->clause->env);
  }
  gc_finish_for_thread(mut);
  return nullptr;
}

void run_unit(void *data) {
  gc_call_with_stack_addr(unit_body, data);
  auto unit = static_cast<Unit *>(data);
  Guard guard(lock);
  if (modules_held && modules_owner == unit) {
    modules_held = false;
    modules_free.broadcast();
  }
  if (--unit->clause->remaining == 0)
    unit->clause->done.signal();
}

void *wait_for_units(a68_mut *, void *data) {
  auto clause = static_cast<Clause *>(data);
  {
    Guard guard(lock);
    while (clause->remaining > 0)
      clause->done.wait(lock);
    if (clause->parent)
      clause->parent->inner = nullptr;
  }
  for (int i = 0; i < clause->count; i++)
    clause->units[i].thread.join();
  return nullptr;
}

// Wait until an UP is for the current unit, or until it is cancelled.
void *wait_for_up(a68_mut *, void *) {
  Guard guard(lock);
  while (!current->granted && !current->cancelled)
    current->wake.wait(lock);
  if (!current->granted) {
    Unit **at = &first_waiting;
    while (*at != current)
      at = &(*at)->next;
    *at = current->next;
  }
  return nullptr;
}

// Whether the current unit is OWNER or belongs to a clause that OWNER
// elaborates.
bool within(const Unit *owner) {
  for (const Unit *u = current; u; u = u->clause->parent)
    if (u == owner)
      return true;
  return false;
}

void *wait_for_modules(a68_mut *, void *) {
  Guard guard(lock);
  while (modules_held && !within(modules_owner))
    modules_free.wait(lock);
  if (!modules_held) {
    modules_held = true;
    modules_owner = current;
    modules_depth = 0;
  }
  modules_depth++;
  return nullptr;
}

a68_obj *cell_of(a68_obj *sema, const char *file, int line) {
  auto cell = static_cast<a68_obj *>(sema->s[0].p);
  if (!cell)
    a68_error(file, line, "attempt to use an uninitialised semaphore");
  return cell;
}

}  // namespace

bool a68_in_unit() { return current != nullptr; }

void a68_jump_out_of_unit(a68_obj *frame, int clause, int label) {
  {
    Guard guard(lock);
    Clause *c = current->clause;
    if (!c->left) {
      c->left = true;
      c->frame = frame;
      c->target = clause;
      c->label = label;
      cancel(c, current);
    }
  }
  end_unit();
}

extern "C" {

void a68_parallel(a68_mut *mut, a68_obj *env, a68_unit_code *const *codes,
                  int count) {
  Clause clause = {current, gc_mutator_heap(mut), env, nullptr, count, count};
  clause.units =
      static_cast<Unit *>(std::malloc(static_cast<size_t>(count) * sizeof(Unit)));
  if (!clause.units)
    a68_no_threads();
  for (int i = 0; i < count; i++)
    new (&clause.units[i]) Unit{&clause, codes[i]};
  if (!current)
    a68_threads_run = true;
  {
    Guard guard(lock);
    if (current) {
      current->inner = &clause;
      if (current->cancelled)
        cancel(&clause, nullptr);
    }
  }
  for (int i = 0; i < count; i++)
    if (!clause.units[i].thread.start(run_unit, &clause.units[i]))
      a68_no_threads();
  gc_deactivate_for_call(mut, wait_for_units, &clause);
  std::free(clause.units);
  if (!current)
    a68_threads_run = false;
  if (clause.left)
    a68_jump(clause.frame, clause.target, clause.label);
  bool cancelled = false;
  if (current) {
    Guard guard(lock);
    cancelled = current->cancelled;
  }
  if (cancelled)
    end_unit();
}

a68_obj *a68_new_sema(a68_mut *mut, const a68_desc *desc, int32_t value) {
  a68_obj *cell = a68_new(mut, &a68_plain_cell);
  cell->s[0].i = value;
  a68_obj *sema = a68_new(mut, desc);
  a68_store(mut, sema, &sema->s[0], cell);
  return sema;
}

int32_t a68_level(a68_obj *sema, const char *file, int line) {
  a68_obj *cell = cell_of(sema, file, line);
  Guard guard(lock);
  return cell->s[0].i;
}

void a68_up(a68_obj *sema, const char *file, int line) {
  a68_obj *cell = cell_of(sema, file, line);
  Guard guard(lock);
  // The collector does not move the semaphore of a waiting unit, to which the
  // stack of that unit refers.
  for (Unit **at = &first_waiting; *at; at = &(*at)->next) {
    Unit *unit = *at;
    if (unit->cell == cell) {
      *at = unit->next;
      unit->granted = true;
      unit->wake.signal();
      return;
    }
  }
  cell->s[0].i = a68_add_i(cell->s[0].i, 1);
}

void a68_down(a68_mut *mut, a68_obj *sema, const char *file, int line) {
  a68_obj *volatile cell = cell_of(sema, file, line);
  bool cancelled = false;
  int32_t value;
  {
    Guard guard(lock);
    value = cell->s[0].i;
    if (value > 0) {
      cell->s[0].i = value - 1;
      return;
    }
    if (current) {
      cancelled = current->cancelled;
      if (!cancelled) {
        current->cell = cell;
        current->granted = false;
        current->next = nullptr;
        Unit **at = &first_waiting;
        while (*at)
          at = &(*at)->next;
        *at = current;
      }
    }
  }
  if (!current) {
    char text[100];
    std::snprintf(text, sizeof text,
                  "deadlock: DOWN on a semaphore with value %d outside a "
                  "parallel clause",
                  static_cast<int>(value));
    a68_error(file, line, text);
  }
  if (!cancelled) {
    gc_deactivate_for_call(mut, wait_for_up, nullptr);
    if (current->granted && cell)
      return;
  }
  end_unit();
}

void a68_wait(void (*wait)(void *), void *data) {
  a68_mut *mut = a68_this_mutator;
  // A thread of the C code is not known to the collector.
  if (!mut || a68_waiting) {
    wait(data);
    return;
  }
  a68_waiting = true;
  outside(mut, [=] {
    a68_flush_output();  // the output appears before the program waits
    wait(data);
  });
  a68_waiting = false;
}

void a68_enter_module(a68_mut *mut) {
  if (a68_threads_run)
    gc_deactivate_for_call(mut, wait_for_modules, nullptr);
}

void a68_leave_module(void) {
  if (!a68_threads_run)
    return;
  Guard guard(lock);
  if (--modules_depth == 0) {
    modules_held = false;
    modules_free.broadcast();
  }
}

}  // extern "C"
