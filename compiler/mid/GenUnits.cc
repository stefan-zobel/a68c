// a68j JVM backend: units (reference: a68-low-units.cc).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/GenUnits.h"

#include "front/All.h"
#include "support/Utf8.h"
#include "mid/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

namespace GenUnits {

static Value integral(JType t, long long v);
static long long parseUnsignedLong(String s, int radix);

// Whether C is white space, as Character.isWhitespace of Java says for the
// characters below 256.
static bool isWhitespace(jchar c) {
  return (c >= 9 && c <= 13) || (c >= 28 && c <= 32);
}

// The value of the hexadecimal digit C, or -1.
static int hexDigit(jchar c) {
  return CType::isDigit(c)      ? c - '0'
         : c >= 'a' && c <= 'f' ? c - 'a' + 10
         : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                : -1;
}
static void collectParameters(Node *p, const List<Node *> &out);

// ------------------------------------------------------------------
// Helpers shared by the generators.
// ------------------------------------------------------------------

// Whether the unit P yields a value that needs no copy when it is bound
// to an identity or a parameter: the value of an identity or parameter
// of a row, structure or union mode (Gen#valueConsts), or a slice or
// field of one. No name refers to such a value and nothing changes it,
// and the identity or parameter it goes to cannot change it either, so
// sharing it cannot be observed.
bool ownedValue(Gen *g, Node *p) {
  Node *s = strip(p);
  while (s != nullptr) {
    switch (s->attribute) {
      case IDENTIFIER: {
        return s->tag != nullptr && g->valueConsts.contains(s->tag);
      } break;
      case SLICE: s = strip(s->sub); break;
      case SELECTION: s = strip(s->sub->next); break;
      default: {
        return false;
      } break;
    }
  }
  return false;
}

// Whether the unit P yields a new value that nothing else refers to: a
// display (GenRows#collateral makes a new row or structure of copies
// of the values of its units, or of new values) or a string denotation
// (Row#ofString). Wherever such a value goes it needs no copy:
// Rt.copyValue would make a second new value and drop the first. This
// saves 6 bytes of code for each string or row in a display
// (docs/optimizations.md, section 12) and the time of the copy.
bool freshValue(Node *p) {
  Node *s = p;
  while (s != nullptr && s->sub != nullptr && s->sub->next == nullptr &&
         (s->attribute == Attribute::UNIT || s->attribute == Attribute::TERTIARY ||
          s->attribute == Attribute::SECONDARY || s->attribute == Attribute::PRIMARY ||
          s->attribute == Attribute::ENCLOSED_CLAUSE)) {
    s = s->sub;
  }
  if (s == nullptr) {
    return false;
  }
  if (s->attribute == Attribute::DENOTATION) {
    Node *d = s->sub;
    while (d != nullptr && d->next != nullptr) {
      d = d->next;
    }
    s = d;
  }
  return s != nullptr &&
         (s->attribute == Attribute::COLLATERAL_CLAUSE || s->attribute == Attribute::ROW_CHAR_DENOTATION);
}

// The innermost node below wrappers (UNIT, TERTIARY, SECONDARY, PRIMARY, ENCLOSED_CLAUSE...).
Node *strip(Node *p) {
  while (p != nullptr && p->sub != nullptr && p->sub->next == nullptr &&
         (p->attribute == Attribute::UNIT || p->attribute == Attribute::TERTIARY ||
          p->attribute == Attribute::SECONDARY || p->attribute == Attribute::PRIMARY)) {
    p = p->sub;
  }
  return p;
}

// collect_call_arguments: the UNITs below P.
void collectArguments(Node *p, const List<Node *> &args) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute == Attribute::UNIT) {
      args.add(p);
    } else {
      collectArguments(p->sub, args);
    }
  }
}

// ------------------------------------------------------------------
// Units.
// ------------------------------------------------------------------

