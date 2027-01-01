// The a68c compiler: from an Algol 68 program to a C file.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "support/String.h"

namespace a68c {

// Compiles a particular program or a module to C:
//
//   a68c [options] file.a68 -o file.c
//
// The options are those that concern the language, and -d DIR: write the
// export data of a module to DIR/file.m68.  The status is 1 for an error in
// the program, and 3 if it uses something that the compiler does not
// support yet.
int compile(const List<String> &args);

}  // namespace a68c
