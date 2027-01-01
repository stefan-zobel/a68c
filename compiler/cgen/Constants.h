// The constants of the standard prelude and of the module POSIX.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "mid/Value.h"

namespace a68c {

// The value of the constant NAME (a mangled name, such as maxint) of the
// standard prelude, or with POSIX of the module POSIX, in the
// representation of its mode; nothing if there is no such constant of a
// primitive mode.
Value standardConstant(bool posix, const String &name);

}  // namespace a68c
