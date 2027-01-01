// C++ port of the parts of a68j's Gen.java that the analyses of the C back
// end use: the routines of a program and the owners of its identifiers.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mid/Gen.h"

#include "front/All.h"
#include "mid/All.h"

namespace a68c {

Unsupported::Unsupported(Node *p, const String &what)
    : std::runtime_error((Gen::where(p) << ": a68j backend: " << what << " not supported yet").str()) {}

Fatal::Fatal(Node *p, const String &msg)
    : std::runtime_error((Location::of(p).toString() << ": fatal error: " << msg).str()) {}

CompileError::CompileError(Node *p, const String &msg)
    : std::runtime_error((Location::of(p).toString() << ": error: " << msg).str()) {}

void Gen::checkLowering(Node *p) {
  for (; p != nullptr; p = p->next) {
    // A dyadic formula: ga68 calls the lowerer of the operator with the
    // formula (a68_lower_formula), before its operands, so the error is at
    // the start of the formula.
    Node *dyadic = p->attribute == Attribute::FORMULA && p->sub != nullptr ? p->sub->next : nullptr;
    if (((p->attribute == Attribute::IDENTIFIER || p->attribute == Attribute::OPERATOR) &&
         unimplemented(p->tag)) ||
        (dyadic != nullptr && dyadic->attribute == Attribute::OPERATOR && unimplemented(dyadic->tag))) {
      throw Fatal(p, "no lowering routine installed for construct.");
    }
    switch (p->attribute) {
      case Attribute::IDENTITY_DECLARATION: {
        List<Node *> defs;
        GenDecls::definitions(p, defs);
        for (Node *q : defs) {
          if (q->tag != nullptr) {
            needSkip(q, q->tag->type);
          }
        }
        break;
      }
      case Attribute::VARIABLE_DECLARATION: {
        List<Node *> defs;
        GenDecls::definitions(p, defs);
        for (Node *q : defs) {
          Tag *t = q->tag;
          Moid *m = t == nullptr ? nullptr : JType::base(t->type);
          if (m != nullptr && m->sub != nullptr && t->heap != Attribute::HEAP_SYMBOL &&
              !JType::base(m->sub)->hasRows) {
            needSkip(q, m->sub);
          }
        }
        break;
      }
      case Attribute::SKIP:
      case Attribute::CLOSED_CLAUSE:
      case Attribute::CONDITIONAL_CLAUSE:
      case Attribute::CASE_CLAUSE:
      case Attribute::CONFORMITY_CLAUSE: needSkip(p, p->type); break;
      default: break;
    }
    checkLowering(p->sub);
  }
}

bool Gen::unimplemented(Tag *t) {
  return t != nullptr && t->unimplemented && !(a68.options().parThreads && isSemaOperator(t)) &&
         !isWordComplOperator(t);
}

void Gen::needSkip(Node *p, Moid *m) {
  Moid *bad = withoutSkip(m, 0);
  if (bad != nullptr) {
    throw Fatal(p, String("get skip tree: cannot compute SKIP for mode ")
                       << MoidsToString::moidToString(a68, bad, Parser::MOID_ERROR_WIDTH, nullptr));
  }
}

Moid *Gen::withoutSkip(Moid *m, int depth) {
  m = JType::base(m);
  if (m == nullptr || depth > 50) {
    return nullptr;
  }
  Modes &md = a68.modes;
  if (m == md.FILE || m == md.CHANNEL || m == md.BYTES || m == md.LONG_BYTES) {
    return m;
  }
  if (m->attribute == Attribute::STRUCT_SYMBOL) {
    for (Pack *z = m->pack; z != nullptr; z = z->next) {
      Moid *bad = withoutSkip(z->type, depth + 1);
      if (bad != nullptr) {
        return bad;
      }
    }
  } else if (m->attribute == Attribute::UNION_SYMBOL && m->pack != nullptr) {
    return withoutSkip(m->pack->type, depth + 1);
  }
  return nullptr;
}

bool Gen::isSemaOperator(Tag *t) {
  Moid *m = t->type;
  if (m == nullptr || m->attribute != Attribute::PROC_SYMBOL) {
    return false;
  }
  if (m->sub == a68.modes.SEMA) {
    return true;
  }
  for (Pack *z = m->pack; z != nullptr; z = z->next) {
    if (z->type == a68.modes.SEMA) {
      return true;
    }
  }
  return false;
}

// The operators on WORD COMPL that the compiler implements although the
// prelude declares them without a lowerer.
static const List<String> WORD_COMPL_DYADIC = {
    "=",   "EQ",  "/=",  "NE",  "+",      "-",       "*",       "/",
    "+:=", "-:=", "*:=", "/:=", "PLUSAB", "MINUSAB", "TIMESAB", "DIVAB"};
static const List<String> WORD_COMPL_MONADIC = {"-", "ABS", "ARG"};

bool Gen::isWordComplOperator(Tag *t) {
  Moid *m = t->type;
  if (t->moif != nullptr || m == nullptr || m->attribute != Attribute::PROC_SYMBOL || m->pack == nullptr) {
    return false;
  }
  bool word = false;
  for (Pack *z = m->pack; z != nullptr; z = z->next) {
    if (z->type == a68.modes.WORD_COMPLEX || z->type == a68.modes.REF_WORD_COMPLEX) {
      word = true;
    }
  }
  String n = Intrinsics::name(t);
  return word && (m->pack->next == nullptr ? WORD_COMPL_MONADIC.contains(n) : WORD_COMPL_DYADIC.contains(n));
}

void Gen::moduleFrame(Routine *program) {
  if (moduleDef != nullptr) {
    // Every identifier and operator declared in the DEF part lives in the
    // module's frame, which survives the elaboration of the module.
    List<Node *> ph;
    GenClauses::phrases(son(moduleDef, Attribute::ENQUIRY_CLAUSE), ph);
    for (Node *q : ph) {
      List<Node *> defs;
      GenDecls::allDefinitions(q, defs);
      for (Node *d : defs) {
        if (!program->frameSlots.containsKey(d->tag)) {
          program->frameSlots.put(d->tag, program->frameSlots.size());
        }
        if (GenDecls::isPublic(d)) {
          pubTags.add(d->tag);
        }
      }
    }
  }
}

Node *Gen::findModuleText(Node *p) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute == Attribute::MODULE_TEXT) {
      return p;
    }
    if (p->attribute == Attribute::MODULE_DECLARATION || p->attribute == Attribute::PACKET ||
        p->attribute == Attribute::PRELUDE_PACKET) {
      Node *d = findModuleText(p->sub);
      if (d != nullptr) {
        return d;
      }
    }
  }
  return nullptr;
}

