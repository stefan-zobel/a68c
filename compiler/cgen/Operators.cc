// a68c C backend: operators and standard procedures.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/Operators.h"

#include "front/All.h"
#include "cgen/Constants.h"
#include "support/Utf8.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

Operators::Operators(CGen *g) : g(g) {}

// C expressions for operators by the names of Facts::method:
// $1 and $2 are the operands, $W the position for
// a runtime error, $D the descriptor of the result. The operators on two operands of the same mode in
// common are not in here.
static const Map<String, String> C;

bool Operators::initialize1() {
  List<String> ints = {"ssi", "si", "i", "li", "lli"};
  int intBits[] = {8, 16, 32, 64, 64};
  for (int k = 0; k < ints.length(); k++) {
    String m = ints[k];
    bool l = intBits[k] == 64;
    String narrow = intBits[k] < 32 ? String("(int") << intBits[k] << String("_t)") : "";
    C.put(String("op$plus_") << m, "$1");
    C.put(String("op$minus_") << m, narrow << (l ? "a68_sub_l(0, $1)" : "a68_sub_i(0, $1)"));
    C.put(String("opabs_") << m, narrow << (l ? "a68_abs_l($1)" : "a68_abs_i($1)"));
    C.put(String("opsign_") << m, "($1 > 0) - ($1 < 0)");
    C.put(String("opodd_") << m, "$1 & 1");
    C.put(String("opleng_") << m, "$1");
    C.put(String("opbin_") << m, intBits[k] < 32 ? String("$1 & ") << ((1 << intBits[k]) - 1) : "$1");
    for (String up : List<String>{"$times$times_", "$up_", "up_"}) {
      C.put(up << m << String("_i"), (l ? "" : String("(int") << intBits[k] << String("_t)"))
                                         << String("a68_pow_l($1, $2)"));
    }
  }
  C.put("opshorten_i", "a68_clamp($1, INT16_MIN, INT16_MAX)");
  C.put("opshorten_si", "a68_clamp($1, INT8_MIN, INT8_MAX)");
  C.put("opshorten_li", "a68_clamp($1, INT32_MIN, INT32_MAX)");
  C.put("opshorten_lli", "$1");
  C.put("oprepr_i", "a68_repr($1, $W)");
  C.put("$over_i_i", "(float)$1 / (float)$2");
  C.put("$over_li_li", "(double)$1 / (double)$2");
  C.put("$over_lli_lli", "(double)$1 / (double)$2");

  C.put("opabs_c", "$1");
  C.put("opabs_b", "$1");
  C.put("opnot_b", "!$1");
  C.put("op$not_b", "!$1");

  List<String> bits = {"ssbi", "sbi", "bi", "lbi", "llbi"};
  for (int k = 0; k < bits.length(); k++) {
    String m = bits[k];
    int w = intBits[k];
    // The bits of the operand without sign extension, and the result
    // in the representation of its mode.
    String u = w == 64 ? "(uint64_t)" : "(uint32_t)";
    String mask = w < 32 ? String(" & ") << ((1 << w) - 1) : "";
    C.put(String("opabs_") << m, w < 32 ? String("(int") << w << String("_t)$1") : "$1");
    C.put(String("opnot_") << m, String("~$1") << mask);
    C.put(String("op$not_") << m, String("~$1") << mask);
    for (String left : List<String>{"shl_", "up_", "$up_"}) {
      C.put(left << m << String("_i"), String("a68_shift(") << u << String("$1, $2, ") << w << String(")"));
    }
    for (String right : List<String>{"shr_", "down_", "$down_"}) {
      C.put(right << m << String("_i"), String("a68_shift(")
                                            << u << String("$1, -(int64_t)$2, ") << w << String(")"));
    }
    C.put(String("elem_i_") << m, String("a68_elem($1, ") << u << String("$2, ") << w << String(", $W)"));
    C.put(String("set_") << m << String("_i"), String("$1 | a68_bit($2, ") << w << String(")"));
    C.put(String("clear_") << m << String("_i"), String("$1 & ~a68_bit($2, ") << w << String(")"));
    C.put(String("test_") << m << String("_i"),
          String("(") << u << String("$1 & a68_bit($2, ") << w << String(")) != 0"));
  }
  C.put("opleng_ssbi", "$1");
  C.put("opleng_sbi", "$1");
  C.put("opleng_bi", "(uint32_t)$1");
  C.put("opleng_lbi", "$1");
  C.put("opshorten_sbi", "$1 & 0xff");
  C.put("opshorten_bi", "$1 & 0xffff");
  C.put("opshorten_lbi", "$1");
  C.put("opshorten_llbi", "$1");

  for (String m : List<String>{"r", "lr", "llr"}) {
    C.put(String("op$plus_") << m, "$1");
    C.put(String("op$minus_") << m, "-$1");
    C.put(String("opabs_") << m, m.equals("r") ? "fabsf($1)" : "fabs($1)");
    C.put(String("opsign_") << m, "$1 == 0 ? 0 : $1 > 0 ? 1 : -1");
    C.put(String("opleng_") << m, "$1");
    bool single = m.equals("r");
    for (String floor : List<String>{"opentier_", "opfloor_"}) {
      C.put(floor << m, single ? "a68_to_i(floor($1))" : "a68_to_l(floor($1))");
    }
    C.put(String("opround_") << m, (single ? "(int32_t)" : "") << String("a68_round($1)"));
    for (String up : List<String>{"$times$times_", "$up_", "up_"}) {
      String pow = (single ? "(float)" : "") << String("pow($1, $2)");
      C.put(up << m << String("_i"), (single ? "(float)" : "") << String("a68_power($1, $2)"));
      C.put(up << m << String("_") << m, pow);
    }
  }
  // Complex numbers. The other operators on them come from the module
  // STANDARD, except for those on WORD COMPL.
  complex("cx", "f", "i", "r");
  complex("lcx", "d", "li", "lr");
  complex("llcx", "d", "lli", "llr");
  C.put("opshorten_cx", "$1");
  C.put("opshorten_lcx", "a68_new_cx_f(mut, $D, a68_cx_d($1))");
  C.put("opshorten_llcx", "$1");
  C.put("opleng_cx", "a68_new_cx_d(mut, $D, a68_cx_f($1))");
  C.put("opleng_lcx", "$1");
  C.put("opleng_llcx", "$1");
  C.put("opabs_lcx", "a68_cx_abs(a68_cx_d($1))");
  C.put("oparg_lcx", "a68_cx_arg(a68_cx_d($1))");
  C.put("op$minus_lcx", "a68_new_cx_d(mut, $D, a68_cx_make(-$1->s[0].d, -$1->s[1].d))");
  C.put("opconj_lcx", "a68_new_cx_d(mut, $D, a68_cx_make($1->s[0].d, -$1->s[1].d))");
  C.put("op$plus_lcx", "$1");
  List<List<String>> functions = {{"$plus", "add"}, {"$minus", "sub"}, {"$times", "mul"}, {"$over", "div"}};
  for (List<String> f : functions) {
    C.put(f[0] << String("_lcx_lcx"), String("a68_new_cx_d(mut, $D, a68_cx_")
                                          << f[1] << String("(a68_cx_d($1), a68_cx_d($2)))"));
  }
  C.put("$eq_lcx_lcx", "a68_cx_eq(a68_cx_d($1), a68_cx_d($2))");
  C.put("eq_lcx_lcx", "a68_cx_eq(a68_cx_d($1), a68_cx_d($2))");
  C.put("$over$eq_lcx_lcx", "!a68_cx_eq(a68_cx_d($1), a68_cx_d($2))");
  C.put("ne_lcx_lcx", "!a68_cx_eq(a68_cx_d($1), a68_cx_d($2))");
  C.put("opshorten_lr", "(float)$1");
  C.put("opshorten_llr", "$1");

  C.put("$plus_s_s", "a68_concat(mut, $1, $2)");
  C.put("$plus_s_c", "a68_concat_sc(mut, $1, $2)");
  C.put("$plus_c_s", "a68_concat_cs(mut, $1, $2)");
  C.put("$plus_c_c", "a68_concat_cc(mut, $1, $2)");
  C.put("$times_s_i", "a68_repeat(mut, $1, $2)");
  C.put("$times_i_s", "a68_repeat(mut, $2, $1)");
  C.put("$times_c_i", "a68_repeat_c(mut, $1, $2)");
  C.put("$times_i_c", "a68_repeat_c(mut, $2, $1)");
  List<List<String>> relations = {{"$eq", "eq", "=="},    {"$over$eq", "ne", "!="}, {"$lt", "lt", "<"},
                                  {"$lt$eq", "le", "<="}, {"$gt", "gt", ">"},       {"$gt$eq", "ge", ">="}};
  for (List<String> r : relations) {
    for (int k = 0; k < 2; k++) {
      C.put(r[k] << String("_s_s"), String("a68_compare($1, $2) ") << r[2] << String(" 0"));
    }
  }
  C.put("oplwb_rows", "(int32_t)a68_first_dimension($1)->lwb");
  C.put("opupb_rows", "(int32_t)a68_first_dimension($1)->upb");
  C.put("opelems_rows", "a68_elems($1)");
  C.put("elems_i_rows", "a68_length(a68_dimension($2, $1, $W))");
  C.put("lwb_i_rows", "(int32_t)a68_dimension($2, $1, $W)->lwb");
  C.put("upb_i_rows", "(int32_t)a68_dimension($2, $1, $W)->upb");
  return true;
}

