// a68c C backend: formal holes that name C functions and variables.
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

// nest C "name": the C function or variable with that name, and with
// "&name" the name of a C variable (docs/nest-c.md). A function is
// called by a static C function that converts the arguments and the result,
// and whose parameters are those of an Algol 68 procedure.
//
// The C symbol is declared under another name: the headers of the runtime
// may declare it with other types.
class ForeignC {
 public:
  CGen *g = nullptr;
  // The C functions for the formal holes of procedure modes.
  Map<Node *, String> callers;
  int symbols = 0;
  // The numbers of the C structures for the modes of structures.
  Map<Moid *, String> structures;
  // The numbers of the callbacks for the modes of procedures.
  Map<Moid *, String> callbacks;
  // Whether a C function of this file can call procedures, and so the
  // collector can run before a C function returns.
  bool callsBack = false;
  ForeignC(CGen *g);
  // Find out whether formal holes below P have procedures as parameters.
  void findCallbacks(Node *p);
  // The value of the formal hole P.
  String hole(Node *p);
  // The name of the C object of mode M at the address POINTER.
  String name(Moid *m, String pointer, Node *at);
  String foreignName(Moid *m, String pointer, Node *at);
  String variable(String type, String symbol, Node *at);
  // Declare the C SYMBOL; yields the name for it in the generated code.
  String declare(String type, String symbol, String parameters, Node *at);
  // The C function (mut, env, arguments) that calls the function named by
  // the formal hole P.
  String caller(Node *p);
  // The C value EXPR as a value of mode M.
  String result(Moid *m, String expr);
  // The C type of a pointer for names of the mode M.
  String pointer(Moid *m, Node *at);
  // The size of the elements of mode M of a row in the memory of C.
  int elementSize(Moid *m, Node *at);
  // The size of the C objects that names of the mode REF M can refer to.
  int size(Moid *m, Node *at);
  // The C type for values of the mode M, which is neither a name nor a string.
  String ctype(Moid *m, Node *at);
  // Whether M is the mode of a row other than STRING.
  bool isRow(Moid *m);
  // Whether M is the mode of a structure.
  static bool isStructure(Moid *m);
  // The number N of the C structure c_struct_N for the structures of mode
  // M. It is declared if it is not yet, together with the functions
  // foreign_pack_N and foreign_unpack_N that copy the fields.
  String structure(Moid *m, Node *at);
  // The number N of the C functions for procedures of the mode M as
  // parameters of C functions. They are defined if they are not yet:
  // callback_N converts the arguments and the result, and its entries,
  // the ones that C calls, are in callbacks_N.
  String callback(Moid *m, Node *at);
};

}  // namespace a68c
