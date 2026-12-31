// a68c runtime of the C back end: output and the module POSIX, internal.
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

#ifndef A68_IO_H
#define A68_IO_H

#include <cstddef>

#include "a68.h"

// Standard output is buffered; everything that writes to it goes through
// these functions.
void a68_write_output(const char *data, size_t length);
void a68_flush_output();
// Write to a file descriptor of the system.  False after an error, which is
// in the C variable errno.
bool a68_write_all(int fd, const char *data, size_t length);
// The error that the string KEY is not in a map of the mode MODE.
[[noreturn]] void a68_missing_key(a68_obj *key, const char *mode,
                                  const char *file, int line);
// The arguments of main.
void a68_set_arguments(int argc, char **argv);

#endif
