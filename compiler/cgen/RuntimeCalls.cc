// a68c C backend: the functions of the runtime for the bundled modules.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/RuntimeCalls.h"

#include "front/All.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

// Whether S is a name: letters, digits and underscores, at least one.
static bool isWord(String s) {
  if (s.isEmpty()) {
    return false;
  }
  for (int i = 0; i < s.length(); i++) {
    jchar c = s.charAt(i);
    if (!CType::isAlpha(c) && !CType::isDigit(c) && c != '_') {
      return false;
    }
  }
  return true;
}

// The two names of HOLE, which has the form Group.name, in GROUP and NAME;
// false for any other text.
static bool names(String hole, String &group, String &name) {
  int dot = hole.indexOf('.');
  if (dot < 0) {
    return false;
  }
  group = hole.substring(0, dot);
  name = hole.substring(dot + 1);
  return isWord(group) && isWord(name);
}

// Whether GROUP is one of the groups of functions of the runtime: the lists
// and maps (...List, ...Map), Filesystem, PosixRegex and Times.
static bool isGroup(String group) {
  return group.equals("Filesystem") || group.equals("PosixRegex") || group.equals("Times") ||
         (group.length() > 4 && group.endsWith("List")) || (group.length() > 3 && group.endsWith("Map"));
}

// The functions behind the modes of the module Times, which the runtime does not have.
static bool isMissing(String group, String name) {
  return group.equals("DateValue") || group.equals("DatetimeValue") || group.equals("DurationValue") ||
         group.equals("PeriodValue") || (group.equals("Times") && name.equals("localZone"));
}

// The public procedures of the module Times that the runtime has, without underscores.
static const Set<String> TIMES = {"localtime", "utctime",   "cputime",     "clock", "seconds",
                                  "walltime",  "wallclock", "wallseconds", "sleep"};

// The C function for a mathematical function that a formal hole names, or null.
static String math(String hole) {
  static const char *const MATH[][2] = {{"Math.atan2", "atan2"},
                                        {"Math.cbrt", "cbrt"},
                                        {"Math.cosh", "cosh"},
                                        {"Math.hypot", "hypot"},
                                        {"Math.sinh", "sinh"},
                                        {"Math.tanh", "tanh"},
                                        {"MathFunctions.acosh", "a68_math_acosh"},
                                        {"MathFunctions.asinh", "a68_math_asinh"},
                                        {"MathFunctions.atanh", "a68_math_atanh"},
                                        {"MathFunctions.gamma", "a68_math_gamma"},
                                        {"MathFunctions.lgamma", "a68_math_lgamma"},
                                        {"MathFunctions.lnGamma", "a68_math_ln_gamma"}};
  for (const auto &entry : MATH) {
    if (hole.equals(entry[0])) {
      return entry[1];
    }
  }
  return nullptr;
}

RuntimeCalls::RuntimeCalls(CGen *g) : g(g) {}

// The C function (mut, env, arguments) for the formal hole P if it names
// a mathematical function, otherwise null. Arguments and result are of
// type float or double, as the mode of P has it.
String RuntimeCalls::mathCaller(Node *p) {
  String function = math(Facts::holeText(p));
  if (function == nullptr) {
    return nullptr;
  }
  Moid *mode = JType::base(p->type);
  JType result = real(mode->sub, p);
  StringBuilder name =
      StringBuilder("call_").append(function).append('_').append(CGen::ctype(result).charAt(0));
  StringBuilder parameters;
  StringBuilder values;
  int i = 0;
  for (Pack *z = mode->pack; z != nullptr; z = z->next, i++) {
    JType t = real(z->type, p);
    name.append(CGen::ctype(t).charAt(0));
    parameters.append(", ").append(CGen::declarator(t, String("x") << i));
    values.append(i == 0 ? "" : ", ").append("(double)x").append(i);
  }
  if (i != (function.equals("atan2") || function.equals("hypot") ? 2 : 1)) {
    throw Unsupported(p, "nest Runtime");
  }
  g->define(name.toString(), CGen::declarator(result, name.toString())
                                 << String("(a68_mut *mut, a68_obj *env") << parameters
                                 << String(") {\n  return (") << CGen::ctype(result) << String(")")
                                 << function << String("(") << values << String(");\n}\n"));
  return name.toString();
}

JType RuntimeCalls::real(Moid *m, Node *p) {
  JType t = g->type(m, p);
  if (t != JType::FLOAT && t != JType::DOUBLE) {
    throw Unsupported(p, "nest Runtime");
  }
  return t;
}

// Report the use of the public tag T at AT if it belongs to a part of a module that the runtime does not
// have.
void RuntimeCalls::checkAvailable(Tag *t, Node *at) {
  if (t->moif->name.equals("TIMES") && !TIMES.contains(Facts::name(t).replace("_", "").toLowerCase())) {
    throw Unsupported(at, String("'") << Facts::name(t) << String("' of the module Times"));
  }
}

// The function for the formal hole P of a procedure mode, which is declared if it is not yet.
String RuntimeCalls::function(Node *p) {
  String hole = Facts::holeText(p);
  String group;
  String member;
  bool known = names(hole, group, member);
  bool missing = known && isMissing(group, member);
  if (!known || (!missing && !isGroup(group))) {
    throw Fatal(p, String("the runtime has no function '") << hole << String("'"));
  }
  String name = String("a68_jlib_") << group << String("_") << member;
  Moid *mode = JType::base(p->type);
  StringBuilder sb = StringBuilder(CGen::declarator(g->type(mode->sub, p), name)).append("(a68_mut *mut");
  int i = 0;
  for (Pack *z = mode->pack; z != nullptr; z = z->next) {
    sb.append(", ").append(CGen::declarator(g->type(z->type, p), String("p") << i++));
  }
  sb.append(", const char *file, int line)");
  if (missing) {
    // No program gets here (checkAvailable), but the module has to be complete.
    g->define(name, sb << String(
                        " {\n  a68_error(file, line, \"this part of the module is not available\");\n}\n"));
  } else {
    g->external(sb.toString());
  }
  return name;
}

// Whether M is the mode that the names of lists and maps seem to refer to:
// a structure with the only field ..._runtime_object. Those objects are no
// structures of the program.
bool RuntimeCalls::isOpaque(Moid *m) {
  Moid *s = JType::base(m);
  return s != nullptr && s->attribute == Attribute::STRUCT_SYMBOL && s->pack != nullptr &&
         s->pack->next == nullptr && s->pack->text != nullptr &&
         s->pack->text.replace("_", "").toLowerCase().endsWith("runtimeobject");
}

// The error for the attempt to use the object that a list or map is at P.
void RuntimeCalls::opaque(Node *p) {
  g->line(String("a68_error(") << g->where(p) << String(", \"attempt to dereference a list or map\");"));
}

// The arguments for the position of the call at P.
String RuntimeCalls::position(Node *p) {
  return g->modules->takesPosition(g->cur) ? "file, line" : g->where(p);
}

}  // namespace a68c