// The value of the denotation P in the representation of its mode: a
// number of 32 bits (INT, CHAR, BITS and the shorter modes), a number of 64
// bits, a single or double real or a truth value, a text for a STRING or
// [] CHAR, or nothing for EMPTY. Also used for the constants of a display
// (Tables).
Value denotationValue(Gen *g, Node *p) {
  Node *d = p;
  if (p->attribute == DENOTATION) {
    d = p->sub;
    while (d->next != nullptr) {
      d = d->next;
    }
  }
  Moid *m = p->type != nullptr ? p->type : d->type;
  String s = d->info->symbol;
  JType t = JType::of(g->a68, m);
  switch (d->attribute) {
    case TRUE_SYMBOL: return Value::ofBool(true);
    case FALSE_SYMBOL: return Value::ofBool(false);
    case EMPTY_SYMBOL: return Value();
    case INT_DENOTATION: {
      long long v = parseUnsignedLong(s.replace(" ", ""), 10);
      return integral(t, v);
    }
    case BITS_DENOTATION: {
      String x = s.replace(" ", "");
      int r = x.toLowerCase().indexOf('r');
      bool ok;
      int radix = Integer::parseInt(x.substring(0, r), ok);
      if (!ok) {
        throw InternalError(String("radix ") << x);
      }
      long long v = parseUnsignedLong(x.substring(r + 1), radix);
      return integral(t, v);
    }
    case REAL_DENOTATION: {
      String x = s.replace(" ", "").replace('\\', 'e').replace('E', 'e');
      if (x.startsWith(".")) {
        x = String("0") << x;
      }
      if (t == JType::FLOAT) {
        // As C: the denotation is converted to float directly.
        return Value::ofFloat(std::strtof(x.str().c_str(), nullptr));
      }
      return Value::ofDouble(std::strtod(x.str().c_str(), nullptr));
    }
    case ROW_CHAR_DENOTATION: {
      List<int> text = processBreaks(s);
      if (t == JType::INT) {
        return Value::ofInt(text.isEmpty() ? 0 : text.get(0));
      }
      return Value::ofText(text);
    }
    default: throw Unsupported(p, String("denotation ") << name(d->attribute));
  }
}

// The value V of an integral mode in the representation T.
static Value integral(JType t, long long v) {
  if (t == JType::LONG) {
    return Value::ofLong(v);
  }
  return Value::ofInt((int)v);
}

// The number S in the base RADIX, as an unsigned number of 64 bits.
static long long parseUnsignedLong(String s, int radix) {
  unsigned long long v = 0;
  if (s.isEmpty()) {
    throw InternalError("number without digits");
  }
  for (int i = 0; i < s.length(); i++) {
    jchar c = CType::toLower(s.charAt(i));
    int digit = CType::isDigit(c) ? c - '0' : c >= 'a' && c <= 'z' ? c - 'a' + 10 : 99;
    if (digit >= radix || v > (~0ULL - digit) / radix) {
      throw InternalError(String("number out of range: ") << s);
    }
    v = v * radix + digit;
  }
  return static_cast<long long>(v);
}

// a68_string_process_breaks: expand the string breaks 'n 't 'r 'f '' and
// '(u..., U...), then decode the result as UTF-8 like ga68 does
// (a68_u8_to_u32): the source text is read byte by byte, so a non-ASCII
// character of the source is a sequence of UTF-8 bytes here, and a
// character point break is appended in UTF-8.
List<int> processBreaks(String str) {
  std::string sb;
  for (int i = 0; i < str.length();) {
    jchar c = str.charAt(i);
    if (c != '\'' || i + 1 >= str.length()) {
      sb += static_cast<char>(c);
      i++;
      continue;
    }
    jchar e = str.charAt(i + 1);
    i += 2;
    switch (e) {
      case 'n': sb += '\n'; break;
      case 't': sb += '\t'; break;
      case 'r': sb += '\r'; break;
      case 'f': sb += '\f'; break;
      case '(': {
        while (i < str.length()) {
          jchar d = str.charAt(i);
          if (d == ')') {
            i++;
            break;
          }
          if (d == ',' || isWhitespace(d)) {
            i++;
            continue;
          }
          i++;  // u or U
          int j = i;
          long long point = 0;
          while (j < str.length() && hexDigit(str.charAt(j)) >= 0) {
            point = std::min(point * 16 + hexDigit(str.charAt(j)), 0x7fffffffLL);
            j++;
          }
          if (j == i || point > 0x10ffff) {
            throw InternalError(String("character point ") << str.substring(i, j));
          }
          Utf8::encode(static_cast<int>(point), sb);
          i = j;
        }
        break;
      }
      default: sb += static_cast<char>(e); break;
    }
  }
  return Utf8::decode(String(sb));
}

// The arguments of a call in their order: the UNIT of each argument, or
// null for an empty argument (a TRIMMER without a unit, as the front end
// leaves it in a partial parametrization).
void collectArgumentSlots(Node *p, const List<Node *> &slots) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute == Attribute::UNIT) {
      slots.add(p);
    } else if (p->attribute == Attribute::TRIMMER) {
      slots.add(nullptr);
    } else {
      collectArgumentSlots(p->sub, slots);
    }
  }
}

// The parameters of the routine text RT, in order.
List<Tag *> parameters(Node *rt) {
  List<Node *> params;
  Node *pack = Gen::son(rt, Attribute::PARAMETER_PACK);
  if (pack != nullptr) {
    collectParameters(pack->sub, params);
  }
  List<Tag *> ts;
  for (Node *q : params) {
    ts.add(q->tag);
  }
  return ts;
}

static void collectParameters(Node *p, const List<Node *> &out) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute == Attribute::IDENTIFIER) {
      out.add(p);
    } else if (p->attribute != Attribute::DECLARER) {
      collectParameters(p->sub, out);
    }
  }
}

}  // namespace GenUnits
}  // namespace a68c