Node *Gen::findModuleDef(Node *p) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute == Attribute::DEF_PART) {
      return p;
    }
    if (p->attribute == Attribute::MODULE_DECLARATION || p->attribute == Attribute::PACKET ||
        p->attribute == Attribute::PRELUDE_PACKET || p->attribute == Attribute::MODULE_TEXT) {
      Node *d = findModuleDef(p->sub);
      if (d != nullptr) {
        return d;
      }
    }
  }
  return nullptr;
}

Routine *Gen::routineFor(Node *routineText) {
  Routine *r = routineOf.get(routineText);
  if (r == nullptr) {
    throw InternalError(String("routine text not analysed: ") << where(routineText));
  }
  if (!r->scheduled) {
    r->scheduled = true;
    work.add(r);
  }
  return r;
}

Routine *Gen::owner(Tag *t) {
  Routine *r = tagOwner.get(t);
  return r != nullptr ? r : tableOwner.get(t->symbolTable);
}

bool Gen::isIntrinsic(Tag *t) {
  return t->moif != nullptr || owner(t) == nullptr;
}

String Gen::where(Node *p) {
  if (p == nullptr || p->info == nullptr || p->info->line == nullptr) {
    return "a68j";
  }
  return p->info->line->filename << ":" << p->info->line->number;
}

Moid *Gen::mode(Node *p) {
  while (p != nullptr) {
    if (p->type != nullptr && p->type->attribute != Attribute::SERIES_MODE &&
        p->type->attribute != Attribute::STOWED_MODE) {
      return p->type;
    }
    switch (p->attribute) {
      case Attribute::ENCLOSED_CLAUSE:
      case Attribute::UNIT:
      case Attribute::TERTIARY:
      case Attribute::SECONDARY:
      case Attribute::PRIMARY:
      case Attribute::LABELED_UNIT:
        p = p->attribute == Attribute::LABELED_UNIT ? p->sub->next : p->sub;
        break;
      default: return p->type;
    }
  }
  return nullptr;
}

Node *Gen::son(Node *p, Attribute a) {
  for (Node *q = p->sub; q != nullptr; q = q->next) {
    if (q->attribute == a) {
      return q;
    }
  }
  return nullptr;
}

}  // namespace a68c
