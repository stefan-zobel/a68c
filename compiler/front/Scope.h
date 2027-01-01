// C++ port of a68j's Scope.java, itself a port of ga68's
// a68-parser-scope.cc: static scope checker.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// A static scope checker inspects the source. Note that ALGOL 68 also needs
// dynamic scope checking.
//
// Porting notes: the C struct TUPLE_T is a value type that is copied on
// assignment; it is ported as the immutable class Tuple, so sharing
// instances is equivalent to copying them. SCOPE_T is ported as
// ScopeT (the name Scope is taken by this class). A
// SCOPE_T ** parameter is a Ref<ScopeT>; NO_VAR is
// null. The C member transient is a Java keyword and is
// called transient_.
namespace Scope {

// TUPLE_T.
struct Tuple {
  int level = 0;
  bool transient_ = false;

  Tuple(int level, bool transient_) {
    this->level = level;
    this->transient_ = transient_;
  }
};

// SCOPE_T.
struct ScopeT {
  Node *where = nullptr;
  Tuple *tuple = nullptr;
  ScopeT *next = nullptr;
};

// enum { NOT_TRANSIENT = 0, TRANSIENT }.
inline const int NOT_TRANSIENT = 0;
inline const int TRANSIENT = 1;
// a68_scope_checker: the static scope checker.
void scopeChecker(A68 &a68, Node *p);

}  // namespace Scope

}  // namespace a68c