static const bool initialized1 = Operators::initialize1();

// I, RE and IM of the complex mode M with parts in the member PART, made of the modes INTEGER and REAL.
void Operators::complex(String m, String part, String integer, String real) {
  for (String t : List<String>{integer, real}) {
    for (String i : List<String>{"i_", "$plus$times_"}) {
      C.put(i << t << String("_") << t, String("a68_new_cx_")
                                            << part << String("(mut, $D, a68_cx_make($1, $2))"));
    }
  }
  C.put(String("opre_") << m, String("$1->s[0].") << part);
  C.put(String("opim_") << m, String("$1->s[1].") << part);
}

// Whether the standard dyadic operator OP makes a new string or complex number.
bool Operators::makesValue(Node *op) {
  if (Facts::isModuleTag(op->tag)) {
    return false;
  }
  Pack *a = JType::base(op->tag->type)->pack;
  String c = C.get(Facts::mangle(Facts::name(op->tag))
                   << String("_") << g->facts->code(a->type) << String("_") << g->facts->code(a->next->type));
  return c != nullptr &&
         (c.startsWith("a68_concat") || c.startsWith("a68_repeat") || c.startsWith("a68_new_cx"));
}

String Operators::fill(String template_, String a, String b, Node *at) {
  String s = template_.replace("$1", a);
  s = b == nullptr ? s : s.replace("$2", b);
  return s.contains("$W") ? s.replace("$W", g->where(at)) : s;
}

