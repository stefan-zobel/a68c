// C++ port of a68j's JType.java: the representation of modes.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Types.h"

namespace a68c {

class Gen;

// The representation of a mode: the kind of value that a variable of the
// generated code holds.
struct JType {
  enum Kind { VOID, BOOL, INT, LONG, FLOAT, DOUBLE, REF, ROW, STRUCT, UNION, PROC, OBJECT };

  Kind kind;

  JType(Kind kind) : kind(kind) {}
  operator Kind() const { return kind; }

  // Whether the value is a number or a truth value.
  bool isPrimitive() const {
    return kind == BOOL || kind == INT || kind == LONG || kind == FLOAT || kind == DOUBLE;
  }

  // The name of the kind.
  const char *name() const;

  // Follow mode indicants (MODE A = ...) to the mode they stand for.
  static Moid *base(Moid *m);
  // The number a united value carries for a value of mode M: the number of
  // the (deflexed) mode, so that STRING and [] CHAR agree
  // (a68_united_mode_index compares with SAFE_DEFLEXING).
  static int unionTag(Gen *g, Moid *m);
  // A description of the structure of M, the same in every compilation.
  static String structuralKey(Gen *g, Moid *m, List<Moid *> &path);
  // Representation of mode M.
  static JType of(A68 &a68, Moid *m);
};

}  // namespace a68c
