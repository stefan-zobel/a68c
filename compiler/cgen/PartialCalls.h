// a68c C backend: calls that leave arguments out.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"
#include "mid/Facts.h"
#include "cgen/Forward.h"

namespace a68c {

// Partial parametrization: a call that leaves arguments out, f (3, ),
// yields a procedure of the missing parameters. It is evaluated as by the JVM
// back end: the procedure first, then the given arguments from left to right,
// copied as for an ordinary call.
//
// The environment of the new procedure is an object with the procedure f in
// its first slot and the given arguments in the others. Its function takes the
// missing arguments and calls f with all of them. Calls of the same shape
// share the function and the descriptor of the environment.
class PartialCalls {
 public:
  CGen *g = nullptr;
  // The number of the function for a shape.
  Map<String, int> shapes;
  PartialCalls(CGen *g);
  // The CALL P of the procedure PRIMARY, with at least one empty argument.
  String call(Node *primary, Node *p);
  int shape(JType result, String types, String parameters, String values, int slots,
            const List<int> &pointers);
};

}  // namespace a68c