String Operators::standard(String method, String a, String b, Moid *result, Node *at) {
  String c = C.get(method);
  if (method.startsWith("opbin_") && g->a68.options().strict) {
    c = "0";  // as ga68
  }
  if (c == nullptr) {
    throw Unsupported(at, String("operator ") << method);
  }
  if (c.contains("$D")) {
    c = c.replace("$D", String("&") << g->descriptor(result, at));
  }
  return g->temp(g->type(result, at), fill(c, a, b, at));
}

// ------------------------------------------------------------------
// Operators.
// ------------------------------------------------------------------

String Operators::monadic(Node *op, Node *arg, Node *p) {
  if (Facts::isModuleTag(op->tag)) {
    return g->units->callModule(op, {arg}, p);
  }
  Moid *proc = JType::base(op->tag->type);
  Moid *m = proc->pack->type;
  Moid *sema = JType::base(g->a68.modes.SEMA);
  if (JType::base(m) == sema) {
    return semaphore(Facts::name(op->tag), g->unit(arg), p);
  }
  if (JType::base(proc->sub) == sema) {
    return g->temp(g->type(proc->sub, p), String("a68_new_sema(mut, &")
                                              << g->descriptor(proc->sub, p) << String(", ")
                                              << operand(arg, m) << String(")"));
  }
  String method = g->facts->method("op", Facts::name(op->tag), proc);
  if (!C.containsKey(method)) {
    throw Unsupported(p, String("operator ") << method);
  }
  String bound = m == g->a68.modes.ROWS ? g->rows->knownBound(Facts::name(op->tag), arg) : nullptr;
  if (bound != nullptr) {
    return bound;
  }
  return standard(method, operand(arg, m), nullptr, proc->sub, p);
}

