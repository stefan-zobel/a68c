// a68j JVM backend: formal holes naming Java methods and fields (-fnest-java).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/GenJava.h"

#include "front/All.h"
#include "mid/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

namespace GenJava {

// The text of the string denotation of the formal hole P.
String text(Node *p) {
  Node *q = p->sub;
  while (q != nullptr && q->attribute != Attribute::TERTIARY) {
    q = q->next;
  }
  while (q != nullptr && q->attribute != Attribute::ROW_CHAR_DENOTATION) {
    q = q->sub;
  }
  return q == nullptr ? "" : q->info->symbol;
}

// ------------------------------------------------------------------
// Which Java types fit which modes.
// ------------------------------------------------------------------

// ------------------------------------------------------------------
// Code.
// ------------------------------------------------------------------

// ------------------------------------------------------------------
// Procedures and functional interfaces.
// ------------------------------------------------------------------

}  // namespace GenJava
}  // namespace a68c
