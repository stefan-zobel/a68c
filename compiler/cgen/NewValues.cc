// a68c C backend: units that yield a new value.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/NewValues.h"

#include "front/All.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

// Chains of calls longer than this are not followed.
static const int DEPTH = 6;

NewValues::NewValues(CGen *g) : g(g) {}

// Whether the value of the unit P is new.
bool NewValues::isNew(Node *p) {
  return isNew(p, p);
}

// Whether P, whose value is that of the clause or routine text WHOLE, yields a new value.
bool NewValues::isNew(Node *p, Node *whole) {
  if (p == nullptr) {
    return false;
  }
  if (Facts::isFresh(p)) {
    return true;
  }
  switch (p->attribute) {
    case UNIT:
    case TERTIARY:
    case SECONDARY:
    case PRIMARY:
    case ENCLOSED_CLAUSE: {
      return p->sub != nullptr && p->sub->next == nullptr && isNew(p->sub, whole);
    } break;
    case SKIP:
    case JUMP: {
      return true;
    } break;
    case CLOSED_CLAUSE: {
      return serial(Gen::son(p, Attribute::SERIAL_CLAUSE), whole);
    } break;
    case CONDITIONAL_CLAUSE: {
      return conditional(p->sub, whole);
    } break;
    case CASE_CLAUSE:
    case CONFORMITY_CLAUSE: {
      return choice(p->sub, whole);
    } break;
    case CAST: {
      return isNew(p->sub->next, whole);
    } break;
    case UNITING: {
      JType t = JType::of(g->a68, p->sub->type);
      return (t == JType::ROW || t == JType::STRUCT) && isNew(p->sub, whole);
    } break;
    case DEREFERENCING: {
      Node *s = Facts::strip(p->sub);
      return s->attribute == Attribute::IDENTIFIER && s->tag != nullptr &&
             (g->facts->isDirectRow(s->tag) || g->ownStructs->contains(s->tag)) && declares(whole, s->tag);
    } break;
    case FORMULA: {
      Node *op = p->sub->next;
      return op == nullptr                    ? isNew(p->sub, whole)
             : g->facts->isIntrinsic(op->tag) ? g->operators->makesValue(op)
                                              : call(op);
    } break;
    case MONADIC_FORMULA: {
      return !g->facts->isIntrinsic(p->sub->tag) && call(p->sub);
    } break;
    case CALL:
    case DEPROCEDURING: {
      Node *id = Facts::strip(p->sub);
      if (id->attribute != Attribute::IDENTIFIER) {
        return false;
      }
      // The standard procedures make their strings.
      return g->facts->isIntrinsic(id->tag)
                 ? !Facts::isModuleTag(id->tag) && JType::of(g->a68, p->type) == JType::ROW
                 : call(id);
    } break;
    default: {
      return false;
    } break;
  }
}

// Whether the serial clause P yields a new value.
bool NewValues::serial(Node *p, Node *whole) {
  if (p == nullptr) {
    return false;
  }
  List<Node *> phrases;
  Facts::phrases(p, phrases);
  for (Node *q : phrases) {
    if (q->attribute == Attribute::LABELED_UNIT || q->attribute == Attribute::EXIT_SYMBOL) {
      return false;
    }
  }
  return !phrases.isEmpty() && isNew(phrases.get(phrases.size() - 1), whole);
}

// The IF_PART or ELIF part IFPART with the parts after it.
bool NewValues::conditional(Node *ifPart, Node *whole) {
  Node *then = ifPart->next;
  return serial(Gen::son(then, Attribute::SERIAL_CLAUSE), whole) && rest(then->next, whole, true);
}

// The CASE_PART PART with the parts after it.
bool NewValues::choice(Node *part, Node *whole) {
  Node *in = part->next;
  List<Node *> units;
  List<List<Node *>> specified;
  Facts::specifiedUnits(in->sub->next, specified);
  if (specified.isEmpty()) {
    Facts::arguments(in->sub->next, units);
  } else {
    specified.forEach([&](auto u) { return units.add(u[1]); });
  }
  for (Node *u : units) {
    if (!isNew(u, whole)) {
      return false;
    }
  }
  return !units.isEmpty() && rest(in->next, whole, false);
}

// What follows a THEN or IN part: nothing, which means SKIP, an ELSE or OUT part, or another choice.
bool NewValues::rest(Node *p, Node *whole, bool condition) {
  if (p == nullptr) {
    return true;
  }
  switch (p->attribute) {
    case FI_SYMBOL:
    case ESAC_SYMBOL:
    case CLOSE_SYMBOL: return true;
    case ELSE_PART:
    case OUT_PART:
    case CHOICE: return serial(Gen::son(p, Attribute::SERIAL_CLAUSE), whole);
    default: return p->sub != nullptr && (condition ? conditional(p->sub, whole) : choice(p->sub, whole));
  }
}

// Whether the variable T is declared in P.
bool NewValues::declares(Node *p, Tag *t) {
  for (Node *q = p->sub; q != nullptr; q = q->next) {
    if ((q->attribute == Attribute::DEFINING_IDENTIFIER && q->tag == t) || declares(q, t)) {
      return true;
    }
  }
  return false;
}

// Whether the routine that ID denotes is known and yields a new value.
bool NewValues::call(Node *id) {
  Node *text = g->facts->staticProc(id->tag);
  if (text == nullptr || text->attribute != Attribute::ROUTINE_TEXT) {
    return false;
  }
  if (routines.containsKey(text)) {
    return routines.get(text);
  }
  if (active.contains(text) || active.size() >= DEPTH) {
    return false;
  }
  active.add(text);
  Node *unit = text->sub;
  while (unit->next != nullptr) {
    unit = unit->next;
  }
  bool result = isNew(unit, text);
  active.remove(text);
  // A false result can come from a routine that is being looked at.
  if (result || active.isEmpty()) {
    routines.put(text, result);
  }
  return result;
}

}  // namespace a68c
