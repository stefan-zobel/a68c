// SHA-256 for the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "support/String.h"

namespace a68c {

// The 32 bytes of the SHA-256 of the bytes TEXT.
String sha256(const String &text);

// The bytes TEXT in hexadecimal, with lower-case letters.
String hex(const String &text);

}  // namespace a68c