// LEVEL, UP or DOWN of the semaphore S.
String Operators::semaphore(String operator_, String s, Node *p) {
  String arguments = s << String(", ") << g->where(p) << String(")");
  if (operator_.equals("LEVEL")) {
    return g->temp(JType::INT, String("a68_level(") << arguments);
  } else if (operator_.equals("UP")) {
    g->line(String("a68_up(") << arguments << String(";"));
  } else if (operator_.equals("DOWN")) {
    g->line(String("a68_down(mut, ") << arguments << String(";"));
  } else {
    throw Unsupported(p, String("operator ") << operator_ << String(" on a semaphore"));
  }
  return nullptr;
}

// The value of the operand ARG of mode M; for ROWS the row that is united.
String Operators::operand(Node *arg, Moid *m) {
  if (m == g->a68.modes.ROWS) {
    Node *s = arg;
    while (s->attribute != Attribute::UNITING && s->sub != nullptr && s->sub->next == nullptr) {
      s = s->sub;
    }
    if (s->attribute != Attribute::UNITING && g->type(g->clauses->mode(s), arg) == JType::ROW) {
      return g->unit(arg);  // the parts of a clause with rows of several modes
    }
    if (s->attribute != Attribute::UNITING || g->type(s->sub->type, arg) != JType::ROW) {
      return g->temp(JType::ROW, g->unit(arg) << String("->s[0].p"));
    }
    return g->unit(s->sub);
  }
  g->type(m, arg);
  return g->adjust(g->unit(arg), Gen::mode(arg), m, arg);
}

String Operators::dyadic(Node *op, Node *lhs, Node *rhs, Node *p) {
  if (Facts::isModuleTag(op->tag)) {
    return g->units->callModule(op, {lhs, rhs}, p);
  }
  Moid *proc = JType::base(op->tag->type);
  Moid *lm = proc->pack->type;
  Moid *rm = proc->pack->next->type;
  String n = Facts::name(op->tag);
  String assigning = Facts::assigningName(n);
  if (assigning != nullptr && JType::of(g->a68, lm) == JType::REF) {
    Moid *m = JType::base(lm)->sub;
    g->type(m, p);
    String name = g->unit(lhs);
    String old = g->units->value(name, lhs, m, p);
    String v = apply(assigning, old, m, g->adjust(g->unit(rhs), Gen::mode(rhs), rm, rhs), rm, m, p);
    g->units->assign(name, g->units->holder(lhs), v, m, p);
    return name;
  }
  if ((n.equals("+=:") || n.equals("PLUSTO")) && JType::of(g->a68, rm) == JType::REF) {
    // s +=: t means t := s + t.
    Moid *m = JType::base(rm)->sub;
    String a = operand(lhs, lm);
    String name = g->unit(rhs);
    String sum = apply("+", a, lm, g->units->value(name, rhs, m, p), m, m, p);
    g->units->assign(name, g->units->holder(rhs), sum, m, p);
    return name;
  }
  String method = Facts::mangle(n) << String("_") << g->facts->code(lm) << String("_") << g->facts->code(rm);
  if (rm == g->a68.modes.ROWS && !C.containsKey(method)) {
    throw Unsupported(p, String("operator ") << method);
  }
  String a = operand(lhs, lm);
  String b = operand(rhs, rm);
  return apply(n, a, lm, b, rm, proc->sub, p);
}

// x op:= y for the direct variable X.
void Operators::assignDirect(Node *formula, Tag *x) {
  Node *op = formula->sub->next;
  Moid *proc = JType::base(op->tag->type);
  Moid *m = JType::base(proc->pack->type)->sub;
  Moid *rm = proc->pack->next->type;
  Node *rhs = op->next;
  String old = g->load(x, formula);
  String b = g->adjust(g->unit(rhs), Gen::mode(rhs), rm, rhs);
  g->store(x, apply(g->facts->assigningOperator(formula), old, m, b, rm, m, formula), formula);
}

