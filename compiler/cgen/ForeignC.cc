// a68c C backend: formal holes that name C functions and variables.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/ForeignC.h"

#include "front/All.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

ForeignC::ForeignC(CGen *g) : g(g) {}

void ForeignC::findCallbacks(Node *p) {
  for (; p != nullptr && !callsBack; p = p->next) {
    if (p->attribute == Attribute::FORMAL_HOLE && p->type != nullptr && !MoidsCheck::isJavaHole(p) &&
        JType::base(p->type)->attribute == Attribute::PROC_SYMBOL) {
      for (Pack *z = JType::base(p->type)->pack; z != nullptr; z = z->next) {
        callsBack |= JType::base(z->type)->attribute == Attribute::PROC_SYMBOL;
      }
    }
    findCallbacks(p->sub);
  }
}

// The value of the formal hole P.
String ForeignC::hole(Node *p) {
  Moid *m = JType::base(p->type);
  if (m->attribute == Attribute::PROC_SYMBOL) {
    return g->temp(JType::PROC, String("a68_proc(mut, (void *)") << caller(p) << String(", 0)"));
  }
  String symbol = Facts::holeText(p);
  if (symbol.startsWith("&")) {
    return name(m->sub, String("&") << variable(ctype(m->sub, p) << String(" "), symbol.substring(1), p), p);
  }
  if (m->attribute == Attribute::REF_SYMBOL) {
    return name(m->sub, variable(pointer(m, p), symbol, p), p);
  }
  if (isStructure(m)) {
    String n = structure(m, p);
    String c = variable(ctype(m, p) << String(" "), symbol, p);
    String v = g->temp(JType::STRUCT, String("a68_zero_struct(mut, &") << g->descriptor(m, p) << String(")"));
    g->line(String("foreign_unpack_") << n << String("(") << v << String(", &") << c << String(");"));
    return v;
  }
  return g->temp(g->type(m, p), result(m, variable(ctype(m, p) << String(" "), symbol, p)));
}

// The name of the C object of mode M at the address POINTER.
String ForeignC::name(Moid *m, String pointer, Node *at) {
  return g->temp(JType::REF, foreignName(m, pointer, at));
}

String ForeignC::foreignName(Moid *m, String pointer, Node *at) {
  return String("a68_foreign_name(mut, ") << pointer << String(", ") << size(m, at) << String(")");
}

String ForeignC::variable(String type, String symbol, Node *at) {
  return declare(type, symbol, "", at);
}

