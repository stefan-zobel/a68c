// C++ port of the parts of a68j's Intrinsics.java that the C back end uses:
// names and keys of the tags of the standard environment and of modules.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/Intrinsics.h"

#include <algorithm>

#include "front/All.h"
#include "mid/All.h"
#include "support/Sha256.h"

namespace a68c {
namespace Intrinsics {

String name(Tag *t) {
  return t->node != nullptr && t->node->info != nullptr ? t->node->info->symbol : String("?");
}

bool isModuleTag(Tag *t) {
  return t->moif != nullptr && !String("POSIX").equals(t->moif->name);
}

const List<String> BUNDLED_MODULES = {"LISTS", "HASHMAPS", "GENIETRANSPUT", "GENIEFORMATS",
                                      "TEXTS", "REGEX",    "BIGINTS",       "BIGDECIMALS",
                                      "FILES", "TIMES",    "MATH"};

String moduleClass(String module) {
  String n = module.substring(0, 1).toUpperCase() << module.substring(1).toLowerCase();
  if (module.equals("STANDARD") || module.equals("TRANSPUT")) {
    return String("a68j.lib.") << n;
  }
  return BUNDLED_MODULES.contains(module) ? String("a68j.lib.") << n : n;
}

String ludeClass(String module) {
  if (module.equals("STANDARD") || module.equals("TRANSPUT") || module.equals("POSIX")) {
    return nullptr;
  }
  return moduleClass(module);
}

// The depth to which a key describes a mode; further down a mode is "?".
static const int KEY_DEPTH = 12;
// A description of a mode longer than this is replaced by its digest.
static const int KEY_LIMIT = 256;

static String modeKey(Gen *g, Moid *m, int depth);

// "#" and the SHA-256 of the description D in hexadecimal.
static String digest(String d) {
  return String("#") << hex(sha256(d));
}

// The strings L, joined by commas.
static String join(const List<String> &l) {
  StringBuilder sb;
  for (int i = 0; i < l.size(); i++) {
    sb.append(i == 0 ? "" : ",").append(l.get(i));
  }
  return sb.toString();
}

static String describeMode(Gen *g, Moid *m, int depth) {
  if (m->attribute == Attribute::FLEX_SYMBOL) {
    m = JType::base(m->sub);
  }
  String c = code(g, m);
  if (c.equals("row")) {
    return String("row") << m->dim << "(" << modeKey(g, m->sub, depth + 1) << ")";
  } else if (c.equals("ref")) {
    return String("ref(") << modeKey(g, m->sub, depth + 1) << ")";
  } else if (c.equals("struct")) {
    List<String> l;
    // With the field names: modes that differ only in them are different
    // modes (e.g. the modes of the module Lists).
    for (Pack *z = m->pack; z != nullptr; z = z->next) {
      l.add(modeKey(g, z->type, depth + 1) << (z->text != nullptr ? String(" ") << z->text : String("")));
    }
    return String("struct(") << join(l) << ")";
  } else if (c.equals("union")) {
    List<String> l;
    for (Pack *z = m->pack; z != nullptr; z = z->next) {
      l.add(modeKey(g, z->type, depth + 1));
    }
    std::sort(l.begin(), l.end(), [](const String &a, const String &b) { return a.compareTo(b) < 0; });
    return String("union(") << join(l) << ")";
  } else if (c.equals("proc")) {
    List<String> l;
    for (Pack *z = m->pack; z != nullptr; z = z->next) {
      l.add(modeKey(g, z->type, depth + 1));
    }
    return String("proc(") << join(l) << ")" << modeKey(g, m->sub, depth + 1);
  } else if (c.equals("x")) {
    return JType::of(g->a68, m) == JType::VOID ? String("void") : String("x") << m->number;
  } else {
    return c;
  }
}

static String modeKey(Gen *g, Moid *m, int depth) {
  m = JType::base(m);
  if (m == nullptr) {
    return "void";
  }
  if (depth > KEY_DEPTH) {
    return "?";
  }
  if (!g->modeKeys.containsKey(m)) {
    g->modeKeys.put(m, List<String>(KEY_DEPTH + 1));
  }
  if (g->modeKeys.at(m).get(depth) == nullptr) {
    String d = describeMode(g, m, depth);
    g->modeKeys.at(m).set(depth, d.length() > KEY_LIMIT ? digest(d) : d);
  }
  return g->modeKeys.at(m).get(depth);
}

// Whether C is a letter or a digit (of ISO-8859-1).
static bool isLetterOrDigit(jchar c) {
  return CType::isAlpha(c) || CType::isDigit(c) || c == 0xaa || c == 0xb5 || c == 0xba ||
         (c >= 0xc0 && c != 0xd7 && c != 0xf7);
}

// C in lower case (of ISO-8859-1).
static jchar toLowerCase(jchar c) {
  if (CType::isUpper(c) || (c >= 0xc0 && c <= 0xde && c != 0xd7)) {
    return static_cast<jchar>(c + 0x20);
  }
  return c;
}

String moduleKey(Gen *g, Tag *t) {
  String n = name(t);
  jchar first = n.charAt(0);
  bool upper = CType::isUpper(first) || (first >= 0xc0 && first <= 0xde && first != 0xd7);
  return (upper ? String("op$") : String("")) << mangle(n) << " " << modeKey(g, t->type, 0);
}

String code(Gen *g, Moid *m) {
  m = JType::base(m);
  Modes &md = g->a68.modes;
  if (m == md.INT)
    return "i";
  if (m == md.SHORT_INT)
    return "si";
  if (m == md.SHORT_SHORT_INT)
    return "ssi";
  if (m == md.LONG_INT)
    return "li";
  if (m == md.LONG_LONG_INT)
    return "lli";
  if (m == md.WORD_INT)
    return "li";
  if (m == md.BITS)
    return "bi";
  if (m == md.SHORT_BITS)
    return "sbi";
  if (m == md.SHORT_SHORT_BITS)
    return "ssbi";
  if (m == md.LONG_BITS || m == md.WORD_BITS)
    return "lbi";
  if (m == md.LONG_LONG_BITS)
    return "llbi";
  if (m == md.REAL)
    return "r";
  if (m == md.LONG_REAL || m == md.WORD_REAL)
    return "lr";
  if (m == md.LONG_LONG_REAL)
    return "llr";
  if (m == md.CHAR)
    return "c";
  if (m == md.BOOL)
    return "b";
  if (m == md.STRING || m == md.ROW_CHAR || m == md.FLEX_ROW_CHAR)
    return "s";
  if (m == md.FILE)
    return "file";
  if (m == md.COMPL || m == md.COMPLEX)
    return "cx";
  if (m == md.LONG_COMPL || m == md.LONG_COMPLEX || m == md.WORD_COMPLEX)
    return "lcx";
  if (m == md.LONG_LONG_COMPL || m == md.LONG_LONG_COMPLEX)
    return "llcx";
  if (m == md.ROWS)
    return "rows";
  switch (JType::of(g->a68, m)) {
    case JType::ROW: return "row";
    case JType::REF: return "ref";
    case JType::STRUCT: return "struct";
    case JType::UNION: return "union";
    case JType::PROC: return "proc";
    default: return "x";
  }
}

String method(Gen *g, String prefix, String n, Moid *proc) {
  StringBuilder sb(prefix);
  sb.append(mangle(n));
  for (Pack *z = JType::base(proc)->pack; z != nullptr; z = z->next) {
    sb.append('_').append(code(g, z->type));
  }
  return sb.toString();
}

String mangle(String n) {
  StringBuilder sb;
  for (int i = 0; i < n.length(); i++) {
    jchar c = n.charAt(i);
    if (c == '_' || c == ' ') {
      continue;
    }
    if (isLetterOrDigit(c)) {
      sb.append(toLowerCase(c));
    } else {
      sb.append('$');
      switch (c) {
        case '+': sb.append("plus"); break;
        case '-': sb.append("minus"); break;
        case '*': sb.append("times"); break;
        case '/': sb.append("over"); break;
        case '%': sb.append("pct"); break;
        case '=': sb.append("eq"); break;
        case '<': sb.append("lt"); break;
        case '>': sb.append("gt"); break;
        case ':': sb.append("colon"); break;
        case '~': sb.append("not"); break;
        case '^': sb.append("up"); break;
        case '&': sb.append("and"); break;
        case '|': sb.append("bar"); break;
        default: sb.append(static_cast<int>(c)); break;
      }
    }
  }
  return sb.toString();
}

String assigningName(String n) {
  if (n.equals("PLUSAB"))
    return "+";
  if (n.equals("MINUSAB"))
    return "-";
  if (n.equals("TIMESAB"))
    return "*";
  if (n.equals("DIVAB"))
    return "/";
  if (n.equals("OVERAB"))
    return "%";
  if (n.equals("MODAB"))
    return "%*";
  return n.endsWith(":=") && !n.equals(":=") ? n.substring(0, n.length() - 2) : String();
}

bool isElementAssigning(Gen *g, Node *formula) {
  if (Direct::assigningOperator(g, formula) == nullptr) {
    return false;
  }
  Node *dst = GenUnits::strip(formula->sub);
  Moid *m = JType::base(JType::base(formula->sub->next->tag->type)->pack->type)->sub;
  return dst->attribute == Attribute::SLICE &&
         JType::of(g->a68, JType::base(Gen::mode(dst->sub))) == JType::REF &&
         GenRows::isElementAccess(g, dst) && JType::of(g->a68, m).isPrimitive();
}

bool isBits(Gen *g, Moid *m) {
  m = JType::base(m);
  Modes &md = g->a68.modes;
  return m == md.BITS || m == md.SHORT_BITS || m == md.SHORT_SHORT_BITS || m == md.LONG_BITS ||
         m == md.LONG_LONG_BITS || m == md.WORD_BITS;
}

}  // namespace Intrinsics
}  // namespace a68c
