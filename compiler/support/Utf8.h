// UTF-8 for the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "support/String.h"

namespace a68c {

namespace Utf8 {

// The characters of the UTF-8 text BYTES.  A sequence of bytes that is no
// character becomes U+FFFD, in the way the standard decoders do it: the
// longest prefix of a character counts as one.
List<int> decode(const String &bytes);

// The character C in UTF-8, appended to OUT.  A surrogate has no encoding
// and becomes a question mark.
void encode(int c, std::string &out);

// The characters TEXT in UTF-8.
String encode(const List<int> &text);

// The text S, whose bytes are characters (ISO-8859-1), in UTF-8.
String fromLatin1(const String &s);

}  // namespace Utf8

}  // namespace a68c
