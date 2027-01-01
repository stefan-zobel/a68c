// a68c C backend: the functions of the runtime for the bundled modules.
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

// The bundled modules Lists, Hashmaps, Files, Regex and Times bind functions of
// the runtime with nest Runtime "GROUP.NAME". In the C runtime these are the
// functions a68_jlib_GROUP_NAME; for the JVM back end they are methods
// of the classes in a68j.jlib. They have the parameters of the Algol 68
// procedure and get the position for an error: that of the call of the
// module's procedure (Modules::takesPosition).
//
// The functions of the module Math, in the groups Math and MathFunctions,
// are those of the C library and of the runtime, which compute in double
// precision as those of Java do.
//
// Of the module Times the runtime has only the procedures of Algol 68
// Genie. A program that uses another one is not compiled.
class RuntimeCalls {
 public:
  CGen *g = nullptr;
  RuntimeCalls(CGen *g);
  // The C function (mut, env, arguments) for the formal hole P if it names
  // a mathematical function, otherwise null. Arguments and result are of
  // type float or double, as the mode of P has it.
  String mathCaller(Node *p);
  JType real(Moid *m, Node *p);
  // Report the use of the public tag T at AT if it belongs to a part of a module that the runtime does not
  // have.
  void checkAvailable(Tag *t, Node *at);
  // The function for the formal hole P of a procedure mode, which is declared if it is not yet.
  String function(Node *p);
  // Whether M is the mode that the names of lists and maps seem to refer to:
  // a structure with the only field ..._runtime_object. Those objects are no
  // structures of the program.
  bool isOpaque(Moid *m);
  // The error for the attempt to use the object that a list or map is at P.
  void opaque(Node *p);
  // The arguments for the position of the call at P.
  String position(Node *p);
};

}  // namespace a68c
