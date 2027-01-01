// a68j JVM backend: capture analysis (docs/BACKEND.md section 3).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/Capture.h"

#include "front/All.h"
#include "mid/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

namespace Capture {

static void walk(Gen *g, Node *p, Routine *cur, const List<Use *> &uses, bool top);
static void valueUnits(Gen *g, const List<Node *> &units, Moid *want, Routine *in, const List<Use *> &uses);
static void declarerUses(Tag *t, Routine *in, const List<Use *> &uses, const Set<Tag *> &visiting);
static void tagsIn(Node *p, Routine *in, const List<Use *> &uses, const Set<Tag *> &visiting);
static bool keepsTop(Node *p, bool top);
static void addValueConst(Gen *g, Tag *t);

void analyse(Gen *g, Node *top, Routine *program) {
  List<Use *> uses;
  walk(g, top, program, uses, true);
  for (Use *u : uses) {
    Routine *owner = g->owner(u->tag);
    if (owner != nullptr && owner != u->in && u->tag->moif == nullptr &&
        !owner->frameSlots.containsKey(u->tag)) {
      owner->frameSlots.put(u->tag, owner->frameSlots.size());
    }
  }
}

// Walk the tree. TOP says whether P is evaluated with an empty operand
// stack (relative to its routine): a serial clause with labels needs that,
// because its jump handler starts with an empty stack (docs/BACKEND.md section
// 8). A serial clause with labels in another position is compiled as a
// separate method without parameters (a pseudo-routine) and called there.
static void walk(Gen *g, Node *p, Routine *cur, const List<Use *> &uses, bool top) {
  for (; p != nullptr; p = p->next) {
    Routine *in = cur;
    if (p->attribute == Attribute::POSTLUDE_PART && p->sub != nullptr && p->sub->next != nullptr) {
      // POSTLUDE_PART: postlude symbol, serial clause. The serial
      // clause runs when the module is revoked, long after its DEF
      // part: a method of its own, called with the frame of the
      // module (Gen#emitModuleAccess).
      Node *serial = p->sub->next;
      Routine *r = new Gen::Routine(g->routines.size(), serial, cur, String("r") << g->routines.size());
      r->want = g->a68.modes.VOID;
      g->routines.add(r);
      g->routineOf.put(serial, r);
      if (serial->symbolTable != nullptr) {
        g->tableOwner.put(serial->symbolTable, r);
      }
      walk(g, serial->sub, r, uses, true);
      continue;
    }
    if (!top && p->attribute == Attribute::SERIAL_CLAUSE && hasLabels(p)) {
      in = new Gen::Routine(g->routines.size(), p, cur, String("r") << g->routines.size());
      g->routines.add(in);
      g->routineOf.put(p, in);
      if (p->symbolTable != nullptr) {
        g->tableOwner.put(p->symbolTable, in);
      }
    } else {
      if (p->symbolTable != nullptr) {
        g->tableOwner.putIfAbsent(p->symbolTable, cur);
      }
      if (p->attribute == Attribute::SERIAL_CLAUSE && hasLabels(p)) {
        cur->ownsLabels = true;
      }
    }
    if (p->attribute == Attribute::LOOP_CLAUSE) {
      // The counter belongs to the routine of the loop clause, not
      // to the owner of the DO range it is in (Gen#tagOwner).
      Node *forPart = Gen::son(p, Attribute::FOR_PART);
      Node *id = forPart == nullptr ? nullptr : Gen::son(forPart, Attribute::DEFINING_IDENTIFIER);
      if (id != nullptr && id->tag != nullptr) {
        g->tagOwner.put(id->tag, in);
      }
    }
    if (p->tag != nullptr) {
      uses.add(new Use{p->tag, in});
    }
    if (p->attribute == Attribute::INDICANT) {
      Set<Tag *> visiting;
      declarerUses(p->tag, in, uses, visiting);
    }
    if (p->attribute == Attribute::PROCEDURE_DECLARATION ||
        p->attribute == Attribute::BRIEF_OPERATOR_DECLARATION) {
      List<Node *> defs;
      GenDecls::definitions(p, defs);
      for (Node *q : defs) {
        Node *text =
            q->next == nullptr || q->next->next == nullptr ? nullptr : GenUnits::strip(q->next->next);
        if (q->tag != nullptr && text != nullptr && text->attribute == Attribute::ROUTINE_TEXT) {
          g->staticProcs.put(q->tag, text);
        }
      }
    }
    if (p->attribute == Attribute::IDENTITY_DECLARATION) {
      List<Node *> defs;
      GenDecls::definitions(p, defs);
      for (Node *q : defs) {
        addValueConst(g, q->tag);
      }
    }
    if (p->attribute == Attribute::ROUTINE_TEXT) {
      for (Tag *t : GenUnits::parameters(p)) {
        addValueConst(g, t);
      }
    }
    if ((p->attribute == Attribute::IDENTITY_DECLARATION ||
         p->attribute == Attribute::PROCEDURE_DECLARATION ||
         p->attribute == Attribute::OPERATOR_DECLARATION ||
         p->attribute == Attribute::BRIEF_OPERATOR_DECLARATION)) {
      // proc (int) int f = nest Java "...": calls of f go directly to Java.
      List<Node *> defs;
      GenDecls::definitions(p, defs);
      for (Node *q : defs) {
        Node *hole =
            q->next == nullptr || q->next->next == nullptr ? nullptr : GenUnits::strip(q->next->next);
        if (q->tag != nullptr && hole != nullptr && hole->attribute == Attribute::FORMAL_HOLE &&
            hole->type != nullptr && JType::base(hole->type)->attribute == Attribute::PROC_SYMBOL) {
          (MoidsCheck::isJavaHole(hole) ? g->javaProcs : g->foreignProcs).put(q->tag, hole);
        }
      }
    }
    if (p->attribute == Attribute::PARALLEL_CLAUSE && g->a68.options().parThreads) {
      // -fpar-threads: each unit of the clause is a method without
      // parameters run in its own thread (GenClauses#parallelClause).
      // What it uses from the enclosing routines lives in their frames.
      List<Node *> units;
      GenUnits::collectArguments(p->sub->next->sub, units);
      for (Node *u : units) {
        Routine *r = new Gen::Routine(g->routines.size(), u, in, String("r") << g->routines.size());
        r->parUnit = true;
        g->routines.add(r);
        g->routineOf.put(u, r);
        if (u->tag != nullptr) {
          uses.add(new Use{u->tag, r});
        }
        walk(g, u->sub, r, uses, true);
      }
      continue;
    }
    if (p->attribute == Attribute::FORMAT_TEXT) {
      // -fformats: each dynamic part of a format text is a method
      // without parameters that yields its value (GenFormats).
      GenFormats::Parts parts = GenFormats::parts(g, p);
      valueUnits(g, parts.ints, g->a68.modes.INT, in, uses);
      valueUnits(g, parts.formats, g->a68.modes.FORMAT, in, uses);
      continue;
    }
    if (p->attribute == Attribute::ROUTINE_TEXT) {
      Routine *r = new Gen::Routine(g->routines.size(), p, cur, String("r") << g->routines.size());
      g->routines.add(r);
      g->routineOf.put(p, r);
      walk(g, p->sub, r, uses, true);
    } else {
      walk(g, p->sub, in, uses, in != cur || keepsTop(p, top));
    }
  }
}

// The methods of the dynamic parts UNITS of a format text in IN, yielding WANT.
static void valueUnits(Gen *g, const List<Node *> &units, Moid *want, Routine *in, const List<Use *> &uses) {
  for (Node *u : units) {
    Routine *r = new Gen::Routine(g->routines.size(), u, in, String("r") << g->routines.size());
    r->valueUnit = true;
    r->want = want;
    g->routines.add(r);
    g->routineOf.put(u, r);
    if (u->symbolTable != nullptr) {
      g->tableOwner.putIfAbsent(u->symbolTable, r);
    }
    if (u->tag != nullptr) {
      uses.add(new Use{u->tag, r});
    }
    walk(g, u->sub, r, uses, true);
  }
}

// The uses in IN through the mode indicant T: the bounds of the actual
// declarer of its mode declaration (MODE M = [p:q] INT) are evaluated
// where M is used (GenRows#collectDeclarerBounds), so a routine using M
// uses p and q, declared perhaps in another routine.  The declarers of
// the indicants in that declarer count too; each indicant once
// (VISITING).  Routine texts in the declarer are not followed: their
// uses are recorded where they are.
static void declarerUses(Tag *t, Routine *in, const List<Use *> &uses, const Set<Tag *> &visiting) {
  if (t == nullptr || t->node == nullptr || t->type == nullptr || !t->type->hasRows || !visiting.add(t) ||
      t->node->next == nullptr || t->node->next->next == nullptr) {
    return;
  }
  tagsIn(t->node->next->next, in, uses, visiting);
}

static void tagsIn(Node *p, Routine *in, const List<Use *> &uses, const Set<Tag *> &visiting) {
  if (p->attribute == Attribute::ROUTINE_TEXT) {
    return;
  }
  if (p->attribute == Attribute::INDICANT) {
    declarerUses(p->tag, in, uses, visiting);
  } else if (p->tag != nullptr) {
    uses.add(new Use{p->tag, in});
  }
  for (Node *q = p->sub; q != nullptr; q = q->next) {
    tagsIn(q, in, uses, visiting);
  }
}

// Whether the sons of P are evaluated at the stack depth of P (if P is).
static bool keepsTop(Node *p, bool top) {
  if (!top) {
    return false;
  }
  switch (p->attribute) {
    case PACKET:
    case PARTICULAR_PROGRAM:
    case PRELUDE_PACKET:
    case MODULE_DECLARATION:
    case MODULE_TEXT:
    case DEF_PART:
    case POSTLUDE_PART:
    case ENCLOSED_CLAUSE:
    case CLOSED_CLAUSE:
    case SERIAL_CLAUSE:
    case ENQUIRY_CLAUSE:
    case INITIALISER_SERIES:
    case DECLARATION_LIST:
    case LABELED_UNIT:
    case LABEL:
    case UNIT:
    case TERTIARY:
    case SECONDARY:
    case PRIMARY:
    case CONDITIONAL_CLAUSE:
    case IF_PART:
    case THEN_PART:
    case ELSE_PART:
    case ELIF_PART:
    case ELIF_IF_PART:
    case OPEN_PART:
    case CHOICE:
    case BRIEF_ELIF_PART:
    case ELSE_OPEN_PART:
    case CASE_CLAUSE:
    case CONFORMITY_CLAUSE:
    case CASE_PART:
    case CASE_IN_PART:
    case OUT_PART:
    case CASE_OUSE_PART:
    case OUSE_PART:
    case CASE_CHOICE_CLAUSE:
    case BRIEF_OUSE_PART:
    case CONFORMITY_IN_PART:
    case CONFORMITY_OUSE_PART:
    case CONFORMITY_CHOICE:
    case BRIEF_CONFORMITY_OUSE_PART:
    case SPECIFIED_UNIT_LIST:
    case SPECIFIED_UNIT:
    case UNIT_LIST:
    case LOOP_CLAUSE:
    case FOR_PART:
    case FROM_PART:
    case BY_PART:
    case TO_PART:
    case WHILE_PART:
    case DO_PART:
    case ALT_DO_PART:
    case IDENTITY_DECLARATION:
    case PROCEDURE_DECLARATION:
    case OPERATOR_DECLARATION:
    case BRIEF_OPERATOR_DECLARATION:
    case VOIDING:
    case DEREFERENCING:
    case DEPROCEDURING:
    case UNITING:
    case ROWING:
    case WIDENING:
    case CAST: return true;
    default: return false;
  }
}

// Whether the serial clause P has labeled units among its phrases.
static void addValueConst(Gen *g, Tag *t) {
  if (t == nullptr) {
    return;
  }
  JType jt = JType::of(g->a68, t->type);
  if (jt == JType::ROW || jt == JType::STRUCT || jt == JType::UNION) {
    g->valueConsts.add(t);
  }
}

bool hasLabels(Node *p) {
  List<Node *> ph;
  GenClauses::phrases(p, ph);
  for (Node *q : ph) {
    if (q->attribute == Attribute::LABELED_UNIT) {
      return true;
    }
  }
  return false;
}

}  // namespace Capture
}  // namespace a68c
