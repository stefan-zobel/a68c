// C++ port of a68j's JType.java: the representation of modes.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/JType.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "front/All.h"
#include "mid/All.h"

namespace a68c {

const char *JType::name() const {
  static const char *const names[] = {"VOID", "BOOL", "INT",    "LONG",  "FLOAT", "DOUBLE",
                                      "REF",  "ROW",  "STRUCT", "UNION", "PROC",  "OBJECT"};
  return names[kind];
}

Moid *JType::base(Moid *m) {
  int guard = 0;
  while (m != nullptr && m->equivalentMode != nullptr && m->equivalentMode != m && guard++ < 1000) {
    m = m->equivalentMode;
  }
  return m;
}

int JType::unionTag(Gen *g, Moid *m) {
  m = base(m);
  if (m != nullptr && m->attribute == Attribute::FLEX_SYMBOL) {
    m = base(m->sub);
  }
  if (m == nullptr) {
    return 0;
  }
  // Mode numbers differ between compilations, so a value united in a module
  // would not conform in a program using it: the number is a hash of the
  // structure of the mode instead (non-negative; -1 marks the uninitialised
  // union of a generator).
  List<Moid *> path;
  String key = structuralKey(g, m, path);
  if (std::getenv("A68J_DEBUG_UNION") != nullptr) {
    std::fprintf(stderr, "union tag %d %s\n", key.hashCode() & 0x7fffffff, key.str().c_str());
  }
  return key.hashCode() & 0x7fffffff;
}

String JType::structuralKey(Gen *g, Moid *m, List<Moid *> &path) {
  m = base(m);
  if (m == nullptr) {
    return "void";
  }
  for (int i = 0; i < path.size(); i++) {
    if (path.get(i) == m) {
      return String("^") << (path.size() - i);
    }
  }
  if (m == g->a68.modes.VOID) {
    return "void";
  }
  String c = Intrinsics::code(g, m);
  if (!c.equals("row") && !c.equals("ref") && !c.equals("struct") && !c.equals("union") &&
      !c.equals("proc") && !c.equals("x")) {
    return c;
  }
  path.add(m);
  StringBuilder sb;
  switch (m->attribute) {
    case Attribute::FLEX_SYMBOL: sb.append("flex(").append(structuralKey(g, m->sub, path)).append(')'); break;
    case Attribute::ROW_SYMBOL:
      sb.append("row").append(m->dim).append('(').append(structuralKey(g, m->sub, path)).append(')');
      break;
    case Attribute::REF_SYMBOL: sb.append("ref(").append(structuralKey(g, m->sub, path)).append(')'); break;
    case Attribute::STRUCT_SYMBOL: {
      sb.append("struct(");
      for (Pack *z = m->pack; z != nullptr; z = z->next) {
        sb.append(structuralKey(g, z->type, path)).append(' ').append(z->text).append(',');
      }
      sb.append(')');
      break;
    }
    case Attribute::UNION_SYMBOL: {
      std::vector<std::string> l;
      for (Pack *z = m->pack; z != nullptr; z = z->next) {
        l.push_back(structuralKey(g, z->type, path).str());
      }
      // The order of bytes, as the order of strings in Java.
      std::sort(l.begin(), l.end(), [](const std::string &a, const std::string &b) {
        return String(a).compareTo(String(b)) < 0;
      });
      sb.append("union(");
      for (size_t i = 0; i < l.size(); i++) {
        sb.append(i == 0 ? "" : ",").append(l[i]);
      }
      sb.append(')');
      break;
    }
    case Attribute::PROC_SYMBOL: {
      sb.append("proc(");
      for (Pack *z = m->pack; z != nullptr; z = z->next) {
        sb.append(structuralKey(g, z->type, path)).append(',');
      }
      sb.append(')').append(structuralKey(g, m->sub, path));
      break;
    }
    // Independent of the stropping regime the mode was written in.
    default:
      sb.append(MoidsToString::moidToString(g->a68, m, 1 << 20, nullptr)
                    .toLowerCase()
                    .replace("_", "")
                    .replace(" ", ""));
      break;
  }
  path.removeLast();
  return sb.toString();
}

JType JType::of(A68 &a68, Moid *m) {
  m = base(m);
  if (m == nullptr) {
    return VOID;
  }
  Modes &md = a68.modes;
  if (m == md.VOID) {
    return VOID;
  }
  if (m == md.BOOL) {
    return BOOL;
  }
  if (m == md.CHAR || m == md.INT || m == md.SHORT_INT || m == md.SHORT_SHORT_INT || m == md.BITS ||
      m == md.SHORT_BITS || m == md.SHORT_SHORT_BITS || m == md.FILE || m == md.CHANNEL) {
    return INT;
  }
  if (m == md.LONG_INT || m == md.LONG_LONG_INT || m == md.LONG_BITS || m == md.LONG_LONG_BITS ||
      m == md.WORD_INT || m == md.WORD_BITS) {
    return LONG;
  }
  if (m == md.REAL) {
    return FLOAT;
  }
  if (m == md.LONG_REAL || m == md.LONG_LONG_REAL || m == md.WORD_REAL) {
    return DOUBLE;
  }
  Attribute a = m->attribute;
  if (a == Attribute::REF_SYMBOL) {
    return REF;
  }
  if (a == Attribute::ROW_SYMBOL || a == Attribute::FLEX_SYMBOL) {
    return ROW;
  }
  if (a == Attribute::STRUCT_SYMBOL) {
    return STRUCT;
  }
  if (a == Attribute::UNION_SYMBOL) {
    return UNION;
  }
  if (a == Attribute::PROC_SYMBOL) {
    return PROC;
  }
  return OBJECT;
}

}  // namespace a68c
