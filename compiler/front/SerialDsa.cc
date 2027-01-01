// C++ port of a68j's SerialDsa.java, itself a port of ga68's
// a68-parser-serial-dsa.cc: check dynamic stack usage in serial clauses.
// Original: Copyright (C) 2025 Jose E. Marchesi.
// Written by Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/SerialDsa.h"

#include "front/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

namespace SerialDsa {

static void serialDsaCheckSerialClause(A68 &a68, Node *p, bool *dsa);

// Uncomment the following line for debugging traces.
// #define SERIAL_DSA_DEBUG
// (Not ported: the SERIAL_DSA_DEBUG traces are omitted.)

// serial_dsa_check_serial_clause.
static void serialDsaCheckSerialClause(A68 &a68, Node *p, bool *dsa) {
  for (; p != nullptr; p = p->next) {
    if (p->is(GENERATOR)) {
      // LOC generators always result in dynamic stack allocation regardless
      // of the mode of the allocated value.
      if (p->sub->is(LOC_SYMBOL)) {
        // SERIAL_DSA_DEBUG trace omitted ("serial_dsa: %s:%d: loc generator implies DSA\n").
        dsa[0] = true;
        return;
      }
    } else if (p->is(DEFINING_IDENTIFIER)) {
      // Variable declarations of values with sample loc generators will
      // result in dynamic stack allocation.
      //
      // Note that label declarations do no have a mode, so we have to
      // check for MOID (p).
      if (p->type != nullptr && p->type->attribute == REF_SYMBOL) {
        bool heap = p->tag->heap == HEAP_SYMBOL;
        if (p->type->sub->hasRows && !heap) {
          // SERIAL_DSA_DEBUG trace omitted
          // ("serial_dsa: %s:%d: defining identifier %s implies DSA\n").
          dsa[0] = true;
          return;
        }
      }
    } else {
      // Inner serial clauses will take care of their own. Code in routine
      // texts will not impact the stack of the containing serial
      // clause.
      if (!p->is(SERIAL_CLAUSE) && !p->is(ROUTINE_TEXT)) {
        serialDsaCheckSerialClause(a68, p->sub, dsa);
      }
    }
  }
}

// a68_serial_dsa.
void serialDsa(A68 &a68, Node *p) {
  for (; p != nullptr; p = p->next) {
    serialDsa(a68, p->sub);
    if (p->is(SERIAL_CLAUSE)) {
      bool dsa[] = {false};
      serialDsaCheckSerialClause(a68, p->sub, dsa);
      p->dynamicStackAllocs = dsa[0];
      // SERIAL_DSA_DEBUG trace omitted
      // ("serial_dsa: %s:%d: marking serial clause %p as DSA\n").
    }
  }
}

}  // namespace SerialDsa
}  // namespace a68c