// a[i] op:= y for an element of a primitive mode, without making the name
// of the element; the new value.
String Operators::assignElement(Node *formula) {
  Node *lhs = formula->sub;
  Node *op = lhs->next;
  Node *rhs = op->next;
  Moid *proc = JType::base(op->tag->type);
  Moid *m = JType::base(proc->pack->type)->sub;
  Moid *rm = proc->pack->next->type;
  JType t = g->type(m, formula);
  String place = g->rows->place(Facts::strip(lhs), t);
  String old = g->temp(t, place);
  String b = g->adjust(g->unit(rhs), Gen::mode(rhs), rm, rhs);
  String v = apply(g->facts->assigningOperator(formula), old, m, b, rm, m, formula);
  g->line(place << String(" = ") << v << String(";"));
  return v;
}

// Whether P is x OF p op:= y for a field of a primitive mode or a row
// and a standard assigning operator.
bool Operators::isFieldAssigning(Node *p) {
  if (p->attribute != Attribute::FORMULA || g->facts->assigningOperator(p) == nullptr ||
      !g->units->isFieldOfName(Facts::strip(p->sub))) {
    return false;
  }
  JType t = JType::of(g->a68, JType::base(JType::base(p->sub->next->tag->type)->pack->type)->sub);
  return t.isPrimitive() || t == JType::ROW;
}

// x OF p op:= y without making the name of the field; the new value.
String Operators::assignField(Node *formula) {
  Node *lhs = Facts::strip(formula->sub);
  Node *op = formula->sub->next;
  Node *rhs = op->next;
  Moid *proc = JType::base(op->tag->type);
  Moid *m = JType::base(proc->pack->type)->sub;
  Moid *rm = proc->pack->next->type;
  JType t = g->type(m, formula);
  String struct_ = g->units->structure(lhs);
  String place = struct_ << String("->s[") << Facts::fieldIndex(lhs) << String("]");
  String old = g->temp(t, place << String(".") << CGen::member(t));
  String b = g->adjust(g->unit(rhs), Gen::mode(rhs), rm, rhs);
  String v = apply(g->facts->assigningOperator(formula), old, m, b, rm, m, formula);
  g->line(t.isPrimitive() ? place << String(".") << CGen::member(t) << String(" = ") << v << String(";")
                          : String("a68_store(mut, ")
                                << struct_ << String(", &") << place << String(", ") << v << String(");"));
  return v;
}

String Operators::apply(String n, String a, Moid *am, String b, Moid *bm, Moid *result, Node *at) {
  if (result == am && n.equals("+") && am == g->a68.modes.STRING && at->attribute == Attribute::FORMULA &&
      JType::of(g->a68, JType::base(at->sub->next->tag->type)->pack->type) == JType::REF) {
    // s +:= t: the new string has room for more.
    return g->temp(JType::ROW, String("a68_append")
                                   << (JType::base(bm) == g->a68.modes.CHAR ? "_c" : "") << String("(mut, ")
                                   << a << String(", ") << b << String(")"));
  }
  if (JType::base(am) == JType::base(bm)) {
    String c = common(n, JType::of(g->a68, am), JType::base(am));
    if (c != nullptr) {
      return g->temp(g->type(result, at), fill(c, a, b, at));
    }
  }
  return standard(Facts::mangle(n) << String("_") << g->facts->code(am) << String("_") << g->facts->code(bm),
                  a, b, result, at);
}

