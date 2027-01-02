/* a68c: for C code that is called through formal holes (nest C).

   Copyright (C) 2027 The a68c authors
   SPDX-License-Identifier: GPL-3.0-or-later WITH GCC-exception-3.1

   This file is part of a68c. It is licensed under the GNU General Public
   License, version 3 or later. Under Section 7 of GPL version 3, you are
   granted additional permissions described in the GCC Runtime Library
   Exception, version 3.1, as published by the Free Software Foundation; see
   the files COPYING and COPYING.RUNTIME.

   Additional permission under GNU GPL version 3 section 7: for this file, a
   Compilation Process done with a68c, alone or with other GPL-compatible
   software, is an Eligible Compilation Process in the sense of the GCC
   Runtime Library Exception, version 3.1. */

#ifndef A68C_H
#define A68C_H

#ifdef __cplusplus
extern "C" {
#endif

/* Call WAIT (DATA), which waits for something outside of the program: a
   connection, input, a lock or a time.  Meanwhile the garbage collector can
   run for the other threads of a program with -fpar-threads; without this it
   would wait until the C function returns.

   WAIT must not call procedures of the program, and must not be left with
   longjmp.  It can use the memory that the C function got as arguments.

   It is a call and not a pair of functions for the start and the end, because
   the collector must find the pointers that the C function has in registers:
   they are on the stack as long as the call lasts. */
void a68_wait(void (*wait)(void *data), void *data);

#ifdef __cplusplus
}
#endif

#endif
