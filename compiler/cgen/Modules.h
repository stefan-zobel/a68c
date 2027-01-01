// a68c C backend: modules.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include <algorithm>
#include "mid/Gen.h"
#include "mid/JType.h"
#include "mid/Facts.h"
#include "cgen/Forward.h"

namespace a68c {

// A module is a C file of its own. Its declarations live in one frame, which
// is made when a program accesses the module (elaboration). For every public procedure
// and operator the file has a function with the same parameters, and for every
// public tag a function that yields its value. Their names consist of the
// module, the tag and a digest of its mode, so that a program knows them
// without the module's source.
class Modules {
 public:
  CGen *g = nullptr;
  Set<String> usedModules;
  Modules(CGen *g);
  // The names of the modules whose functions the generated code calls, in alphabetical order.
  List<String> used();
  static bool takesPosition(String module);
  // Whether the function of R has parameters for the position of the call.
  bool takesPosition(Routine *r);
  // The C function of the public procedure or operator T, which is declared if it is not yet.
  String function(Tag *t, Node *at);
  // The C function that yields the value of the public tag T, which is declared if it is not yet.
  String value(Tag *t, Node *at);
  String name(Tag *t, String module);
  String signature(Tag *t, String module, Node *at);
  String valueSignature(Tag *t, String module, Node *at);
  // The functions that every module has, for one whose declarations are
  // elaborated by the text BODY. The prelude, called where the module is
  // accessed, elaborates it for the first of the accesses that are active,
  // after the text BEFORE, the preludes of the modules that it accesses.
  // The postlude, called when an access ends, executes the text AFTER for
  // the last of them. The declarations can be used after that too; a module
  // that is used without an access is elaborated then.
  String elaboration(String module, String body, String before, String after);
  static String lude(String module, bool prelude);
  // Call the preludes or the postludes of the modules named in P and its
  // siblings, as GenClauses#revelationLudes: those of access clauses in the
  // controlled clause too.
  void ludes(Node *p, bool prelude);
  // The functions for the public tag T of the module that is being compiled.
  String entries(Tag *t, Node *at);
  // The name of the module that is defined below P.
  static String moduleName(Node *p);
};

}  // namespace a68c