// The operator N on two operands of the primitive mode M, or null.
String Operators::common(String n, JType t, Moid *m) {
  if (!t.isPrimitive()) {
    return nullptr;
  }
  bool bits = g->facts->isBits(m);
  bool real = t == JType::FLOAT || t == JType::DOUBLE;
  String relation;
  if (n.equals("=") || n.equals("EQ")) {
    relation = "==";
  } else if (n.equals("/=") || n.equals("NE")) {
    relation = "!=";
  } else if (n.equals("<") || n.equals("LT")) {
    relation = "<";
  } else if (n.equals("<=") || n.equals("LE")) {
    relation = "<=";
  } else if (n.equals(">") || n.equals("GT")) {
    relation = ">";
  } else if (n.equals(">=") || n.equals("GE")) {
    relation = ">=";
  } else {
    relation = nullptr;
  }
  if (relation != nullptr) {
    if (t == JType::BOOL && !relation.equals("==") && !relation.equals("!=")) {
      return nullptr;
    }
    if (bits && relation.equals("<=")) {
      return "($1 | $2) == $2";  // a subset
    }
    if (bits && relation.equals(">=")) {
      return "($1 | $2) == $1";
    }
    String u = !bits ? "" : t == JType::LONG ? "(uint64_t)" : "(uint32_t)";
    return u << String("$1 ") << relation << String(" ") << u << String("$2");
  }
  if (bits || t == JType::BOOL) {
    if (n.equals("AND") || n.equals("&")) {
      return "$1 & $2";
    } else if (n.equals("OR")) {
      return "$1 | $2";
    } else if (n.equals("XOR")) {
      return "$1 ^ $2";
    } else {
      return nullptr;
    }
  }
  if (real) {
    if (n.equals("+") || n.equals("-") || n.equals("*") || n.equals("/")) {
      return String("$1 ") << n << String(" $2");
    } else {
      return nullptr;
    }
  }
  if (m == g->a68.modes.CHAR) {
    return nullptr;
  }
  String function;
  if (n.equals("+")) {
    function = "add";
  } else if (n.equals("-")) {
    function = "sub";
  } else if (n.equals("*")) {
    function = "mul";
  } else if (n.equals("%") || n.equals("OVER")) {
    function = "over";
  } else if (n.equals("%*") || n.equals("MOD")) {
    function = "mod";
  } else {
    function = nullptr;
  }
  if (function == nullptr) {
    return nullptr;
  }
  String narrow = m == g->a68.modes.SHORT_INT         ? "(int16_t)"
                  : m == g->a68.modes.SHORT_SHORT_INT ? "(int8_t)"
                                                      : "";
  return narrow << String("a68_") << function << (t == JType::LONG ? "_l" : "_i") << String("($1, $2)");
}

// ------------------------------------------------------------------
// Constants and procedures.
// ------------------------------------------------------------------

// The procedures of the module POSIX in the runtime.
static const Set<String> POSIX = {"argc",  "argv",  "errno",  "fclose",    "fconnect", "fcreate", "fgetc",
                                  "fgets", "fopen", "fputc",  "fputs",     "fsize",    "getchar", "getenv",
                                  "gets",  "lseek", "perror", "posixexit", "putchar",  "puts",    "strerror"};

void Operators::checkPosix(String name, Node *at) {
  if (!POSIX.contains(name)) {
    throw Unsupported(at, String("the standard procedure ") << name);
  }
}

// A constant. The runtime of the JVM back end has their values.
String Operators::identifier(Node *p) {
  Tag *t = p->tag;
  if (Facts::isModuleTag(t)) {
    return g->temp(g->type(t->type, p), g->modules->value(t, p) << String("(mut)"));
  }
  String name = Facts::mangle(Facts::name(t));
  if (g->type(t->type, p) == JType::PROC) {
    return procedure(t, name, p);
  }
  if (t->moif == nullptr || !POSIX.contains(name)) {
    Value v = standardConstant(t->moif != nullptr, name);
    if (!v.isNull()) {
      return CGen::constant(v);
    }
    // Not a constant of a primitive mode.
  }
  throw Unsupported(p, String("the standard identifier ") << name);
}

String Operators::call(Node *id, const List<Node *> &args, Node *p) {
  if (Facts::isModuleTag(id->tag)) {
    return g->units->callModule(id, args, p);
  }
  String name = Facts::mangle(Facts::name(id->tag));
  if (id->tag->moif != nullptr) {
    if (name.equals("puts")) {
      puts(args.get(0));
      return nullptr;
    }
    checkPosix(name, p);
    StringBuilder call = StringBuilder("a68_posix_").append(name).append("(mut");
    for (int i = 0; i < args.size(); i++) {
      call.append(", ").append(value(id, args, i));
    }
    call.append(')');
    JType result = g->type(JType::base(id->tag->type)->sub, p);
    if (result == JType::VOID) {
      g->line(call << String(";"));
      return nullptr;
    }
    return g->temp(result, call.toString());
  }
  JType t = g->type(JType::base(id->tag->type)->sub, p);
  String f = function(name, t, args.isEmpty() ? nullptr : value(id, args, 0));
  if (f == nullptr) {
    throw Unsupported(p, String("the standard procedure ") << name);
  }
  return g->temp(t, f);
}