// Declare the C SYMBOL; yields the name for it in the generated code.
// Whether S has the form of a name of C.
static bool isCName(String s) {
  if (s.isEmpty() || CType::isDigit(s.charAt(0))) {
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

String ForeignC::declare(String type, String symbol, String parameters, Node *at) {
  if (!isCName(symbol)) {
    throw Fatal(at, String("'") << symbol << String("' is not the name of a C function or variable"));
  }
  String name = String("c_") << symbols++;
  g->external(String("extern ") << type << name << parameters << String(" __asm__(A68_C_SYMBOL(\"") << symbol
                                << String("\"))"));
  return name;
}

// The C function (mut, env, arguments) that calls the function named by
// the formal hole P.
String ForeignC::caller(Node *p) {
  String known = callers.get(p);
  if (known != nullptr) {
    return known;
  }
  Moid *m = JType::base(p->type);
  Moid *yield = JType::base(m->sub);
  String symbol = Facts::holeText(p);
  StringBuilder types;
  StringBuilder parameters;
  StringBuilder before;
  StringBuilder after;
  StringBuilder values;
  int n = 0;
  // The argument VALUE, a pointer to TYPE into the heap. If the collector can
  // run during the call, because the C code calls procedures or waits
  // (a68_wait), the pointer stays on the stack until its end.
  auto point = [&](String type, String value) -> String {
    if (!callsBack && !g->a68.options().parThreads) {
      return value;
    }
    String a = String("p") << n;
    before.append("  ").append(type).append(" *").append(a).append(" = ").append(value).append(";\n");
    after.append("  a68_in_use(").append(a).append(");\n");
    return a;
  };
  if (yield->attribute == Attribute::PROC_SYMBOL) {
    throw Unsupported(p, "a procedure as the result of a C function");
  }
  for (Pack *z = m->pack; z != nullptr; z = z->next, n++) {
    Moid *t = JType::base(z->type);
    String x = String("x") << n;
    parameters.append(", ").append(CGen::declarator(g->type(t, p), x));
    String separator = n == 0 ? "" : ", ";
    if (t == g->a68.modes.STRING) {
      types.append(separator).append("uint32_t *, size_t, size_t");
      before.append("  ").append(x).append(" = a68_foreign_text(mut, ").append(x).append(");\n");
      values.append(separator)
          .append(point("uint32_t", String("(uint32_t *)a68_elem_at(") << x << String(", 0, 4)")))
          .append(", (size_t)a68_length(a68_first_dimension(")
          .append(x)
          .append(")), (size_t)((int64_t)a68_first_dimension(")
          .append(x)
          .append(")->stride * 4)");
    } else if (isRow(t) && isStructure(t->sub)) {
      // The structures are objects of their own: they are copied to an
      // array of C structures, which is a value, so nothing is copied back.
      String number = structure(t->sub, p);
      String type = String("struct c_struct_") << number;
      String a = String("a") << n;
      String count = String("n") << n;
      String first = String("a68_first_dimension(") << x << String(")");
      types.append(separator).append(type).append(" *, size_t, size_t");
      before.append("  size_t ").append(count).append(" = (size_t)a68_length(").append(first).append(");\n");
      before.append("  ").append(type).append(" *").append(a).append(" = (").append(type);
      before.append(" *)a68_foreign_array(").append(count).append(", sizeof(").append(type).append("), ");
      before.append(g->where(p)).append(");\n");
      before.append("  for (size_t i = 0; i < ")
          .append(count)
          .append("; i++)\n    foreign_pack_")
          .append(number);
      before.append("(*(a68_obj **)a68_elem_at(").append(x).append(", (int64_t)i * ").append(first);
      before.append("->stride, 8), &").append(a).append("[i]);\n");
      values.append(separator)
          .append(a)
          .append(", ")
          .append(count)
          .append(", sizeof(")
          .append(type)
          .append(")");
      after.append("  a68_foreign_free(").append(a).append(");\n");
    } else if (isRow(t)) {
      // As a string: the elements where they are. Those of the short modes
      // and truth values have 4 bytes, of which C uses the first ones.
      String type = ctype(t->sub, p);
      int bytes = g->type(t->sub, p) == JType::LONG || g->type(t->sub, p) == JType::DOUBLE ? 8 : 4;
      String first = String("a68_first_dimension(") << x << String(")");
      types.append(separator).append(type).append(" *, size_t, size_t");
      before.append("  ").append(x).append(" = a68_foreign_row(mut, ").append(x).append(", &");
      before.append(g->elements(t, p)).append(");\n");
      values.append(separator).append(point(type, String("(") << type << String(" *)a68_elem_at(") << x
                                                              << String(", 0, ") << bytes << String(")")));
      values.append(", (size_t)a68_length(").append(first).append("), (size_t)((int64_t)");
      values.append(first).append("->stride * ").append(bytes).append(")");
    } else if (isStructure(t) || (t->attribute == Attribute::REF_SYMBOL && isStructure(t->sub))) {
      // A structure is copied to a C structure, and for a name back from
      // it after the call: the fields of an object are slots.
      bool named = t->attribute == Attribute::REF_SYMBOL;
      String number = structure(named ? t->sub : t, p);
      String type = String("struct c_struct_") << number;
      String a = String("a") << n;
      String guard = named ? String("if (") << x << String(") ") : String("");
      types.append(separator).append(type).append(named ? " *" : "");
      before.append("  ").append(type).append(" ").append(a).append(";\n  ");
      before.append(guard)
          .append("foreign_pack_")
          .append(number)
          .append("(")
          .append(x)
          .append(", &")
          .append(a);
      before.append(");\n");
      if (named) {
        values.append(separator).append(x).append(" ? &").append(a).append(" : 0");
        after.append("  ").append(guard).append("foreign_unpack_").append(number).append("(").append(x);
        after.append(", &").append(a).append(");\n");
      } else {
        values.append(separator).append(a);
      }
    } else if (t->attribute == Attribute::REF_SYMBOL) {
      types.append(separator).append(pointer(t, p));
      values.append(separator).append(
          point(ctype(t->sub, p), String(x) << String(" ? (") << pointer(t, p) << String(")a68_at(") << x
                                            << String(", ") << g->where(p) << String(") : 0")));
    } else if (t->attribute == Attribute::PROC_SYMBOL) {
      String b = String("b") << n;
      types.append(separator).append("void *");
      before.append("  a68_callback ").append(b).append(";\n");
      before.append("  void *e").append(n).append(" = a68_open_callback(&").append(b).append(", &callbacks_");
      before.append(callback(t, p)).append(", ").append(x).append(", ").append(g->where(p)).append(");\n");
      values.append(separator).append("e").append(n);
    } else {
      types.append(separator).append(ctype(t, p));
      values.append(separator).append('(').append(ctype(t, p)).append(')').append(x);
    }
  }
  if (callsBack) {
    before = StringBuilder("  a68_c_call state = a68_begin_c_call();\n").append(before);
    after = StringBuilder("  a68_end_c_call(state);\n").append(after);
  }
  bool text = yield == g->a68.modes.STRING;
  if (text) {
    types.append(n == 0 ? "" : ", ").append("uint32_t **, size_t *");
    values.append(n == 0 ? "" : ", ").append("&text, &length");
    before.append("  uint32_t *text = 0;\n  size_t length = 0;\n");
  }
  bool rowed = isRow(yield);
  bool ref = yield->attribute == Attribute::REF_SYMBOL;
  // The name of a row refers to the elements where the C code has them.
  bool named = ref && isRow(yield->sub);
  int bytes = named ? elementSize(yield->sub->sub, p) : 0;
  if (rowed || named) {
    String element = ctype(named ? yield->sub->sub : yield->sub, p);
    types.append(n == 0 ? "" : ", ").append(element).append(" **, size_t *");
    values.append(n == 0 ? "" : ", ").append("&result, &length");
    before.append("  ").append(element).append(" *result = 0;\n  size_t length = 0;\n");
  }
  bool structured = isStructure(yield);
  String type = text || rowed || named ? "void " : ref ? pointer(yield, p) : ctype(yield, p) << String(" ");
  String c = declare(type, symbol,
                     String("(") << (types.isEmpty() ? String("void") : types.toString()) << String(")"), p);
  String call = c << String("(") << values << String(")");
  JType t = g->type(yield, p);
  String name = String("foreign_") << callers.size();
  StringBuilder sb = StringBuilder(CGen::declarator(t, name))
                         .append("(a68_mut *mut, a68_obj *env")
                         .append(parameters)
                         .append(") {\n")
                         .append(before)
                         .append("  ");
  if (rowed) {
    // The elements are copied; the C code keeps what it yielded.
    sb.append(call).append(";\n").append(after);
    sb.append("  a68_obj *v = a68_foreign_result(mut, &").append(g->elements(yield, p));
    sb.append(", result, length, ").append(g->where(p)).append(");\n");
    sb.append("  for (size_t i = 0; i < length; i++)");
    if (isStructure(yield->sub)) {
      sb.append(" {\n    a68_obj *e = a68_zero_struct(mut, &").append(g->descriptor(yield->sub, p));
      sb.append(");\n    foreign_unpack_").append(structure(yield->sub, p)).append("(e, &result[i]);\n");
      sb.append("    a68_foreign_set(mut, v, (int64_t)i, e);\n  }\n");
    } else {
      JType e = g->type(yield->sub, p);
      String slot = CGen::ctype(e);
      sb.append("\n    *(").append(slot).append(" *)a68_elem_at(v, (int64_t)i, ");
      sb.append(e == JType::LONG || e == JType::DOUBLE ? 8 : 4).append(") = (").append(slot);
      sb.append(")result[i];\n");
    }
    sb.append("  return v");
  } else if (named) {
    sb.append(call).append(";\n").append(after);
    sb.append("  return a68_foreign_row_name(mut, result, length, ").append(bytes).append(", ");
    sb.append(g->where(p)).append(")");
  } else if (structured) {
    String number = structure(yield, p);
    sb.append(type).append("r = ").append(call).append(";\n").append(after);
    sb.append("  a68_obj *v = a68_zero_struct(mut, &").append(g->descriptor(yield, p)).append(");\n");
    sb.append("  foreign_unpack_").append(number).append("(v, &r);\n  return v");
  } else if (!after.isEmpty()) {
    // The value of the call is kept while the structures are copied back.
    if (text || t == JType::VOID) {
      sb.append(call).append(";\n").append(after);
      sb.append(text ? "  return a68_string(mut, (int32_t *)text, (int64_t)length)" : "  return");
    } else {
      sb.append(type).append("r = ").append(call).append(";\n").append(after).append("  return ");
      sb.append(ref ? foreignName(yield->sub, "r", p) : result(yield, "r"));
    }
  } else if (text) {
    sb.append(call).append(";\n  return a68_string(mut, (int32_t *)text, (int64_t)length)");
  } else if (ref) {
    sb.append("return ").append(foreignName(yield->sub, call, p));
  } else {
    sb.append(t == JType::VOID ? "" : "return ").append(t == JType::VOID ? call : result(yield, call));
  }
  g->define(name, sb.append(";\n}\n").toString());
  callers.put(p, name);
  return name;
}

// The C value EXPR as a value of mode M.
String ForeignC::result(Moid *m, String expr) {
  return String("(") << CGen::ctype(JType::of(g->a68, m)) << String(")") << expr;
}

// The C type of a pointer for names of the mode M.
String ForeignC::pointer(Moid *m, Node *at) {
  size(m->sub, at);
  return ctype(m->sub, at) << String(" *");
}

// The size of the elements of a row in the memory of C. Structures, truth
// values and the short modes are stored in another way than in C.
int ForeignC::elementSize(Moid *m, Node *at) {
  Moid *b = JType::base(m);
  auto &modes = g->a68.modes;
  if (isStructure(b)) {
    throw Unsupported(at, "the name of a row of structures as the result of a C function");
  }
  if (b == modes.BOOL || b == modes.SHORT_INT || b == modes.SHORT_SHORT_INT || b == modes.SHORT_BITS ||
      b == modes.SHORT_SHORT_BITS) {
    throw Unsupported(at,
                      "the name of a row of truth values or of a short mode as the result of a C function");
  }
  return size(b, at);
}

// The size of the C objects that names of the mode REF M can refer to.
int ForeignC::size(Moid *m, Node *at) {
  Moid *b = JType::base(m);
  auto &modes = g->a68.modes;
  if (b == modes.INT || b == modes.BITS || b == modes.CHAR || b == modes.REAL) {
    return 4;
  }
  if (b == modes.LONG_INT || b == modes.LONG_LONG_INT || b == modes.LONG_BITS || b == modes.LONG_LONG_BITS ||
      b == modes.LONG_REAL) {
    return 8;
  }
  if (b == modes.STRING) {
    throw Unsupported(at, "the name of a string as the result of a C function");
  }
  if (isStructure(b)) {
    throw Unsupported(at, "the name of a structure as a C variable or as the result of a C function");
  }
  throw Unsupported(at, "a name of this mode in a formal hole for C");
}

// The C type for values of the mode M, which is neither a name nor a string.
String ForeignC::ctype(Moid *m, Node *at) {
  Moid *b = JType::base(m);
  auto &modes = g->a68.modes;
  if (b == modes.VOID) {
    return "void";
  } else if (b == modes.BOOL) {
    return "_Bool";
  } else if (b == modes.INT) {
    return "int32_t";
  } else if (b == modes.SHORT_INT) {
    return "int16_t";
  } else if (b == modes.SHORT_SHORT_INT) {
    return "int8_t";
  } else if (b == modes.LONG_INT || b == modes.LONG_LONG_INT) {
    return "int64_t";
  } else if (b == modes.CHAR || b == modes.BITS) {
    return "uint32_t";
  } else if (b == modes.SHORT_BITS) {
    return "uint16_t";
  } else if (b == modes.SHORT_SHORT_BITS) {
    return "uint8_t";
  } else if (b == modes.LONG_BITS || b == modes.LONG_LONG_BITS) {
    return "uint64_t";
  } else if (b == modes.REAL) {
    return "float";
  } else if (b == modes.LONG_REAL) {
    return "double";
  } else if (isStructure(b)) {
    return String("struct c_struct_") << structure(b, at);
  }
  throw Unsupported(at, "this mode in a formal hole for C");
}

String ForeignC::callback(Moid *m, Node *at) {
  Moid *b = JType::base(m);
  String known = callbacks.get(b);
  if (known != nullptr) {
    return known;
  }
  Moid *yield = JType::base(b->sub);
  bool ref = yield->attribute == Attribute::REF_SYMBOL;
  if (yield->attribute == Attribute::PROC_SYMBOL) {
    throw Unsupported(at, "a procedure as the result of a procedure that C calls");
  }
  if (ref && isStructure(yield->sub)) {
    throw Unsupported(at, "the name of a structure as the result of a procedure that C calls");
  }
  String number = String("") << callbacks.size();
  callbacks.put(b, number);
  StringBuilder types;
  StringBuilder parameters;
  StringBuilder arguments;
  StringBuilder before;
  StringBuilder values;
  StringBuilder after;
  int n = 0;
  for (Pack *z = b->pack; z != nullptr; z = z->next, n++) {
    Moid *t = JType::base(z->type);
    bool name = t->attribute == Attribute::REF_SYMBOL;
    Moid *s = name ? JType::base(t->sub) : t;
    if (t->attribute == Attribute::PROC_SYMBOL) {
      throw Unsupported(at, "a procedure as a parameter of a procedure that C calls");
    }
    String x = String("x") << n;
    String v = String("v") << n;
    JType jt = g->type(t, at);
    String type = isStructure(s) ? ctype(s, at) << String(name ? " *" : " ")
                  : name         ? pointer(t, at)
                                 : ctype(t, at) << String(" ");
    types.append(", ").append(CGen::ctype(jt));
    parameters.append(n == 0 ? "" : ", ").append(type).append(x);
    arguments.append(", ").append(x);
    values.append(", ");
    if (isStructure(s)) {
      // A name refers to a copy, which is copied back after the call.
      String inner = structure(s, at);
      String guard = name ? String("  if (") << x << String(")\n    ") : String("  ");
      String from = String(name ? "" : "&") << x;
      before.append("  a68_obj *")
          .append(v)
          .append(" = ")
          .append(name ? String(x) << String(" ? ") : String(""));
      before.append("a68_zero_struct(mut, &").append(g->descriptor(s, at)).append(")");
      before.append(name ? " : 0" : "").append(";\n").append(guard).append("foreign_unpack_").append(inner);
      before.append("(").append(v).append(", ").append(from).append(");\n");
      values.append(v);
      if (name) {
        after.append(guard).append("foreign_pack_").append(inner).append("(").append(v).append(", ");
        after.append(x).append(");\n");
      }
    } else if (name) {
      // The object can be in the heap, if the C function got it from there.
      before.append("  a68_obj *").append(v).append(" = ").append(foreignName(t->sub, x, at)).append(";\n");
      values.append(v);
      after.append("  a68_in_use(").append(x).append(");\n");
    } else {
      values.append(result(t, x));
    }
  }
  JType r = g->type(yield, at);
  bool none = r == JType::VOID;
  String type = ref ? pointer(yield, at) : ctype(yield, at) << String(" ");
  String list = String("(") << (n == 0 ? String("void") : parameters.toString()) << String(")");
  StringBuilder sb = StringBuilder(type).append("callback_").append(number).append("(int entry");
  sb.append(n == 0 ? "" : ", ").append(parameters).append(") {\n  a68_mut *mut;\n");
  sb.append("  a68_obj *proc = a68_called_back(&callbacks_").append(number).append(", entry, &mut);\n");
  sb.append(before).append("  ").append(none ? String("") : CGen::declarator(r, "r") << String(" = "));
  sb.append("((").append(CGen::ctype(r)).append(" (*)(a68_mut *, a68_obj *").append(types);
  sb.append("))proc->s[0].p)(mut, proc->s[1].p").append(values).append(");\n").append(after);
  if (isStructure(yield)) {
    sb.append("  ").append(type).append("to;\n  foreign_pack_").append(structure(yield, at));
    sb.append("(r, &to);\n  return to;\n");
  } else if (ref) {
    sb.append("  return r ? (").append(type).append(")a68_at(r, ").append(g->where(at)).append(") : 0;\n");
  } else if (!none) {
    sb.append("  return (").append(ctype(yield, at)).append(")r;\n");
  }
  g->external(String("static a68_callbacks callbacks_") << number);
  g->define(String("callback_") << number, sb.append("}\n").toString());
  g->external(String("A68_CALLBACKS(")
              << number << String(", ") << type << String(", ") << list << arguments << String(")"));
  return number;
}

bool ForeignC::isRow(Moid *m) {
  return m != g->a68.modes.STRING && JType::base(m)->attribute == Attribute::ROW_SYMBOL;
}

bool ForeignC::isStructure(Moid *m) {
  return JType::base(m)->attribute == Attribute::STRUCT_SYMBOL;
}

// What cannot be a field of a structure for C, or null.
static const char *badField(A68 &a68, Moid *m) {
  if (m == a68.modes.STRING) {
    return "a string";
  }
  switch (m->attribute) {
    case Attribute::REF_SYMBOL: return "a name";
    case Attribute::PROC_SYMBOL: return "a procedure";
    case Attribute::ROW_SYMBOL:
    case Attribute::FLEX_SYMBOL: return "a row";
    case Attribute::UNION_SYMBOL: return "a united value";
    default: return nullptr;
  }
}

String ForeignC::structure(Moid *m, Node *at) {
  Moid *s = JType::base(m);
  String known = structures.get(s);
  if (known != nullptr) {
    return known;
  }
  // The C structure has the fields in the same order, so the C compiler
  // lays it out as it does for the structure that the C code declares.
  StringBuilder fields;
  StringBuilder pack;
  StringBuilder unpack;
  int i = 0;
  for (Pack *f = s->pack; f != nullptr; f = f->next, i++) {
    Moid *t = JType::base(f->type);
    const char *bad = badField(g->a68, t);
    if (bad != nullptr) {
      throw Unsupported(at, String("a field that is ") << bad << String(" in a structure for C"));
    }
    String type = ctype(t, at);
    String field = String("f") << i;
    String slot = String("x->s[") << i << String("].") << CGen::member(g->type(t, at));
    fields.append(" ").append(type).append(" ").append(field).append(";");
    if (isStructure(t)) {
      String inner = structure(t, at);
      String part = String("((a68_obj *)") << slot << String(", &");
      pack.append("  foreign_pack_").append(inner).append(part).append("to->").append(field).append(");\n");
      unpack.append("  foreign_unpack_")
          .append(inner)
          .append(part)
          .append("from->")
          .append(field)
          .append(");\n");
    } else {
      pack.append("  to->").append(field).append(" = (").append(type).append(")").append(slot).append(";\n");
      unpack.append("  ")
          .append(slot)
          .append(" = ")
          .append(result(t, String("from->") << field))
          .append(";\n");
    }
  }
  String number = String("") << structures.size();
  structures.put(s, number);
  String type = String("struct c_struct_") << number;
  g->external(type << String(" {") << fields << String(" }"));
  g->define(String("foreign_pack_") << number, String("void foreign_pack_")
                                                   << number << String("(a68_obj *x, ") << type
                                                   << String(" *to) {\n") << pack << String("}\n"));
  g->define(String("foreign_unpack_") << number, String("void foreign_unpack_")
                                                     << number << String("(a68_obj *x, const ") << type
                                                     << String(" *from) {\n") << unpack << String("}\n"));
  return number;
}

}  // namespace a68c
