// C++ port of the analysis of a68j's GenFormats.java: the text and the
// dynamic parts of a format text (-fformats).
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/GenFormats.h"

#include "front/All.h"
#include "mid/All.h"
#include "support/Utf8.h"

namespace a68c {
namespace GenFormats {

static void text(Gen *g, Node *p, std::string &b, List<Node *> &ints, List<Node *> &formats);

// The bytes of the symbol S as characters, in UTF-8.
static void symbol(const String &s, std::string &b) {
  for (int i = 0; i < s.length(); i++) {
    Utf8::encode(s.charAt(i), b);
  }
}

// The unit of the closed clause C of one unit without declarations, or null.
static Node *single(Node *c) {
  if (c->attribute != Attribute::CLOSED_CLAUSE) {
    return nullptr;
  }
  Node *serial = c->sub->next;
  if (serial == nullptr || serial->attribute != Attribute::SERIAL_CLAUSE || serial->sub == nullptr ||
      serial->sub->next != nullptr || serial->sub->attribute != Attribute::UNIT) {
    return nullptr;
  }
  return serial->sub;
}

// The clause of the ENCLOSED_CLAUSE E of n(...) or f(...); a closed clause
// of one unit is that unit (so that a constant is found).
static Node *clause(Node *e) {
  Node *c = e->sub;
  Node *u = single(c);
  return u != nullptr ? u : c;
}

// An INT parameter or replicator U: its value if it is a constant, else @i.
static void param(Gen *g, Node *u, std::string &b, List<Node *> &ints) {
  Value c = Tables::constant(g, u);
  if (c.kind == Value::INT) {
    b += std::to_string(c.i);
  } else {
    ints.add(u);
    b += '@';
    b += std::to_string(ints.size());
  }
}

// The INT parameters of g(...), ENCLOSED_CLAUSE E of mode [] INT: the units
// of a collateral clause, or the unit of a closed clause that is rowed. The
// module needs their number, so another clause, such as g(c | 6 | 7), is
// one parameter: its row must have one element.
static List<Node *> generalParameters(Node *e) {
  List<Node *> ps;
  Node *c = e->sub;
  if (c->attribute == Attribute::COLLATERAL_CLAUSE) {
    GenUnits::collectArguments(c->sub, ps);
    return ps;
  }
  Node *u = single(c);
  Node *s = u == nullptr ? nullptr : GenUnits::strip(u);
  ps.add(s != nullptr && s->attribute == Attribute::ROWING ? s->sub : c);
  return ps;
}

static void text(Gen *g, Node *p, std::string &b, List<Node *> &ints, List<Node *> &formats) {
  for (; p != nullptr; p = p->next) {
    switch (p->attribute) {
      case Attribute::FORMAT_DELIMITER_SYMBOL: break;
      case Attribute::LITERAL: {
        // Two literals in a row: a blank, else they would be one literal
        // with a quote in it.
        if (!b.empty() && b.back() == '"') {
          b += ' ';
        }
        String s = Utf8::encode(GenUnits::processBreaks(p->symbol()));
        b += '"';
        b += s.replace("\"", "\"\"").str();
        b += '"';
        break;
      }
      case Attribute::STATIC_REPLICATOR: symbol(p->symbol(), b); break;
      case Attribute::FORMAT_OPEN_SYMBOL: b += '('; break;
      case Attribute::FORMAT_CLOSE_SYMBOL: b += ')'; break;
      case Attribute::COMMA_SYMBOL: b += ','; break;
      // '/' is l.
      case Attribute::FORMAT_ITEM_L: b += 'l'; break;
      case Attribute::DYNAMIC_REPLICATOR:
        b += "n(";
        param(g, clause(p->sub->next), b, ints);
        b += ')';
        break;
      case Attribute::GENERAL_PATTERN: {
        symbol(p->sub->symbol(), b);
        if (p->sub->next != nullptr) {
          b += '(';
          List<Node *> ps = generalParameters(p->sub->next);
          for (int i = 0; i < ps.size(); i++) {
            b += i == 0 ? "" : ",";
            param(g, ps.get(i), b, ints);
          }
          b += ')';
        }
        break;
      }
      case Attribute::FORMAT_PATTERN:
        formats.add(clause(p->sub->next));
        b += "f(@";
        b += std::to_string(formats.size());
        b += ')';
        break;
      default:
        if (p->sub == nullptr && String(name(p->attribute)).startsWith("FORMAT_ITEM_")) {
          symbol(p->symbol(), b);
        } else {
          text(g, p->sub, b, ints, formats);
        }
        break;
    }
  }
}

Parts parts(Gen *g, Node *p) {
  Parts r;
  std::string b;
  text(g, p->sub, b, r.ints, r.formats);
  r.text = String(b);
  return r;
}

}  // namespace GenFormats
}  // namespace a68c
