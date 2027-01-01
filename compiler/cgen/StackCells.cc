// a68c C backend: variables whose locations are on the C stack.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/StackCells.h"

#include "front/All.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

StackCells::StackCells(CGen *g) : g(g) {}

// Whether the location of the variable T can be on the stack.
bool StackCells::contains(Tag *t) {
  return variables.contains(t) && !held.contains(t);
}

// Whether T is a parameter that may be the name of a location on the stack.
bool StackCells::isPlace(Tag *t) {
  return parameters.contains(t) && !held.contains(t);
}

// Analyse the program or module TOP.
void StackCells::analyse(Node *top) {
  walk(top);
  List<Tag *> work = held.items();
  for (List<Tag *> tags : {variables.items(), parameters.items(), arguments.keys()}) {
    for (Tag *t : tags) {
      if (g->facts->frameSlot(t) >= 0 && held.add(t)) {
        work.add(t);
      }
    }
  }
  while (!work.isEmpty()) {
    for (Tag *t : arguments.getOrDefault(work.removeFirst(), List<Tag *>{}).copy()) {
      if (held.add(t)) {
        work.add(t);
      }
    }
  }
}

void StackCells::walk(Node *p) {
  for (; p != nullptr; p = p->next) {
    visit(p);
  }
}

void StackCells::visit(Node *p) {
  switch (p->attribute) {
    case VARIABLE_DECLARATION:
    case PROCEDURE_VARIABLE_DECLARATION: {
      List<Node *> defs;
      Facts::definitions(p, defs);
      for (Node *d : defs) {
        if (isSimpleName(d->tag->type) && d->tag->heap != Attribute::STATIC_SYMBOL &&
            Facts::cellAtEntry(d->tag)) {
          variables.add(d->tag);
        }
      }
      walk(p->sub);
    } break;
    case ROUTINE_TEXT: {
      for (Tag *t : Facts::parameters(p)) {
        if (isSimpleName(t->type)) {
          parameters.add(t);
        }
      }
      walk(p->sub);
    } break;
    case DEREFERENCING: {
      Node *s = Facts::strip(p->sub);
      if (isAssigning(s)) {
        place(s);
      } else if (s->attribute != Attribute::IDENTIFIER) {
        walk(p->sub);
      }
    } break;
    case VOIDING: {
      Node *s = Facts::strip(p->sub);
      if (s->attribute == Attribute::ASSIGNATION || isAssigning(s)) {
        place(s);
      } else {
        walk(p->sub);
      }
    } break;
    case CALL: {
      Node *primary = Facts::strip(p->sub);
      List<Node *> args;
      Facts::arguments(p->sub->next, args);
      if (primary->attribute != Attribute::IDENTIFIER || !passed(primary->tag, args)) {
        walk(p->sub);
      }
    } break;
    case FORMULA: {
      Node *op = p->sub->next;
      if (op == nullptr || !passed(op->tag, {p->sub, op->next})) {
        walk(p->sub);
      }
    } break;
    case MONADIC_FORMULA: {
      if (p->sub->next == nullptr || !passed(p->sub->tag, {p->sub->next})) {
        walk(p->sub);
      }
    } break;
    case IDENTIFIER: {
      // The node of a parameter is its declaration.
      if (p->tag != nullptr && p->tag->node != p) {
        held.add(p->tag);
      }
      walk(p->sub);
    } break;
    default: walk(p->sub); break;
  }
}

bool StackCells::isAssigning(Node *p) {
  return p->attribute == Attribute::FORMULA && g->facts->assigningOperator(p) != nullptr;
}

// The ASSIGNATION or assigning FORMULA P, whose value is not used as a name.
void StackCells::place(Node *p) {
  if (Facts::strip(p->sub)->attribute != Attribute::IDENTIFIER) {
    visit(p->sub);
  }
  walk(p->sub->next->next);
}

// Visit the ARGS for the procedure or operator T, if its parameters are known.
bool StackCells::passed(Tag *t, const List<Node *> &args) {
  Node *text = g->facts->staticProc(t);
  if (text == nullptr) {
    return false;
  }
  List<Tag *> params = Facts::parameters(text);
  if (params.size() != args.size()) {
    return false;
  }
  for (int i = 0; i < args.size(); i++) {
    Node *s = Facts::strip(args.get(i));
    if (s->attribute == Attribute::IDENTIFIER && s->tag != nullptr) {
      arguments.at(params.get(i)).add(s->tag);
    } else {
      visit(args.get(i));
    }
  }
  return true;
}

// Whether M is REF to a primitive mode, a name or a procedure.
bool StackCells::isSimpleName(Moid *m) {
  m = JType::base(m);
  if (m == nullptr || m->attribute != Attribute::REF_SYMBOL) {
    return false;
  }
  JType t = JType::of(g->a68, m->sub);
  return t.isPrimitive() || t == JType::REF || t == JType::PROC;
}

}  // namespace a68c
