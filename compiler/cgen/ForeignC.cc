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
  StringBuilder values;
  int n = 0;
  for (Pack *z = m->pack; z != nullptr; z = z->next, n++) {
    Moid *t = JType::base(z->type);
    String x = String("x") << n;
    parameters.append(", ").append(CGen::declarator(g->type(t, p), x));
    String separator = n == 0 ? "" : ", ";
    if (t == g->a68.modes.STRING) {
      types.append(separator).append("uint32_t *, size_t, size_t");
      before.append("  ").append(x).append(" = a68_foreign_text(mut, ").append(x).append(");\n");
      values.append(separator)
          .append("(uint32_t *)a68_elem_at(")
          .append(x)
          .append(", 0, 4), (size_t)a68_length(a68_first_dimension(")
          .append(x)
          .append(")), (size_t)((int64_t)a68_first_dimension(")
          .append(x)
          .append(")->stride * 4)");
    } else if (t->attribute == Attribute::REF_SYMBOL) {
      types.append(separator).append(pointer(t, p));
      values.append(separator)
          .append(x)
          .append(" ? (")
          .append(pointer(t, p))
          .append(")a68_at(")
          .append(x)
          .append(", ")
          .append(g->where(p))
          .append(") : 0");
    } else {
      types.append(separator).append(ctype(t, p));
      values.append(separator).append('(').append(ctype(t, p)).append(')').append(x);
    }
  }
  bool text = yield == g->a68.modes.STRING;
  if (text) {
    types.append(n == 0 ? "" : ", ").append("uint32_t **, size_t *");
    values.append(n == 0 ? "" : ", ").append("&text, &length");
    before.append("  uint32_t *text = 0;\n  size_t length = 0;\n");
  }
  bool ref = yield->attribute == Attribute::REF_SYMBOL;
  String type = text ? "void " : ref ? pointer(yield, p) : ctype(yield, p) << String(" ");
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
  if (text) {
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
  }
  throw Unsupported(at, "this mode in a formal hole for C");
}

}  // namespace a68c
