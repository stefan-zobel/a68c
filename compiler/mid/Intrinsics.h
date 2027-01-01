// C++ port of the parts of a68j's Intrinsics.java that the C back end uses:
// names and keys of the tags of the standard environment and of modules.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

namespace Intrinsics {

// Name of a standard-environment tag (operator symbols as in the prelude,
// e.g. "ABS", "+").
String name(Tag *t);
// Whether T is a tag of a compiled module (all imported modules but POSIX).
bool isModuleTag(Tag *t);
// The modules written in Algol 68 that are bundled with the compiler
// (backend/lib/*.a68).
extern const List<String> BUNDLED_MODULES;
// The class of the module with the given name.
String moduleClass(String module);
// The class whose prelude and postlude are called when the module NAME is
// accessed, or null for the modules of libga68 (their preludes have no
// observable effect).
String ludeClass(String module);
// Key of a public tag: mangled name and a structural description of its
// mode. At every level of the mode a description longer than KEY_LIMIT is
// replaced by its digest, so the key stays short for a large recursive
// mode, whose description grows exponentially with the depth. The mangled
// name does not tell the operator INC from the procedure inc: the key of an
// operator with such a name begins with "op$".
String moduleKey(Gen *g, Tag *t);
// Short code of an operand mode for the names of the functions of standard
// operators, so that e.g. ABS on INT, BITS and CHAR differ: i si ssi li lli
// (integers), bi sbi ssbi lbi llbi (bits), r lr llr (reals), c (char), b
// (bool), s (strings and rows of char), row (other rows), ref, struct,
// union, proc.
String code(Gen *g, Moid *m);
// Name of the function of a standard operator or procedure: mangled name
// and operand codes.
String method(Gen *g, String prefix, String n, Moid *proc);
// Name of a function for an Algol name or operator symbol.
String mangle(String n);
// The operator applied by the assigning operator N ("+" for "+:=" and
// PLUSAB), or null.
String assigningName(String n);
// Whether the voided FORMULA x op:= y can be compiled without a name of the
// element: x selects an element of a row name of a primitive mode and op is
// a standard assigning operator.
bool isElementAssigning(Gen *g, Node *formula);
bool isBits(Gen *g, Moid *m);

}  // namespace Intrinsics

}  // namespace a68c
