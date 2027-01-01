// a68c C backend: row variables whose rows are on the C stack.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/StackRows.h"

#include "front/All.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

// The room for elements in bytes: with constant bounds at most this,
static const int CONSTANT = 1024;

// and this much with other bounds; a larger row is put on the heap at run time.
static const int VARIABLE = 256;

StackRows::StackRows(CGen *g) : g(g) {}

// Find the uses that do not allow a row on the stack in P and the nodes after it.
void StackRows::analyse(Node *p) {
  for (; p != nullptr; p = p->next) {
    visit(p);
  }
}

void StackRows::visit(Node *p) {
  switch (p->attribute) {
    case DEREFERENCING: {
      Node *s = Facts::strip(p->sub);
      if (isElement(s)) {
        analyse(s->sub->next);
      } else if (s->attribute == Attribute::FORMULA && g->facts->isElementAssigning(s)) {
        assigning(s);
      } else {
        analyse(p->sub);
      }
    } break;
    case VOIDING: {
      Node *s = Facts::strip(p->sub);
      if (s->attribute == Attribute::ASSIGNATION) {
        destination(s);
        analyse(s->sub->next->next);
      } else if (s->attribute == Attribute::FORMULA && g->facts->isElementAssigning(s)) {
        assigning(s);
      } else {
        analyse(p->sub);
      }
    } break;
    case MONADIC_FORMULA: {
      if (!isBounds(p->sub, p->sub->next)) {
        analyse(p->sub);
      }
    } break;
    case FORMULA: {
      Node *op = p->sub->next;
      if (op != nullptr && op->next != nullptr && isBounds(op, op->next)) {
        analyse(p->sub->sub);
        if (Facts::strip(p->sub)->attribute == Attribute::IDENTIFIER) {
          visit(Facts::strip(p->sub));
        }
      } else {
        analyse(p->sub);
      }
    } break;
    case IDENTIFIER: {
      if (p->tag != nullptr) {
        held.add(p->tag);
      }
      analyse(p->sub);
    } break;
    default: analyse(p->sub); break;
  }
}

// a[i] op:= e.
void StackRows::assigning(Node *formula) {
  destination(formula);
  analyse(formula->sub->next->next);
}

// The destination of the ASSIGNATION or the assigning FORMULA P, whose value is not used.
void StackRows::destination(Node *p) {
  Node *d = Facts::strip(p->sub);
  if (isElement(d)) {
    analyse(d->sub->next);
  } else if (d->attribute != Attribute::IDENTIFIER) {
    visit(p->sub);
  }
}

// Whether P is a[i] for an identifier a.
bool StackRows::isElement(Node *p) {
  return p->attribute == Attribute::SLICE && Facts::strip(p->sub)->attribute == Attribute::IDENTIFIER &&
         g->facts->isElement(p);
}

// Whether the operator OP only reads the bounds of ARG, the value of a variable.
bool StackRows::isBounds(Node *op, Node *arg) {
  if (op->tag == nullptr || arg == nullptr || !g->facts->isIntrinsic(op->tag) ||
      Facts::isModuleTag(op->tag)) {
    return false;
  }
  String text1 = Facts::name(op->tag);
  if (text1.equals("LWB") || text1.equals("UPB") || text1.equals("ELEMS")) {
  } else {
    return false;
  }
  Node *s = arg;
  while (s->attribute != Attribute::UNITING && s->sub != nullptr && s->sub->next == nullptr) {
    s = s->sub;
  }
  if (s->attribute != Attribute::UNITING) {
    return false;
  }
  s = Facts::strip(s->sub);
  return s->attribute == Attribute::DEREFERENCING && Facts::strip(s->sub)->attribute == Attribute::IDENTIFIER;
}

// The C variable of T is declared in the current block; LABELS: its range has labels.
void StackRows::declared(Tag *t, bool labels) {
  depths.put(t, g->depth());
  if (labels) {
    skippable.add(t);
  }
}

// Whether the row on the stack of the variable T with the bounds B is
// the same wherever T is used after its declaration, so that the C code
// need not read its bounds and the place of its elements.
bool StackRows::isFixed(Tag *t, const List<String> &b) {
  return isConstant(b) && !skippable.contains(t);
}

// Whether S is a decimal number of at most nine digits, with or without a sign.
static bool isSmallNumber(String s) {
  int i = s.startsWith("-") ? 1 : 0;
  int digits = s.length() - i;
  if (digits < 1 || digits > 9) {
    return false;
  }
  for (; i < s.length(); i++) {
    if (!CType::isDigit(s.charAt(i))) {
      return false;
    }
  }
  return true;
}

bool StackRows::isConstant(const List<String> &b) {
  return isSmallNumber(b[0]) && isSmallNumber(b[1]);
}

// The number of elements for which the variable T with values of mode M
// and the bounds B gets room on the stack, or -1 if its row must be on
// the heap. The room is declared where the declaration of T is
// elaborated, so this must be in the block of the C variable. A jump
// from another function could find other values in it.
int StackRows::room(Tag *t, Moid *m, const List<String> &b) {
  if (!g->facts->isDirectRow(t) || held.contains(t) || g->rows->isFlexible(m) || g->clauses->catchesHere() ||
      !(depths.containsKey(t) && depths.get(t) == g->depth())) {
    return -1;
  }
  int width = size(m);
  if (!isConstant(b)) {
    return VARIABLE / width;
  }
  bool ok;
  long long n = std::max(0LL, Long::parseLong(b[1], ok) - Long::parseLong(b[0], ok) + 1);
  return n * width <= CONSTANT ? (int)n : -1;
}

// The size of the elements of a row of mode M.
int StackRows::size(Moid *m) {
  JType t = JType::of(g->a68, g->rows->elementMode(m));
  return t == JType::LONG || t == JType::DOUBLE ? 8 : 4;
}

}  // namespace a68c
