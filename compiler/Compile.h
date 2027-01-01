// The a68c compiler: from an Algol 68 program to a C file.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "support/String.h"

namespace a68c {

// Compiles a particular program or a module:
//
//   a68c [options] file.a68 -o file.c     writes only the C code
//   a68c [options] file.a68 [-o file]     makes a program
//   a68c [options] -c file.a68            makes an object file and the export data
//
// The option --help describes the options.  The status is 1 for an error in
// the program or from the C compiler, and 3 if the program uses something that
// the compiler does not support yet.
int compile(const List<String> &args);

}  // namespace a68c
