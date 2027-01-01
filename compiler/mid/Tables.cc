// C++ port of the parts of a68j's Tables.java that the C back end uses: the
// values of constant units.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/Tables.h"

#include <cstdlib>

#include "front/All.h"
#include "mid/All.h"

namespace a68c {
namespace Tables {

// Whether P only passes on the value of its single son.
static bool isWrapper(Node *p) {
  switch (p->attribute) {
    case Attribute::UNIT:
    case Attribute::TERTIARY:
    case Attribute::SECONDARY:
    case Attribute::PRIMARY:
    case Attribute::ENCLOSED_CLAUSE:
    case Attribute::FORMULA: return true;
    default: return false;
  }
}

// The constant V of the representation F widened to T, or nothing.
static Value widened(const Value &v, JType f, JType t) {
  if (v.isNull()) {
    return Value();
  }
  if (f == t && f.isPrimitive()) {
    // -fgenie: LONG INT to LONG LONG INT and the like.
    return v;
  } else if (f == JType::INT && t == JType::LONG) {
    // -fgenie: INT to LONG INT.
    return Value::ofLong(v.i);
  } else if (f == JType::INT && t == JType::FLOAT) {
    return Value::ofFloat(static_cast<float>(v.i));
  } else if (f == JType::INT && t == JType::DOUBLE) {
    return Value::ofDouble(static_cast<double>(v.i));
  } else if (f == JType::LONG && t == JType::DOUBLE) {
    return Value::ofDouble(static_cast<double>(v.l));
  } else if (f == JType::LONG && t == JType::FLOAT) {
    return Value::ofFloat(static_cast<float>(v.l));
  } else if (f == JType::FLOAT && t == JType::DOUBLE) {
    return Value::ofDouble(static_cast<double>(v.f));
  }
  return Value();
}

// The error for the denotation D with the text X, widened to the mode M,
// whose value does not fit into the 64 bits of its representation (Algol 68
// Genie has multiple precision there). A long text is shortened to its
// first 20 digits.
static CompileError tooLarge(Gen *g, Node *d, String x, Moid *m) {
  String text = x.length() > 24 ? x.substring(0, 20) << "..." : x;
  return CompileError(d, String("the denotation ")
                             << text << " does not fit into '"
                             << MoidsToString::moidToString(g->a68, m, Parser::MOID_ERROR_WIDTH, nullptr)
                             << "', which has 64 bits in a68j");
}

// P without the wrappers and widenings above it (single sons only).
static Node *skipWidenings(Node *p) {
  Node *s = p;
  while (s->sub != nullptr && s->sub->next == nullptr &&
         (isWrapper(s) || s->attribute == Attribute::WIDENING)) {
    s = s->sub;
  }
  return s;
}

// The digits X in the base RADIX as a number below 2 ** 64 in V; false if
// the number is larger.
static bool magnitude(String x, int radix, unsigned long long &v) {
  v = 0;
  for (int i = 0; i < x.length(); i++) {
    jchar c = CType::toLower(x.charAt(i));
    unsigned digit = CType::isDigit(c) ? c - '0' : c - 'a' + 10;
    if (v > (~0ULL - digit) / radix) {
      return false;
    }
    v = v * radix + digit;
  }
  return true;
}

// The monadic formula P as a constant, or nothing.
static Value monadic(Gen *g, Node *p) {
  Node *op = p->sub;
  Node *arg = op->next;
  if (op->tag == nullptr || !g->isIntrinsic(op->tag) || Intrinsics::isModuleTag(op->tag)) {
    return Value();
  }
  String n = Intrinsics::name(op->tag);
  if (!n.equals("-") && !n.equals("+")) {
    return Value();
  }
  Moid *proc = JType::base(op->tag->type);
  Moid *am = proc->pack->type;
  JType at = JType::of(g->a68, am);
  // The adjustments of the operand and of the result change nothing.
  if (JType::of(g->a68, arg->type) != at || JType::of(g->a68, proc->sub) != at ||
      (p->type != nullptr && JType::of(g->a68, p->type) != at)) {
    return Value();
  }
  Value v = constant(g, arg);
  if (v.isNull()) {
    return Value();
  }
  if (n.equals("+")) {
    return at.isPrimitive() ? v : Value();
  }
  switch (at) {
    // The shorter INTs and BITS are narrowed after the negation.
    case JType::INT:
      return JType::base(am) == JType::base(g->a68.modes.INT)
                 ? Value::ofInt(static_cast<int>(0u - static_cast<unsigned>(v.i)))
                 : Value();
    case JType::LONG:
      return Value::ofLong(static_cast<long long>(0ull - static_cast<unsigned long long>(v.l)));
    case JType::FLOAT: return Value::ofFloat(-v.f);
    case JType::DOUBLE: return Value::ofDouble(-v.d);
    default: return Value();
  }
}

Value constant(Gen *g, Node *u) {
  Node *s = u;
  while (s->sub != nullptr && s->sub->next == nullptr && isWrapper(s)) {
    // The wrapper adjusts the value of its son to its mode.
    if (s->type != nullptr && JType::of(g->a68, Gen::mode(s->sub)) != JType::of(g->a68, s->type)) {
      return Value();
    }
    s = s->sub;
  }
  switch (s->attribute) {
    case Attribute::DENOTATION:
    case Attribute::INT_DENOTATION:
    case Attribute::REAL_DENOTATION:
    case Attribute::BITS_DENOTATION:
    case Attribute::ROW_CHAR_DENOTATION:
    case Attribute::TRUE_SYMBOL:
    case Attribute::FALSE_SYMBOL: return GenUnits::denotationValue(g, s);
    case Attribute::WIDENING: {
      Value exact = widenedDenotation(g, s);
      if (!exact.isNull()) {
        return exact;
      }
      Value v = constant(g, s->sub);
      if (v.kind == Value::INT && s->sub->type == g->a68.modes.BITS &&
          JType::of(g->a68, s->type) == JType::LONG) {
        // -fgenie: BITS to LONG BITS, without sign extension.
        return Value::ofLong(static_cast<long long>(static_cast<unsigned>(v.i)));
      }
      return widened(v, JType::of(g->a68, s->sub->type), JType::of(g->a68, s->type));
    }
    case Attribute::MONADIC_FORMULA: return monadic(g, s);
    default: return Value();
  }
}

Value widenedDenotation(Gen *g, Node *p) {
  if (!g->a68.options().genie) {
    return Value();
  }
  JType t = JType::of(g->a68, p->type);
  if (t != JType::LONG && t != JType::DOUBLE) {
    return Value();
  }
  Node *s = skipWidenings(p->sub);
  bool negate = false;
  if (s->attribute == Attribute::MONADIC_FORMULA) {
    Node *op = s->sub;
    if (op->tag == nullptr || !g->isIntrinsic(op->tag) || Intrinsics::isModuleTag(op->tag)) {
      return Value();
    }
    String n = Intrinsics::name(op->tag);
    if (!n.equals("-") && !n.equals("+")) {
      return Value();
    }
    negate = n.equals("-");
    s = skipWidenings(op->next);
  }
  if (s->attribute != Attribute::DENOTATION && s->attribute != Attribute::INT_DENOTATION &&
      s->attribute != Attribute::REAL_DENOTATION && s->attribute != Attribute::BITS_DENOTATION) {
    return Value();
  }
  Node *d = s;
  if (s->attribute == Attribute::DENOTATION) {
    d = s->sub;
    while (d->next != nullptr) {
      d = d->next;
    }
  }
  Moid *dm = s->type != nullptr ? s->type : d->type;
  JType f = JType::of(g->a68, dm);
  if (f != JType::INT && f != JType::FLOAT) {
    return Value();
  }
  String x = d->info->symbol.replace(" ", "");
  switch (d->attribute) {
    case Attribute::INT_DENOTATION: {
      if (t == JType::DOUBLE) {
        // The double nearest to the number, whatever its length.
        double v = std::strtod(x.str().c_str(), nullptr);
        return Value::ofDouble(negate ? -v : v);
      }
      unsigned long long v;
      const unsigned long long limit = 1ULL << 63;
      if (!magnitude(x, 10, v) || v > limit || (v == limit && !negate)) {
        throw tooLarge(g, d, x, p->type);
      }
      return Value::ofLong(static_cast<long long>(negate ? 0ULL - v : v));
    }
    case Attribute::BITS_DENOTATION: {
      if (negate || t != JType::LONG) {
        return Value();
      }
      int r = x.toLowerCase().indexOf('r');
      bool ok;
      int radix = Integer::parseInt(x.substring(0, r), ok);
      unsigned long long v;
      if (!ok || !magnitude(x.substring(r + 1), radix, v)) {
        throw tooLarge(g, d, x, p->type);
      }
      return Value::ofLong(static_cast<long long>(v));
    }
    case Attribute::REAL_DENOTATION: {
      if (t != JType::DOUBLE) {
        return Value();
      }
      x = x.replace('\\', 'e').replace('E', 'e');
      if (x.startsWith(".")) {
        x = String("0") << x;
      }
      double v = std::strtod(x.str().c_str(), nullptr);
      return Value::ofDouble(negate ? -v : v);
    }
    default: return Value();
  }
}

}  // namespace Tables
}  // namespace a68c