// A call of the standard procedure NAME, which yields a real of type T, or null.
String Operators::function(String name, JType t, String x) {
  String n = name;
  for (String prefix : {String("longlong"), String("long"), String("word")}) {
    if (n.startsWith(prefix)) {
      n = n.substring(prefix.length());
      break;
    }
  }
  bool single = t == JType::FLOAT;
  if (x == nullptr) {
    return !n.equals("random") ? nullptr
           : single            ? "(float)a68_rand() / 2147483648.0f"
                               : "a68_rand() / 2147483648.0";
  }
  String c;
  if (n.equals("sqrt") || n.equals("exp") || n.equals("sin") || n.equals("cos") || n.equals("tan")) {
    c = n;
  } else if (n.equals("ln")) {
    c = "log";
  } else if (n.equals("log")) {
    c = "log10";
  } else if (n.equals("arcsin")) {
    c = "asin";
  } else if (n.equals("arccos")) {
    c = "acos";
  } else if (n.equals("arctan")) {
    c = "atan";
  } else {
    c = nullptr;
  }
  return c == nullptr ? nullptr : (single ? "(float)" : "") << c << String("(") << x << String(")");
}

// The standard procedure T as a value: a function that calls it.
String Operators::procedure(Tag *t, String name, Node *at) {
  Moid *mode = JType::base(t->type);
  JType result = g->type(mode->sub, at);
  StringBuilder parameters;
  StringBuilder names;
  int n = 0;
  for (Pack *z = mode->pack; z != nullptr; z = z->next, n++) {
    parameters.append(", ").append(CGen::declarator(g->type(z->type, at), String("x") << n));
    names.append(", x").append(n);
  }
  String call;
  if (t->moif != nullptr) {
    checkPosix(name, at);
    call = String("a68_posix_") << name << String("(mut") << names << String(")");
  } else {
    call = n > 1 ? nullptr : function(name, result, n == 0 ? nullptr : "x0");
  }
  if (call == nullptr) {
    throw Unsupported(at, String("the standard procedure ") << name << String(" as a value"));
  }
  g->define(String("std_") << name, CGen::declarator(result, String("std_") << name)
                                        << String("(a68_mut *mut, a68_obj *env") << parameters
                                        << String(") {\n  ") << (result == JType::VOID ? "" : "return ")
                                        << call << String(";\n}\n"));
  return g->temp(JType::PROC, String("a68_proc(mut, (void *)std_") << name << String(", 0)"));
}

String Operators::value(Node *id, const List<Node *> &args, int i) {
  Pack *z = JType::base(id->tag->type)->pack;
  for (int k = 0; k < i; k++) {
    z = z->next;
  }
  Node *a = args.get(i);
  return g->adjust(g->unit(a), Gen::mode(a), z->type, a);
}

// puts of a string denotation, or of a character.
void Operators::puts(Node *arg) {
  Node *s = Facts::strip(arg);
  if (s->attribute == Attribute::ROWING) {
    s = Facts::strip(s->sub);
    if (s->attribute != Attribute::DENOTATION && s->attribute != Attribute::ROW_CHAR_DENOTATION) {
      if (JType::base(Gen::mode(s)) == g->a68.modes.CHAR) {
        g->line(String("a68_puts_char(") << g->unit(s) << String(");"));
        return;
      }
    }
  }
  Value v;
  switch (s->attribute) {
    case DENOTATION:
    case ROW_CHAR_DENOTATION: v = g->facts->denotationValue(s); break;
    default: v = Value(); break;
  }
  bool character = JType::base(Gen::mode(s)) == g->a68.modes.CHAR;
  if (v.isNull()) {
    g->line(String("a68_posix_puts(mut, ") << g->unit(arg) << String(");"));
    return;
  }
  String text;
  if (v.kind == Value::TEXT) {
    text = Utf8::encode(v.text);
  } else if (v.kind == Value::INT && character) {
    text = Utf8::encode(List<int>{v.i});
  } else {
    throw InternalError("puts");
  }
  g->line(String("a68_puts(") << CGen::quote(text) << String(", ") << text.length() << String(");"));
}

}  // namespace a68c
