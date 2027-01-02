// C++ port of a68j's MoidsCheck.java, itself a port of ga68's
// a68-parser-moids-check.cc: mode checker routines.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC and
// fixes by Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/MoidsCheck.h"

#include "front/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using MoidsMisc::A68_DEPREF;
using MoidsMisc::A68_NO_DEPREF;
using MoidsMisc::ALIAS_DEFLEXING;
using MoidsMisc::FORCE_DEFLEXING;
using MoidsMisc::NO_DEFLEXING;
using MoidsMisc::SAFE_DEFLEXING;
using MoidsMisc::SKIP_DEFLEXING;

namespace MoidsCheck {

static bool isFlex(Moid *m);
static bool isRow(Moid *m);
static bool isRef(Moid *m);
static bool isFlexetyRow(A68 &a68, Moid *m);
static bool ifModeIsWell(A68 &a68, Moid *n);
static void modeCheckBounds(A68 &a68, Node *p);
static void modeCheckDeclarer(A68 &a68, Node *p);
static void modeCheckIdentityDeclaration(A68 &a68, Node *p);
static void modeCheckVariableDeclaration(A68 &a68, Node *p);
static void modeCheckRoutineText(A68 &a68, Node *p, Soid *y);
static void modeCheckProcDeclaration(A68 &a68, Node *p);
static void modeCheckBriefOpDeclaration(A68 &a68, Node *p);
static void modeCheckOpDeclaration(A68 &a68, Node *p);
static void modeCheckDeclarationList(A68 &a68, Node *p);
static void modeCheckSerial(A68 &a68, Ref<Soid *> r, Node *p, Soid *x, bool k);
static void modeCheckSerialUnits(A68 &a68, Node *p, Soid *x, Soid *y, Attribute att);
static void modeCheckUnitList(A68 &a68, Ref<Soid *> r, Node *p, Soid *x);
static Soid *modeCheckUnitList(A68 &a68, Ref<Soid *> r, Node *p, Soid *x, Soid *last);
static void modeCheckStructDisplay(A68 &a68, Ref<Soid *> r, Node *p, Ref<Pack *> fields);
static Soid *modeCheckStructDisplay(A68 &a68, Ref<Soid *> r, Node *p, Ref<Pack *> fields, Soid *last);
static void modeCheckGetSpecifiedMoids(A68 &a68, Node *p, Moid *u);
static void modeCheckUnitedCaseParts(A68 &a68, Ref<Soid *> ry, Node *p, Soid *x);
static void modeCheckUnitedCase(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckUnitList2(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckAccess(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckClosed(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckConditional2(A68 &a68, Ref<Soid *> ry, Node *p, Soid *x);
static void modeCheckConditional(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckIntCase2(A68 &a68, Ref<Soid *> ry, Node *p, Soid *x);
static void modeCheckIntCase(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckLoop2(A68 &a68, Node *p, Soid *y);
static void modeCheckLoop(A68 &a68, Node *p, Soid *y);
static void modeCheckEnclosed(A68 &a68, Node *p, Soid *x, Soid *y);
static Tag *searchTableForOperator(A68 &a68, Tag *t, String n, Moid *x, Moid *y);
static Tag *searchTableChainForOperator(A68 &a68, Table *s, String n, Moid *x, Moid *y);
static Tag *findOperator(A68 &a68, Table *s, String n, Moid *x, Moid *y);
static void modeCheckMonadicOperator(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckMonadicFormula(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckFormula(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckAssignation(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckIdentityRelation(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckBoolFunction(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckCast(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckAssertion(A68 &a68, Node *p);
static void modeCheckArgumentList(A68 &a68, Ref<Soid *> r, Node *p, Ref<Pack *> x, Ref<Pack *> v,
                                  Ref<Pack *> w);
static void modeCheckArgumentList2(A68 &a68, Node *p, Pack *x, Soid *y, Ref<Pack *> v, Ref<Pack *> w);
static void modeCheckMeekInt(A68 &a68, Node *p);
static void modeCheckTrimmer(A68 &a68, Node *p);
static void modeCheckIndexer(A68 &a68, Node *p, int *subs, int *trims);
static void modeCheckCall(A68 &a68, Node *p, Moid *n, Soid *x, Soid *y);
static void modeCheckSlice(A68 &a68, Node *p, Moid *ori, Soid *x, Soid *y);
static Attribute modeCheckSpecification(A68 &a68, Node *p, Soid *x, Soid *y);
static void modeCheckSelection(A68 &a68, Node *p, Soid *x, Soid *y);
static void checkGenieFormat(A68 &a68, Node *p);
static int countUnits(Node *p);
static void modeCheckFormatText(A68 &a68, Node *p);
static void modeCheckUnit(A68 &a68, Node *p, Soid *x, Soid *y);
static String holeLanguage(Node *p);
static void modeCheckModuleText(A68 &a68, Node *p);
static void modeCheckModuleDeclaration(A68 &a68, Node *p);

// Macros of a68.h / a68-types.h used in this file.

// IS_FLEX (m).
static bool isFlex(Moid *m) {
  return m->attribute == FLEX_SYMBOL;
}

// IS_ROW (m).
static bool isRow(Moid *m) {
  return m->attribute == ROW_SYMBOL;
}

// IS_REF (m).
static bool isRef(Moid *m) {
  return m->attribute == REF_SYMBOL;
}

// IS_FLEXETY_ROW (m).
static bool isFlexetyRow(A68 &a68, Moid *m) {
  return (isFlex(m) || isRow(m) || m == a68.modes.STRING);
}

// A68_IF_MODE_IS_WELL (n).
static bool ifModeIsWell(A68 &a68, Moid *n) {
  return !(n == a68.modes.ERROR || n == a68.modes.UNDEFINED);
}

// Forward declarations of some of the functions defined below: not needed in Java.

// Driver for mode checker (a68_mode_checker).
void modeChecker(A68 &a68, Node *p) {
  if (p->is(PACKET)) {
    p = p->sub;

    if (p->is(PARTICULAR_PROGRAM)) {
      a68.topSoidList = nullptr;
      Soid *x = new Soid(), *y = new Soid();
      MoidsMisc::makeSoid(a68, x, STRONG, a68.modes.VOID, STOP);
      modeCheckEnclosed(a68, p->sub, x, y);
      p->type = y->type;
    } else if (p->is(PRELUDE_PACKET)) {
      modeCheckModuleDeclaration(a68, p->sub);
    }
  }
}

// Mode check on bounds (mode_check_bounds).
static void modeCheckBounds(A68 &a68, Node *p) {
  if (p == nullptr) {
    return;
  } else if (p->is(UNIT)) {
    Soid *x = new Soid(), *y = new Soid();
    MoidsMisc::makeSoid(a68, x, STRONG, a68.modes.INT, STOP);
    modeCheckUnit(a68, p, x, y);
    if (!MoidsMisc::isCoercibleInContext(a68, y, x, SAFE_DEFLEXING)) {
      MoidsDiagnostics::cannotCoerce(a68, p, y->type, a68.modes.INT, MEEK, SAFE_DEFLEXING, UNIT);
    }
    modeCheckBounds(a68, p->next);
  } else {
    modeCheckBounds(a68, p->sub);
    modeCheckBounds(a68, p->next);
  }
}

// Mode check declarer (mode_check_declarer).
static void modeCheckDeclarer(A68 &a68, Node *p) {
  if (p == nullptr) {
    return;
  } else if (p->is(BOUNDS)) {
    modeCheckBounds(a68, p->sub);
    modeCheckDeclarer(a68, p->next);
  } else {
    modeCheckDeclarer(a68, p->sub);
    modeCheckDeclarer(a68, p->next);
  }
}

// Mode check identity declaration (mode_check_identity_declaration).
static void modeCheckIdentityDeclaration(A68 &a68, Node *p) {
  if (p != nullptr) {
    switch (p->attribute) {
      case DECLARER:
        modeCheckDeclarer(a68, p->sub);
        modeCheckIdentityDeclaration(a68, p->next);
        break;
      case DEFINING_IDENTIFIER: {
        Soid *x = new Soid(), *y = new Soid();
        MoidsMisc::makeSoid(a68, x, STRONG, p->type, STOP);
        modeCheckUnit(a68, p->next->next, x, y);
        if (!MoidsMisc::isCoercibleInContext(a68, y, x, SAFE_DEFLEXING)) {
          MoidsDiagnostics::cannotCoerce(a68, p->next->next, y->type, x->type, STRONG, SAFE_DEFLEXING, UNIT);
        } else if (x->type != y->type) {
          // Check for instance, REF INT i = LOC REF INT.
          MoidsDiagnostics::semanticPitfall(a68, p->next->next, x->type, IDENTITY_DECLARATION, GENERATOR);
        }
        break;
      }
      default:
        modeCheckIdentityDeclaration(a68, p->sub);
        modeCheckIdentityDeclaration(a68, p->next);
        break;
    }
  }
}

// Mode check variable declaration (mode_check_variable_declaration).
static void modeCheckVariableDeclaration(A68 &a68, Node *p) {
  if (p != nullptr) {
    switch (p->attribute) {
      case DECLARER:
        modeCheckDeclarer(a68, p->sub);
        modeCheckVariableDeclaration(a68, p->next);
        break;
      case DEFINING_IDENTIFIER:
        if (Parser::whether(a68, p, DEFINING_IDENTIFIER, ASSIGN_SYMBOL, UNIT)) {
          Soid *x = new Soid(), *y = new Soid();
          MoidsMisc::makeSoid(a68, x, STRONG, p->type->sub, STOP);
          modeCheckUnit(a68, p->next->next, x, y);
          if (!MoidsMisc::isCoercibleInContext(a68, y, x, FORCE_DEFLEXING)) {
            MoidsDiagnostics::cannotCoerce(a68, p, y->type, x->type, STRONG, FORCE_DEFLEXING, UNIT);
          } else if (x->type->sub != y->type) {
            // Check for instance, REF INT i = LOC REF INT.
            MoidsDiagnostics::semanticPitfall(a68, p->next->next, x->type, VARIABLE_DECLARATION, GENERATOR);
          }
        }
        break;
      default:
        modeCheckVariableDeclaration(a68, p->sub);
        modeCheckVariableDeclaration(a68, p->next);
        break;
    }
  }
}

// Mode check routine text (mode_check_routine_text).
static void modeCheckRoutineText(A68 &a68, Node *p, Soid *y) {
  Soid *w = new Soid();

  if (p->is(PARAMETER_PACK)) {
    modeCheckDeclarer(a68, p->sub);
    p = p->next;
  }

  modeCheckDeclarer(a68, p->sub);
  MoidsMisc::makeSoid(a68, w, STRONG, p->type, STOP);
  modeCheckUnit(a68, p->next->next, w, y);
  if (!MoidsMisc::isCoercibleInContext(a68, y, w, FORCE_DEFLEXING)) {
    MoidsDiagnostics::cannotCoerce(a68, p->next->next, y->type, w->type, STRONG, FORCE_DEFLEXING, UNIT);
  }
}

// Mode check proc declaration (mode_check_proc_declaration).
static void modeCheckProcDeclaration(A68 &a68, Node *p) {
  if (p == nullptr) {
    return;
  } else if (p->is(ROUTINE_TEXT)) {
    Soid *x = new Soid(), *y = new Soid();
    // Sic: x is set up but never used.
    MoidsMisc::makeSoid(a68, x, STRONG, nullptr, STOP);
    modeCheckRoutineText(a68, p->sub, y);
  } else {
    modeCheckProcDeclaration(a68, p->sub);
    modeCheckProcDeclaration(a68, p->next);
  }
}

// Mode check brief op declaration (mode_check_brief_op_declaration).
static void modeCheckBriefOpDeclaration(A68 &a68, Node *p) {
  if (p == nullptr) {
    return;
  } else if (p->is(DEFINING_OPERATOR)) {
    Soid *y = new Soid();

    if (p->type != p->next->next->type) {
      Soid *y2 = new Soid(), *x = new Soid();
      MoidsMisc::makeSoid(a68, y2, NO_SORT, p->next->next->type, STOP);
      MoidsMisc::makeSoid(a68, x, NO_SORT, p->type, STOP);
      MoidsDiagnostics::cannotCoerce(a68, p->next->next, y2->type, x->type, STRONG, SKIP_DEFLEXING,
                                     ROUTINE_TEXT);
    }
    modeCheckRoutineText(a68, p->next->next->sub, y);
  } else {
    modeCheckBriefOpDeclaration(a68, p->sub);
    modeCheckBriefOpDeclaration(a68, p->next);
  }
}

// Mode check op declaration (mode_check_op_declaration).
static void modeCheckOpDeclaration(A68 &a68, Node *p) {
  if (p == nullptr) {
    return;
  } else if (p->is(DEFINING_OPERATOR)) {
    Soid *y = new Soid(), *x = new Soid();
    MoidsMisc::makeSoid(a68, x, STRONG, p->type, STOP);
    modeCheckUnit(a68, p->next->next, x, y);
    if (!MoidsMisc::isCoercibleInContext(a68, y, x, SAFE_DEFLEXING)) {
      MoidsDiagnostics::cannotCoerce(a68, p->next->next, y->type, x->type, STRONG, SAFE_DEFLEXING, UNIT);
    }
  } else {
    modeCheckOpDeclaration(a68, p->sub);
    modeCheckOpDeclaration(a68, p->next);
  }
}

// Mode check declaration list (mode_check_declaration_list).
static void modeCheckDeclarationList(A68 &a68, Node *p) {
  if (p != nullptr) {
    switch (p->attribute) {
      case IDENTITY_DECLARATION: modeCheckIdentityDeclaration(a68, p->sub); break;
      case VARIABLE_DECLARATION: modeCheckVariableDeclaration(a68, p->sub); break;
      case MODE_DECLARATION: modeCheckDeclarer(a68, p->sub); break;
      case PROCEDURE_DECLARATION:
      case PROCEDURE_VARIABLE_DECLARATION: modeCheckProcDeclaration(a68, p->sub); break;
      case BRIEF_OPERATOR_DECLARATION: modeCheckBriefOpDeclaration(a68, p->sub); break;
      case OPERATOR_DECLARATION: modeCheckOpDeclaration(a68, p->sub); break;
      default:
        modeCheckDeclarationList(a68, p->sub);
        modeCheckDeclarationList(a68, p->next);
        break;
    }
  }
}

// Mode check serial clause (mode_check_serial).
static void modeCheckSerial(A68 &a68, Ref<Soid *> r, Node *p, Soid *x, bool k) {
  if (p == nullptr) {
    return;
  } else if (p->is(INITIALISER_SERIES)) {
    modeCheckSerial(a68, r, p->sub, x, false);
    modeCheckSerial(a68, r, p->next, x, k);
  } else if (p->is(DECLARATION_LIST)) {
    modeCheckDeclarationList(a68, p->sub);
  } else if (Parser::isOneOf(a68, p, LABEL, SEMI_SYMBOL, EXIT_SYMBOL)) {
    modeCheckSerial(a68, r, p->next, x, k);
  } else if (Parser::isOneOf(a68, p, SERIAL_CLAUSE, ENQUIRY_CLAUSE)) {
    if (p->next != nullptr) {
      if (p->next->is(EXIT_SYMBOL) || p->next->is(END_SYMBOL) || p->next->is(CLOSE_SYMBOL)) {
        modeCheckSerial(a68, r, p->sub, x, true);
      } else {
        modeCheckSerial(a68, r, p->sub, x, false);
      }
      modeCheckSerial(a68, r, p->next, x, k);
    } else {
      modeCheckSerial(a68, r, p->sub, x, true);
    }
  } else if (p->is(LABELED_UNIT)) {
    modeCheckSerial(a68, r, p->sub, x, k);
  } else if (p->is(UNIT)) {
    Soid *y = new Soid();

    if (k) {
      modeCheckUnit(a68, p, x, y);
    } else {
      Soid *w = new Soid();
      MoidsMisc::makeSoid(a68, w, STRONG, a68.modes.VOID, STOP);
      modeCheckUnit(a68, p, w, y);
    }
    if (p->next != nullptr) {
      modeCheckSerial(a68, r, p->next, x, k);
    } else {
      if (k) {
        MoidsMisc::addToSoidList(a68, r, p, y);
      }
    }
  }
}

// Mode check serial clause units (mode_check_serial_units).
static void modeCheckSerialUnits(A68 &a68, Node *p, Soid *x, Soid *y, Attribute att) {
  // att is unused, as in C.
  Ref<Soid *> topSl = box<Soid *>(nullptr);

  modeCheckSerial(a68, topSl, p->sub, x, true);
  if (MoidsMisc::isBalanced(a68, p, topSl.val(), x->sort)) {
    Moid *result = MoidsMisc::packSoidsInMoid(a68, topSl.val(), SERIES_MODE);
    MoidsMisc::makeSoid(a68, y, x->sort, result, SERIAL_CLAUSE);
  } else {
    MoidsMisc::makeSoid(a68, y, x->sort, (x->type != nullptr ? x->type : a68.modes.ERROR), STOP);
  }

  MoidsMisc::freeSoidList(a68, topSl.val());
}

// Mode check unit list (mode_check_unit_list).
static void modeCheckUnitList(A68 &a68, Ref<Soid *> r, Node *p, Soid *x) {
  modeCheckUnitList(a68, r, p, x, nullptr);
}

// Mode check unit list (mode_check_unit_list), appending to the list R
// from LAST on, the element of R appended last or null (see
// MoidsMisc#addToSoidList(A68, Ref, Soid, Node, Soid)); returns the
// element appended last. ga68 passes no LAST and walks R from its start
// for every unit, which is quadratic in the number of units.
static Soid *modeCheckUnitList(A68 &a68, Ref<Soid *> r, Node *p, Soid *x, Soid *last) {
  if (p == nullptr) {
    return last;
  } else if (p->is(UNIT_LIST)) {
    last = modeCheckUnitList(a68, r, p->sub, x, last);
    return modeCheckUnitList(a68, r, p->next, x, last);
  } else if (p->is(COMMA_SYMBOL)) {
    return modeCheckUnitList(a68, r, p->next, x, last);
  } else if (p->is(UNIT)) {
    Soid *y = new Soid();
    modeCheckUnit(a68, p, x, y);
    last = MoidsMisc::addToSoidList(a68, r, last, p, y);
    return modeCheckUnitList(a68, r, p->next, x, last);
  }
  return last;
}

// Mode check struct display (mode_check_struct_display).
static void modeCheckStructDisplay(A68 &a68, Ref<Soid *> r, Node *p, Ref<Pack *> fields) {
  modeCheckStructDisplay(a68, r, p, fields, nullptr);
}

// Mode check struct display (mode_check_struct_display), appending to
// the list R from LAST on and returning the element appended last, as
// modeCheckUnitList does.
static Soid *modeCheckStructDisplay(A68 &a68, Ref<Soid *> r, Node *p, Ref<Pack *> fields, Soid *last) {
  if (p == nullptr) {
    return last;
  } else if (p->is(UNIT_LIST)) {
    last = modeCheckStructDisplay(a68, r, p->sub, fields, last);
    return modeCheckStructDisplay(a68, r, p->next, fields, last);
  } else if (p->is(COMMA_SYMBOL)) {
    return modeCheckStructDisplay(a68, r, p->next, fields, last);
  } else if (p->is(UNIT)) {
    Soid *x = new Soid(), *y = new Soid();

    if (fields.get() != nullptr) {
      MoidsMisc::makeSoid(a68, x, STRONG, fields.get()->type, STOP);
      fields.set(fields.get()->next);
    } else {
      MoidsMisc::makeSoid(a68, x, STRONG, nullptr, STOP);
    }
    modeCheckUnit(a68, p, x, y);
    last = MoidsMisc::addToSoidList(a68, r, last, p, y);
    return modeCheckStructDisplay(a68, r, p->next, fields, last);
  }
  return last;
}

// Mode check get specified moids (mode_check_get_specified_moids).
static void modeCheckGetSpecifiedMoids(A68 &a68, Node *p, Moid *u) {
  for (; p != nullptr; p = p->next) {
    if (Parser::isOneOf(a68, p, SPECIFIED_UNIT_LIST, SPECIFIED_UNIT)) {
      modeCheckGetSpecifiedMoids(a68, p->sub, u);
    } else if (p->is(SPECIFIER)) {
      Moid *m = p->sub->next->type;
      ModeBuilder::addModeToPack(a68, ref(&u->pack), m, nullptr, m->node);
    }
  }
}

// Mode check specified unit list (mode_check_specified_unit_list).
// Not static in C.
void modeCheckSpecifiedUnitList(A68 &a68, Ref<Soid *> r, Node *p, Soid *x, Moid *u) {
  for (; p != nullptr; p = p->next) {
    if (Parser::isOneOf(a68, p, SPECIFIED_UNIT_LIST, SPECIFIED_UNIT)) {
      modeCheckSpecifiedUnitList(a68, r, p->sub, x, u);
    } else if (p->is(SPECIFIER)) {
      Moid *m = p->sub->next->type;
      if (u != nullptr && !MoidsMisc::isUnitable(a68, m, u, SAFE_DEFLEXING)) {
        Fmt m1 = Fmt::moid(a68, m);
        Fmt m2 = Fmt::moid(a68, u);
        a68.diagnostics->error(p, "%e is neither component nor subset of %e", m1, m2);
      }

    } else if (p->is(UNIT)) {
      Soid *y = new Soid();
      modeCheckUnit(a68, p, x, y);
      MoidsMisc::addToSoidList(a68, r, p, y);
    }
  }
}

// Mode check united case parts (mode_check_united_case_parts).
static void modeCheckUnitedCaseParts(A68 &a68, Ref<Soid *> ry, Node *p, Soid *x) {
  Soid *enqExpct = new Soid(), *enqYield = new Soid();
  Moid *u = nullptr, *v = nullptr, *w = nullptr;
  // Check the CASE part and deduce the united mode.
  MoidsMisc::makeSoid(a68, enqExpct, MEEK, nullptr, STOP);
  modeCheckSerialUnits(a68, p->sub->next, enqExpct, enqYield, ENQUIRY_CLAUSE);
  // Deduce the united mode from the enquiry clause.
  // This requires balancing.
  u = enqYield->type;
  Ref<Moid *> uRef = box<Moid *>(u);
  MoidsMisc::absorbSeriesPack(a68, uRef);
  u = uRef.val();
  u->dim = ModeBuilder::countPackMembers(a68, u->pack);
  if (u->dim == 1) {
    u = u->pack->type;
  } else {
    Moid *united, *balanced;
    united = MoidsMisc::makeUnitedMode(a68, u);
    balanced = MoidsMisc::getBalancedModeOrNoMode(a68, united, STRONG, A68_NO_DEPREF, SAFE_DEFLEXING);
    if (balanced != nullptr) {
      u = balanced;
    }
  }
  u = MoidsMisc::deprefCompletely(a68, u);
  // Also deduce the united mode from the specifiers.
  v = Parser::newMoid(a68);
  v->attribute = SERIES_MODE;
  modeCheckGetSpecifiedMoids(a68, p->next->sub->next, v);
  v = MoidsMisc::makeUnitedMode(a68, v);
  // Determine a resulting union.
  if (u == a68.modes.HIP) {
    w = v;
  } else {
    if (u->attribute == UNION_SYMBOL) {
      bool *uv = new bool[1], *vu = new bool[1], *some = new bool[1]();
      MoidsMisc::investigateFirmRelations(a68, u->pack, v->pack, uv, some);
      MoidsMisc::investigateFirmRelations(a68, v->pack, u->pack, vu, some);
      if (uv[0] && vu[0]) {
        // Every component has a specifier.
        w = u;
      } else if (!uv[0] && !vu[0]) {
        // Hmmmm ... let the coercer sort it out.
        w = u;
      } else {
        // This is all the balancing we allow here for the moment. Firmly
        // related subsets are not valid so we absorb them. If this
        // doesn't solve it then we get a coercion-error later.
        w = MoidsMisc::absorbRelatedSubsets(a68, u);
      }
    } else {
      Fmt m = Fmt::moid(a68, u);
      a68.diagnostics->error(p->sub->next, "%e is not a united mode", m);
      return;
    }
  }
  p->sub->type = w;
  p = p->next;
  // Check the IN part.
  modeCheckSpecifiedUnitList(a68, ry, p->sub->next, x, w);
  // OUSE, OUT, ESAC.
  if ((p = p->next) != nullptr) {
    if (Parser::isOneOf(a68, p, OUT_PART, CHOICE)) {
      modeCheckSerial(a68, ry, p->sub->next, x, true);
    } else if (Parser::isOneOf(a68, p, CONFORMITY_OUSE_PART, BRIEF_CONFORMITY_OUSE_PART)) {
      modeCheckUnitedCaseParts(a68, ry, p->sub, x);
    }
  }
}

// Mode check united case (mode_check_united_case).
static void modeCheckUnitedCase(A68 &a68, Node *p, Soid *x, Soid *y) {
  Ref<Soid *> topSl = box<Soid *>(nullptr);

  modeCheckUnitedCaseParts(a68, topSl, p, x);
  if (!MoidsMisc::isBalanced(a68, p, topSl.val(), x->sort)) {
    if (x->type != nullptr) {
      MoidsMisc::makeSoid(a68, y, x->sort, x->type, CONFORMITY_CLAUSE);
    } else {
      MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
    }
  } else {
    Moid *z = MoidsMisc::packSoidsInMoid(a68, topSl.val(), SERIES_MODE);
    MoidsMisc::makeSoid(a68, y, x->sort, z, CONFORMITY_CLAUSE);
  }
  MoidsMisc::freeSoidList(a68, topSl.val());
}

// Mode check unit list 2 (mode_check_unit_list_2).
static void modeCheckUnitList2(A68 &a68, Node *p, Soid *x, Soid *y) {
  Ref<Soid *> topSl = box<Soid *>(nullptr);

  if (x->type != nullptr) {
    if (isFlex(x->type)) {
      Soid *y2 = new Soid();
      MoidsMisc::makeSoid(a68, y2, x->sort, x->type->sub->slice, STOP);
      modeCheckUnitList(a68, topSl, p->sub, y2);
    } else if (isRow(x->type)) {
      Soid *y2 = new Soid();
      MoidsMisc::makeSoid(a68, y2, x->sort, x->type->slice, STOP);
      modeCheckUnitList(a68, topSl, p->sub, y2);
    } else if (x->type->attribute == STRUCT_SYMBOL) {
      Ref<Pack *> y2 = box<Pack *>(x->type->pack);
      modeCheckStructDisplay(a68, topSl, p->sub, y2);
    } else {
      modeCheckUnitList(a68, topSl, p->sub, x);
    }
  } else {
    modeCheckUnitList(a68, topSl, p->sub, x);
  }

  MoidsMisc::makeSoid(a68, y, STRONG, MoidsMisc::packSoidsInMoid(a68, topSl.val(), STOWED_MODE), STOP);
  MoidsMisc::freeSoidList(a68, topSl.val());
}

// Mode check access (mode_check_access).
static void modeCheckAccess(A68 &a68, Node *p, Soid *x, Soid *y) {
  for (Node *q = p; q != nullptr; q = q->next) {
    if (q->is(ENCLOSED_CLAUSE)) {
      modeCheckEnclosed(a68, q, x, y);
      p->type = y->type;
    }
  }
}

// Mode check closed (mode_check_closed).
static void modeCheckClosed(A68 &a68, Node *p, Soid *x, Soid *y) {
  if (p == nullptr) {
    return;
  } else if (p->is(SERIAL_CLAUSE)) {
    modeCheckSerialUnits(a68, p, x, y, SERIAL_CLAUSE);
  } else if (Parser::isOneOf(a68, p, OPEN_SYMBOL, BEGIN_SYMBOL)) {
    modeCheckClosed(a68, p->next, x, y);
  }
  p->type = y->type;
}

// Mode check collateral (mode_check_collateral).
// Not static in C.
void modeCheckCollateral(A68 &a68, Node *p, Soid *x, Soid *y) {
  if (p == nullptr) {
    return;
  } else if (Parser::whether(a68, p, BEGIN_SYMBOL, END_SYMBOL) ||
             Parser::whether(a68, p, OPEN_SYMBOL, CLOSE_SYMBOL)) {
    if (x->sort == STRONG) {
      if (x->type == nullptr) {
        a68.diagnostics->error(p, "vacuum cannot have row elements (use a %qs generator)",
                               Keywords::stropKeyword(a68, "REF MODE"));
      } else if (isFlexetyRow(a68, x->type)) {
        MoidsMisc::makeSoid(a68, y, STRONG, a68.modes.VACUUM, STOP);
      } else {
        // The syntax only allows vacuums in strong contexts with rowed
        // modes.  See rule 33d.
        Fmt m = Fmt::moid(a68, x->type);
        a68.diagnostics->error(p, "a vacuum is not a valid %e", m);
        MoidsMisc::makeSoid(a68, y, STRONG, a68.modes.ERROR, STOP);
      }
    } else {
      // Without this message an operand or a primary () would reach the
      // code generator with an undefined mode.
      Fmt s = Fmt::sort(x->sort);
      a68.diagnostics->error(p, "a vacuum cannot be used in %e context", s);
      MoidsMisc::makeSoid(a68, y, STRONG, a68.modes.ERROR, STOP);
    }
  } else {
    if (p->is(UNIT_LIST)) {
      modeCheckUnitList2(a68, p, x, y);
    } else if (Parser::isOneOf(a68, p, OPEN_SYMBOL, BEGIN_SYMBOL)) {
      modeCheckCollateral(a68, p->next, x, y);
    }
    p->type = y->type;
  }
}

// Mode check conditional 2 (mode_check_conditional_2).
static void modeCheckConditional2(A68 &a68, Ref<Soid *> ry, Node *p, Soid *x) {
  Soid *enqExpct = new Soid(), *enqYield = new Soid();

  MoidsMisc::makeSoid(a68, enqExpct, MEEK, a68.modes.BOOL, STOP);
  modeCheckSerialUnits(a68, p->sub->next, enqExpct, enqYield, ENQUIRY_CLAUSE);
  if (!MoidsMisc::isCoercibleInContext(a68, enqYield, enqExpct, SAFE_DEFLEXING)) {
    MoidsDiagnostics::cannotCoerce(a68, p, enqYield->type, enqExpct->type, MEEK, SAFE_DEFLEXING,
                                   ENQUIRY_CLAUSE);
  }
  p = p->next;
  modeCheckSerial(a68, ry, p->sub->next, x, true);
  if ((p = p->next) != nullptr) {
    if (Parser::isOneOf(a68, p, ELSE_PART, CHOICE)) {
      modeCheckSerial(a68, ry, p->sub->next, x, true);
    } else if (Parser::isOneOf(a68, p, ELIF_PART, BRIEF_ELIF_PART)) {
      modeCheckConditional2(a68, ry, p->sub, x);
    }
  }
}

// Mode check conditional (mode_check_conditional).
static void modeCheckConditional(A68 &a68, Node *p, Soid *x, Soid *y) {
  Ref<Soid *> topSl = box<Soid *>(nullptr);
  modeCheckConditional2(a68, topSl, p, x);
  if (!MoidsMisc::isBalanced(a68, p, topSl.val(), x->sort)) {
    if (x->type != nullptr) {
      MoidsMisc::makeSoid(a68, y, x->sort, x->type, CONDITIONAL_CLAUSE);
    } else {
      MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
    }
  } else {
    Moid *z = MoidsMisc::packSoidsInMoid(a68, topSl.val(), SERIES_MODE);
    MoidsMisc::makeSoid(a68, y, x->sort, z, CONDITIONAL_CLAUSE);
  }
  MoidsMisc::freeSoidList(a68, topSl.val());
}

// Mode check int case 2 (mode_check_int_case_2).
static void modeCheckIntCase2(A68 &a68, Ref<Soid *> ry, Node *p, Soid *x) {
  Soid *enqExpct = new Soid(), *enqYield = new Soid();
  MoidsMisc::makeSoid(a68, enqExpct, MEEK, a68.modes.INT, STOP);
  modeCheckSerialUnits(a68, p->sub->next, enqExpct, enqYield, ENQUIRY_CLAUSE);
  if (!MoidsMisc::isCoercibleInContext(a68, enqYield, enqExpct, SAFE_DEFLEXING)) {
    MoidsDiagnostics::cannotCoerce(a68, p, enqYield->type, enqExpct->type, MEEK, SAFE_DEFLEXING,
                                   ENQUIRY_CLAUSE);
  }
  p = p->next;
  modeCheckUnitList(a68, ry, p->sub->next, x);
  if ((p = p->next) != nullptr) {
    if (Parser::isOneOf(a68, p, OUT_PART, CHOICE)) {
      modeCheckSerial(a68, ry, p->sub->next, x, true);
    } else if (Parser::isOneOf(a68, p, CASE_OUSE_PART, BRIEF_OUSE_PART)) {
      modeCheckIntCase2(a68, ry, p->sub, x);
    }
  }
}

// Mode check int case (mode_check_int_case).
static void modeCheckIntCase(A68 &a68, Node *p, Soid *x, Soid *y) {
  Ref<Soid *> topSl = box<Soid *>(nullptr);
  modeCheckIntCase2(a68, topSl, p, x);
  if (!MoidsMisc::isBalanced(a68, p, topSl.val(), x->sort)) {
    if (x->type != nullptr) {
      MoidsMisc::makeSoid(a68, y, x->sort, x->type, CASE_CLAUSE);
    } else {
      MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
    }
  } else {
    Moid *z = MoidsMisc::packSoidsInMoid(a68, topSl.val(), SERIES_MODE);
    MoidsMisc::makeSoid(a68, y, x->sort, z, CASE_CLAUSE);
  }
  MoidsMisc::freeSoidList(a68, topSl.val());
}

// Mode check loop 2 (mode_check_loop_2).
static void modeCheckLoop2(A68 &a68, Node *p, Soid *y) {
  if (p == nullptr) {
    return;
  } else if (p->is(FOR_PART)) {
    modeCheckLoop2(a68, p->next, y);
  } else if (Parser::isOneOf(a68, p, FROM_PART, BY_PART, TO_PART)) {
    Soid *ix = new Soid(), *iy = new Soid();
    MoidsMisc::makeSoid(a68, ix, STRONG, a68.modes.INT, STOP);
    modeCheckUnit(a68, p->sub->next, ix, iy);
    if (!MoidsMisc::isCoercibleInContext(a68, iy, ix, SAFE_DEFLEXING)) {
      MoidsDiagnostics::cannotCoerce(a68, p->sub->next, iy->type, a68.modes.INT, MEEK, SAFE_DEFLEXING,
                                     ENQUIRY_CLAUSE);
    }
    modeCheckLoop2(a68, p->next, y);
  } else if (p->is(WHILE_PART)) {
    Soid *enqExpct = new Soid(), *enqYield = new Soid();
    MoidsMisc::makeSoid(a68, enqExpct, MEEK, a68.modes.BOOL, STOP);
    modeCheckSerialUnits(a68, p->sub->next, enqExpct, enqYield, ENQUIRY_CLAUSE);
    if (!MoidsMisc::isCoercibleInContext(a68, enqYield, enqExpct, SAFE_DEFLEXING)) {
      MoidsDiagnostics::cannotCoerce(a68, p, enqYield->type, enqExpct->type, MEEK, SAFE_DEFLEXING,
                                     ENQUIRY_CLAUSE);
    }
    modeCheckLoop2(a68, p->next, y);
  } else if (Parser::isOneOf(a68, p, DO_PART, ALT_DO_PART)) {
    Ref<Soid *> z = box<Soid *>(nullptr);
    Node *doP = p->sub->next;
    Soid *ix = new Soid();
    MoidsMisc::makeSoid(a68, ix, STRONG, a68.modes.VOID, STOP);
    if (doP->is(SERIAL_CLAUSE)) {
      modeCheckSerial(a68, z, doP, ix, true);
    }
    MoidsMisc::freeSoidList(a68, z.val());
  }
}

// Mode check loop (mode_check_loop).
static void modeCheckLoop(A68 &a68, Node *p, Soid *y) {
  Soid *z = nullptr;
  // Sic: z is NO_SOID; mode_check_loop_2 only passes it along.
  modeCheckLoop2(a68, p, z);
  MoidsMisc::makeSoid(a68, y, STRONG, a68.modes.VOID, STOP);
}

// Mode check enclosed (mode_check_enclosed).
static void modeCheckEnclosed(A68 &a68, Node *p, Soid *x, Soid *y) {
  if (p == nullptr) {
    return;
  } else if (p->is(ENCLOSED_CLAUSE)) {
    modeCheckEnclosed(a68, p->sub, x, y);
  } else if (p->is(CLOSED_CLAUSE)) {
    modeCheckClosed(a68, p->sub, x, y);
  } else if (p->is(ACCESS_CLAUSE)) {
    modeCheckAccess(a68, p->sub, x, y);
  } else if (p->is(PARALLEL_CLAUSE)) {
    modeCheckCollateral(a68, p->sub->next->sub, x, y);
    MoidsMisc::makeSoid(a68, y, STRONG, a68.modes.VOID, STOP);
    p->sub->next->type = a68.modes.VOID;
  } else if (p->is(COLLATERAL_CLAUSE)) {
    modeCheckCollateral(a68, p->sub, x, y);
  } else if (p->is(CONDITIONAL_CLAUSE)) {
    modeCheckConditional(a68, p->sub, x, y);
  } else if (p->is(CASE_CLAUSE)) {
    modeCheckIntCase(a68, p->sub, x, y);
  } else if (p->is(CONFORMITY_CLAUSE)) {
    modeCheckUnitedCase(a68, p->sub, x, y);
  } else if (p->is(LOOP_CLAUSE)) {
    modeCheckLoop(a68, p->sub, y);
  }

  p->type = y->type;
}

// Search table for operator (search_table_for_operator).
static Tag *searchTableForOperator(A68 &a68, Tag *t, String n, Moid *x, Moid *y) {
  if (MoidsMisc::isModeIsntWell(a68, x)) {
    return a68.parserState.errorTag;
  } else if (y != nullptr && MoidsMisc::isModeIsntWell(a68, y)) {
    return a68.parserState.errorTag;
  }

  // An operator that was declared without operands: the declaration is
  // reported, a formula with it is not reported again.
  bool broken = false;
  for (; t != nullptr; t = t->next) {
    if (t->node->info->symbol.same(n) || t->node->info->symbol.equals(n)) {
      Pack *p = t->type->pack;
      if (p == nullptr) {
        broken = true;
        continue;
      }
      if (MoidsMisc::isCoercible(a68, x, p->type, FIRM, ALIAS_DEFLEXING)) {
        p = p->next;
        if (p == nullptr && y == nullptr) {
          // Matched in case of a monadic.
          return t;
        } else if (p != nullptr && y != nullptr &&
                   MoidsMisc::isCoercible(a68, y, p->type, FIRM, ALIAS_DEFLEXING)) {
          // Matched in case of a dyadic.
          return t;
        }
      }
    }
  }
  return broken ? a68.parserState.errorTag : nullptr;
}

// Search chain of symbol tables and return matching operator "x n y" or
// "n x" (search_table_chain_for_operator).
static Tag *searchTableChainForOperator(A68 &a68, Table *s, String n, Moid *x, Moid *y) {
  if (MoidsMisc::isModeIsntWell(a68, x)) {
    return a68.parserState.errorTag;
  } else if (y != nullptr && MoidsMisc::isModeIsntWell(a68, y)) {
    return a68.parserState.errorTag;
  }

  while (s != nullptr) {
    Tag *z = searchTableForOperator(a68, s->operators, n, x, y);
    if (z != nullptr) {
      return z;
    }
    s = s->previous;
  }
  return nullptr;
}

// Return a matching operator "x n y" (find_operator).
static Tag *findOperator(A68 &a68, Table *s, String n, Moid *x, Moid *y) {
  // Coercions to operand modes are FIRM.
  Moid *u, *v;
  Tag *z;
  // (A) Catch exceptions first.
  if (x == nullptr && y == nullptr) {
    return nullptr;
  } else if (MoidsMisc::isModeIsntWell(a68, x)) {
    return a68.parserState.errorTag;
  } else if (y != nullptr && MoidsMisc::isModeIsntWell(a68, y)) {
    return a68.parserState.errorTag;
  }

  // MONADs.
  if (x != nullptr && y == nullptr) {
    z = searchTableChainForOperator(a68, s, n, x, nullptr);
    if (z != nullptr) {
      return z;
    } else {
      // (B.2) A little trick to allow - (0, 1) or ABS (1, long pi).
      if (MoidsMisc::isCoercible(a68, x, a68.modes.COMPLEX, STRONG, SAFE_DEFLEXING)) {
        z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.COMPLEX, nullptr);
        if (z != nullptr) {
          return z;
        }
      }
      if (MoidsMisc::isCoercible(a68, x, a68.modes.LONG_COMPLEX, STRONG, SAFE_DEFLEXING)) {
        z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.LONG_COMPLEX, nullptr);
        if (z != nullptr) {
          return z;
        }
      }
      if (MoidsMisc::isCoercible(a68, x, a68.modes.LONG_LONG_COMPLEX, STRONG, SAFE_DEFLEXING)) {
        // Sic: the result of this search is not returned; it is
        // dropped (or overwritten below) and NO_TAG returned.
        z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.LONG_LONG_COMPLEX, nullptr);
      }
      // There is no such mode in the strict language, and every mode is
      // coercible to a missing one.
      if (a68.modes.WORD_COMPLEX != nullptr &&
          MoidsMisc::isCoercible(a68, x, a68.modes.WORD_COMPLEX, STRONG, SAFE_DEFLEXING)) {
        z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.WORD_COMPLEX, nullptr);
        if (z != nullptr) {
          return z;
        }
      }
    }
    return nullptr;
  }

  // DYADs.
  z = searchTableChainForOperator(a68, s, n, x, y);
  if (z != nullptr) {
    return z;
  }

  // (C.2) Vector and matrix "strong coercions" in standard environ.
  u = MoidsMisc::deprefCompletely(a68, x)->deflex();
  v = MoidsMisc::deprefCompletely(a68, y)->deflex();
  if ((u == a68.modes.ROW_REAL || u == a68.modes.ROW_ROW_REAL) ||
      (v == a68.modes.ROW_REAL || v == a68.modes.ROW_ROW_REAL) ||
      (u == a68.modes.ROW_COMPLEX || u == a68.modes.ROW_ROW_COMPLEX) ||
      (v == a68.modes.ROW_COMPLEX || v == a68.modes.ROW_ROW_COMPLEX)) {
    if (u == a68.modes.INT) {
      z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.REAL, y);
      if (z != nullptr) {
        return z;
      }
      z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.COMPLEX, y);
      if (z != nullptr) {
        return z;
      }
    } else if (v == a68.modes.INT) {
      z = searchTableForOperator(a68, a68.standenv->operators, n, x, a68.modes.REAL);
      if (z != nullptr) {
        return z;
      }
      z = searchTableForOperator(a68, a68.standenv->operators, n, x, a68.modes.COMPLEX);
      if (z != nullptr) {
        return z;
      }
    } else if (u == a68.modes.REAL) {
      z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.COMPLEX, y);
      if (z != nullptr) {
        return z;
      }
    } else if (v == a68.modes.REAL) {
      z = searchTableForOperator(a68, a68.standenv->operators, n, x, a68.modes.COMPLEX);
      if (z != nullptr) {
        return z;
      }
    }
  }

  // The RR abbreviated rules in RR 10.2.3.5:
  //
  // a) op P = (L real a, L int b) L real: a P L real(b);
  // b) op P = (L int a, L real b) L real: L real(a) P b;
  // c) op R = (L real a, L int b) bool: a R L real(b);
  // d) op R = (L int a, L real b) bool: L real(a) R b;
  // g) op <^,**,UP> = (L real a, int b) L real: ...;
  //
  // where P is one of +, -, ...
  //       R is one of +, -, ...
  //
  // define a full set of "cross-term" operators that combine int and real
  // operators.  Rather than enumerating all possible combinations in
  // stand_prelude, we resolve these here by "inlining" the corresponding `L
  // real(a) P b' expressions.
  //
  // Likewise for "and become" operators in RR 10.2.3.11:
  //
  // n) OP Q = (REF L REAL a, L INT b) REF L REAL: a Q L REAL (b);
  // o) OP Q = (REF L COMPL a, L INT b) REF L COMPL: a Q L COMPL (b);
  // p) OP Q = (REF L COMPL a, L REAL b) REF L COMPL: a Q L COMPL (b);
  // s) OP <PLUSAB,+:=> = (REF STRING a, CHAR b) REF STRING: a +:= STRING (b);
  // t) OP <PLUSTO,+=:> = (CHAR a, REF STRING b) REF STRING: STRING (a) +=: b;
  //
  // With Q being -:=, +:=, *:= or /:= or their synonyms.

  if (n.equals("**") || n.equals("^")) {
    return z;
  }

  u = MoidsMisc::makeSeriesFromMoids(a68, x, y);
  u = MoidsMisc::makeUnitedMode(a68, u);
  v = MoidsMisc::getBalancedMode(a68, u, STRONG, A68_NO_DEPREF, SAFE_DEFLEXING);
  z = searchTableForOperator(a68, a68.standenv->operators, n, v, v);
  if (z != nullptr) {
    return z;
  }

  if (MoidsMisc::isCoercibleSeries(a68, u, a68.modes.REAL, STRONG, SAFE_DEFLEXING)) {
    z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.REAL, a68.modes.REAL);
    if (z != nullptr) {
      return z;
    }
  }

  if (MoidsMisc::isCoercibleSeries(a68, u, a68.modes.LONG_REAL, STRONG, SAFE_DEFLEXING)) {
    z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.LONG_REAL, a68.modes.LONG_REAL);
    if (z != nullptr) {
      return z;
    }
  }

  if (MoidsMisc::isCoercibleSeries(a68, u, a68.modes.LONG_LONG_REAL, STRONG, SAFE_DEFLEXING)) {
    z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.LONG_LONG_REAL,
                               a68.modes.LONG_LONG_REAL);
    if (z != nullptr) {
      return z;
    }
  }

  if (MoidsMisc::isCoercibleSeries(a68, u, a68.modes.WORD_REAL, STRONG, SAFE_DEFLEXING)) {
    z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.WORD_REAL, a68.modes.WORD_REAL);
    if (z != nullptr) {
      return z;
    }
  }

  if (MoidsMisc::isCoercibleSeries(a68, u, a68.modes.COMPLEX, STRONG, SAFE_DEFLEXING)) {
    z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.COMPLEX, a68.modes.COMPLEX);
    if (z != nullptr) {
      return z;
    }
  }

  if (MoidsMisc::isCoercibleSeries(a68, u, a68.modes.LONG_COMPLEX, STRONG, SAFE_DEFLEXING)) {
    z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.LONG_COMPLEX,
                               a68.modes.LONG_COMPLEX);
    if (z != nullptr) {
      return z;
    }
  }

  if (MoidsMisc::isCoercibleSeries(a68, u, a68.modes.LONG_LONG_COMPLEX, STRONG, SAFE_DEFLEXING)) {
    z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.LONG_LONG_COMPLEX,
                               a68.modes.LONG_LONG_COMPLEX);
    if (z != nullptr) {
      return z;
    }
  }

  if (MoidsMisc::isCoercibleSeries(a68, u, a68.modes.WORD_COMPLEX, STRONG, SAFE_DEFLEXING)) {
    z = searchTableForOperator(a68, a68.standenv->operators, n, a68.modes.WORD_COMPLEX,
                               a68.modes.WORD_COMPLEX);
    if (z != nullptr) {
      return z;
    }
  }

  // Now allow for depreffing for REF REAL +:= INT and alike.
  v = MoidsMisc::getBalancedMode(a68, u, STRONG, A68_DEPREF, SAFE_DEFLEXING);
  z = searchTableForOperator(a68, a68.standenv->operators, n, v, v);
  if (z != nullptr) {
    return z;
  }

  return nullptr;
}

// Mode check monadic operator (mode_check_monadic_operator).
static void modeCheckMonadicOperator(A68 &a68, Node *p, Soid *x, Soid *y) {
  if (p != nullptr) {
    Tag *t;
    Moid *u = MoidsMisc::determineUniqueMode(a68, y, SAFE_DEFLEXING);
    if (MoidsMisc::isModeIsntWell(a68, u)) {
      MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
    } else if (u == a68.modes.HIP) {
      Fmt m = Fmt::moid(a68, u);
      a68.diagnostics->error(p->next, "%e construct is an invalid operand", m);
      MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
    } else {
      // C: *(NSYMBOL (p)), which is the NUL terminator for an empty symbol.
      jchar first = p->info->symbol.isEmpty() ? '\0' : p->info->symbol.charAt(0);
      if (CType::strchr(Scanner::NOMADS, first)) {
        t = nullptr;
        Fmt s = Fmt::symbol(p);
        a68.diagnostics->error(p, "monadic %e cannot start with a character from %qs", s, Scanner::NOMADS);
        MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
      } else {
        t = findOperator(a68, p->symbolTable, p->info->symbol, u, nullptr);
        if (t == nullptr) {
          Fmt s = Fmt::symbol(p);
          Fmt o = Fmt::opmoid(a68, u);
          a68.diagnostics->error(p, "monadic operator %e %e has not been declared", s, o);
          MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
        }
      }
      if (t != nullptr) {
        p->type = t->type;
      }
      p->tag = t;
      if (t != nullptr && t != a68.parserState.errorTag) {
        p->type = t->type;
        MoidsMisc::makeSoid(a68, y, x->sort, t->type->sub, STOP);
      } else {
        p->type = a68.modes.ERROR;
        MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
      }
    }
  }
}

// Mode check monadic formula (mode_check_monadic_formula).
static void modeCheckMonadicFormula(A68 &a68, Node *p, Soid *x, Soid *y) {
  Soid *e = new Soid();
  MoidsMisc::makeSoid(a68, e, FIRM, nullptr, STOP);
  modeCheckFormula(a68, p->next, e, y);
  modeCheckMonadicOperator(a68, p, e, y);
  MoidsMisc::makeSoid(a68, y, x->sort, y->type, STOP);
}

// Mode check formula (mode_check_formula).
static void modeCheckFormula(A68 &a68, Node *p, Soid *x, Soid *y) {
  // Sic: in C, ls (and rs below) stay uninitialised if the node is none of
  // the cases handled; here they are fresh soids.
  Soid *ls = new Soid();
  if (p->is(MONADIC_FORMULA)) {
    modeCheckMonadicFormula(a68, p->sub, x, ls);
  } else if (p->is(FORMULA)) {
    modeCheckFormula(a68, p->sub, x, ls);
  } else if (p->is(SECONDARY)) {
    Soid *e = new Soid();
    MoidsMisc::makeSoid(a68, e, FIRM, nullptr, STOP);
    modeCheckUnit(a68, p->sub, e, ls);
  }
  Moid *u = MoidsMisc::determineUniqueMode(a68, ls, SAFE_DEFLEXING);
  p->type = u;
  Soid *rs = new Soid();
  if (p->next == nullptr) {
    MoidsMisc::makeSoid(a68, y, x->sort, u, STOP);
  } else {
    Node *q = p->next->next;
    if (q->is(MONADIC_FORMULA)) {
      modeCheckMonadicFormula(a68, p->next->next->sub, x, rs);
    } else if (q->is(FORMULA)) {
      modeCheckFormula(a68, p->next->next->sub, x, rs);
    } else if (q->is(SECONDARY)) {
      Soid *e = new Soid();
      MoidsMisc::makeSoid(a68, e, FIRM, nullptr, STOP);
      modeCheckUnit(a68, q->sub, e, rs);
    }
    Moid *v = MoidsMisc::determineUniqueMode(a68, rs, SAFE_DEFLEXING);
    q->type = v;
    if (MoidsMisc::isModeIsntWell(a68, u) || MoidsMisc::isModeIsntWell(a68, v)) {
      MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
    } else if (u == a68.modes.HIP) {
      Fmt m = Fmt::moid(a68, u);
      a68.diagnostics->error(p, "%e construct is an invalid operand", m);
      MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
    } else if (v == a68.modes.HIP) {
      // Sic: the mode printed is u, not v.
      Fmt m = Fmt::moid(a68, u);
      a68.diagnostics->error(q, "%e construct is an invalid operand", m);
      MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
    } else {
      Tag *op = findOperator(a68, p->next->symbolTable, p->next->info->symbol, u, v);
      if (op == nullptr) {
        Fmt s = Fmt::symbol(p->next);
        Fmt o1 = Fmt::opmoid(a68, u);
        Fmt o2 = Fmt::opmoid(a68, v);
        a68.diagnostics->error(p->next, "dyadic operator %e %e %e has not been declared", o1, s, o2);
        MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
      }
      if (op != nullptr) {
        p->next->type = op->type;
      }
      p->next->tag = op;
      if (op != nullptr && op != a68.parserState.errorTag) {
        MoidsMisc::makeSoid(a68, y, x->sort, op->type->sub, STOP);
      } else {
        MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
      }
    }
  }
}

// Mode check assignation (mode_check_assignation).
static void modeCheckAssignation(A68 &a68, Node *p, Soid *x, Soid *y) {
  // Get destination mode.
  Soid *name = new Soid(), *tmp = new Soid(), *value = new Soid();
  MoidsMisc::makeSoid(a68, name, SOFT, nullptr, STOP);
  modeCheckUnit(a68, p->sub, name, tmp);
  // SOFT coercion.
  Moid *ori = MoidsMisc::determineUniqueMode(a68, tmp, SAFE_DEFLEXING);
  Moid *nameMoid = MoidsMisc::deprocCompletely(a68, ori);
  if (nameMoid->attribute != REF_SYMBOL) {
    if (ifModeIsWell(a68, nameMoid)) {
      Fmt m = Fmt::moid(a68, ori);
      Fmt a = Fmt::attr(p->sub->attribute);
      a68.diagnostics->error(p, "%e %e does not yield a name", m, a);
    }
    MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
    return;
  }
  p->type = nameMoid;
  // Get source mode.
  MoidsMisc::makeSoid(a68, name, STRONG, nameMoid->sub, STOP);
  modeCheckUnit(a68, p->next->next, name, value);
  if (!MoidsMisc::isCoercibleInContext(a68, value, name, FORCE_DEFLEXING)) {
    MoidsDiagnostics::cannotCoerce(a68, p, value->type, name->type, STRONG, FORCE_DEFLEXING, UNIT);
    MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
  } else {
    MoidsMisc::makeSoid(a68, y, x->sort, nameMoid, STOP);
  }
}

// Mode check identity relation (mode_check_identity_relation).
static void modeCheckIdentityRelation(A68 &a68, Node *p, Soid *x, Soid *y) {
  Node *ln = p, *rn = p->next->next;
  Soid *e = new Soid(), *l = new Soid(), *r = new Soid();
  MoidsMisc::makeSoid(a68, e, SOFT, nullptr, STOP);
  modeCheckUnit(a68, ln->sub, e, l);
  modeCheckUnit(a68, rn->sub, e, r);
  // SOFT coercion.
  Moid *oril = MoidsMisc::determineUniqueMode(a68, l, SAFE_DEFLEXING);
  Moid *orir = MoidsMisc::determineUniqueMode(a68, r, SAFE_DEFLEXING);
  Moid *lhs = MoidsMisc::deprocCompletely(a68, oril);
  Moid *rhs = MoidsMisc::deprocCompletely(a68, orir);
  if (ifModeIsWell(a68, lhs) && lhs != a68.modes.HIP && lhs->attribute != REF_SYMBOL) {
    Fmt m = Fmt::moid(a68, oril);
    Fmt a = Fmt::attr(ln->sub->attribute);
    a68.diagnostics->error(ln, "%e %e does not yield a name", m, a);
    lhs = a68.modes.ERROR;
  }
  if (ifModeIsWell(a68, rhs) && rhs != a68.modes.HIP && rhs->attribute != REF_SYMBOL) {
    Fmt m = Fmt::moid(a68, orir);
    Fmt a = Fmt::attr(rn->sub->attribute);
    a68.diagnostics->error(rn, "%e %e does not yield a name", m, a);
    rhs = a68.modes.ERROR;
  }
  if (lhs == a68.modes.HIP && rhs == a68.modes.HIP) {
    a68.diagnostics->error(p, "construct has no unique mode");
  }

  if (MoidsMisc::isCoercible(a68, lhs, rhs, STRONG, SAFE_DEFLEXING)) {
    lhs = rhs;
  } else if (MoidsMisc::isCoercible(a68, rhs, lhs, STRONG, SAFE_DEFLEXING)) {
    rhs = lhs;
  } else {
    MoidsDiagnostics::cannotCoerce(a68, p->next, rhs, lhs, SOFT, SKIP_DEFLEXING, TERTIARY);
    lhs = rhs = a68.modes.ERROR;
  }
  ln->type = lhs;
  rn->type = rhs;
  MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.BOOL, STOP);
}

// Mode check bool functions ANDF and ORF (mode_check_bool_function).
static void modeCheckBoolFunction(A68 &a68, Node *p, Soid *x, Soid *y) {
  Soid *e = new Soid(), *l = new Soid(), *r = new Soid();
  Node *ln = p, *rn = p->next->next;
  MoidsMisc::makeSoid(a68, e, STRONG, a68.modes.BOOL, STOP);
  modeCheckUnit(a68, ln->sub, e, l);
  if (!MoidsMisc::isCoercibleInContext(a68, l, e, SAFE_DEFLEXING)) {
    MoidsDiagnostics::cannotCoerce(a68, ln, l->type, e->type, MEEK, SAFE_DEFLEXING, TERTIARY);
  }
  modeCheckUnit(a68, rn->sub, e, r);
  if (!MoidsMisc::isCoercibleInContext(a68, r, e, SAFE_DEFLEXING)) {
    MoidsDiagnostics::cannotCoerce(a68, rn, r->type, e->type, MEEK, SAFE_DEFLEXING, TERTIARY);
  }
  ln->type = a68.modes.BOOL;
  rn->type = a68.modes.BOOL;
  MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.BOOL, STOP);
}

// Mode check cast (mode_check_cast).
static void modeCheckCast(A68 &a68, Node *p, Soid *x, Soid *y) {
  Soid *w = new Soid();
  modeCheckDeclarer(a68, p);
  MoidsMisc::makeSoid(a68, w, STRONG, p->type, STOP);
  w->cast = true;
  modeCheckEnclosed(a68, p->next->sub, w, y);
  if (!MoidsMisc::isCoercibleInContext(a68, y, w, SAFE_DEFLEXING)) {
    MoidsDiagnostics::cannotCoerce(a68, p->next, y->type, w->type, STRONG, SAFE_DEFLEXING, ENCLOSED_CLAUSE);
  }
  MoidsMisc::makeSoid(a68, y, x->sort, p->type, STOP);
}

// Mode check assertion (mode_check_assertion).
static void modeCheckAssertion(A68 &a68, Node *p) {
  Soid *w = new Soid(), *y = new Soid();
  MoidsMisc::makeSoid(a68, w, STRONG, a68.modes.BOOL, STOP);
  modeCheckEnclosed(a68, p->next->sub, w, y);
  y->sort = w->sort;
  if (!MoidsMisc::isCoercibleInContext(a68, y, w, NO_DEFLEXING)) {
    MoidsDiagnostics::cannotCoerce(a68, p->next, y->type, w->type, MEEK, NO_DEFLEXING, ENCLOSED_CLAUSE);
  }
}

// Mode check argument list (mode_check_argument_list).
static void modeCheckArgumentList(A68 &a68, Ref<Soid *> r, Node *p, Ref<Pack *> x, Ref<Pack *> v,
                                  Ref<Pack *> w) {
  for (; p != nullptr; p = p->next) {
    if (p->is(GENERIC_ARGUMENT_LIST)) {
      p->attribute = ARGUMENT_LIST;
    }

    if (p->is(ARGUMENT_LIST)) {
      modeCheckArgumentList(a68, r, p->sub, x, v, w);
    } else if (p->is(UNIT)) {
      Soid *y = new Soid(), *z = new Soid();
      if (x.get() != nullptr) {
        MoidsMisc::makeSoid(a68, z, STRONG, x.get()->type, STOP);
        ModeBuilder::addModeToPackEnd(a68, v, x.get()->type, nullptr, p);
        x.set(x.get()->next);
      } else {
        MoidsMisc::makeSoid(a68, z, STRONG, nullptr, STOP);
      }
      modeCheckUnit(a68, p, z, y);
      MoidsMisc::addToSoidList(a68, r, p, y);
    } else if (p->is(TRIMMER)) {
      Soid *z = new Soid();
      if (p->sub != nullptr) {
        Fmt a = Fmt::attr(ARGUMENT);
        a68.diagnostics->error(p, "syntax error detected in %e", a);
        MoidsMisc::makeSoid(a68, z, STRONG, a68.modes.ERROR, STOP);
        ModeBuilder::addModeToPackEnd(a68, v, a68.modes.VOID, nullptr, p);
        // Sic: *x is not checked against NO_PACK here.
        ModeBuilder::addModeToPackEnd(a68, w, x.get()->type, nullptr, p);
        x.set(x.get()->next);
      } else if (x.get() != nullptr) {
        MoidsMisc::makeSoid(a68, z, STRONG, x.get()->type, STOP);
        ModeBuilder::addModeToPackEnd(a68, v, a68.modes.VOID, nullptr, p);
        ModeBuilder::addModeToPackEnd(a68, w, x.get()->type, nullptr, p);
        x.set(x.get()->next);
      } else {
        MoidsMisc::makeSoid(a68, z, STRONG, nullptr, STOP);
      }
      MoidsMisc::addToSoidList(a68, r, p, z);
    } else if (p->is(SUB_SYMBOL) && !a68.options().brackets) {
      Fmt a = Fmt::attr(CALL);
      a68.diagnostics->error(p, "syntax error detected in %e", a);
    }
  }
}

// Mode check argument list 2 (mode_check_argument_list_2).
static void modeCheckArgumentList2(A68 &a68, Node *p, Pack *x, Soid *y, Ref<Pack *> v, Ref<Pack *> w) {
  Ref<Soid *> topSl = box<Soid *>(nullptr);
  modeCheckArgumentList(a68, topSl, p->sub, box(x), v, w);
  MoidsMisc::makeSoid(a68, y, STRONG, MoidsMisc::packSoidsInMoid(a68, topSl.val(), STOWED_MODE), STOP);
  MoidsMisc::freeSoidList(a68, topSl.val());
}

// Mode check meek int (mode_check_meek_int).
static void modeCheckMeekInt(A68 &a68, Node *p) {
  Soid *x = new Soid(), *y = new Soid();
  MoidsMisc::makeSoid(a68, x, MEEK, a68.modes.INT, STOP);
  modeCheckUnit(a68, p, x, y);
  if (!MoidsMisc::isCoercibleInContext(a68, y, x, SAFE_DEFLEXING)) {
    MoidsDiagnostics::cannotCoerce(a68, p, y->type, x->type, MEEK, SAFE_DEFLEXING, STOP);
  }
}

// Mode check trimmer (mode_check_trimmer).
static void modeCheckTrimmer(A68 &a68, Node *p) {
  if (p == nullptr) {
    return;
  } else if (p->is(TRIMMER)) {
    modeCheckTrimmer(a68, p->sub);
  } else if (p->is(UNIT)) {
    modeCheckMeekInt(a68, p);
    modeCheckTrimmer(a68, p->next);
  } else {
    modeCheckTrimmer(a68, p->next);
  }
}

// Mode check indexer (mode_check_indexer).
static void modeCheckIndexer(A68 &a68, Node *p, int *subs, int *trims) {
  if (p == nullptr) {
    return;
  } else if (p->is(TRIMMER)) {
    trims[0]++;
    modeCheckTrimmer(a68, p->sub);
  } else if (p->is(UNIT)) {
    subs[0]++;
    modeCheckMeekInt(a68, p);
  } else {
    modeCheckIndexer(a68, p->sub, subs, trims);
    modeCheckIndexer(a68, p->next, subs, trims);
  }
}

// Mode check call (mode_check_call).
static void modeCheckCall(A68 &a68, Node *p, Moid *n, Soid *x, Soid *y) {
  p->type = n;
  // "partial_locale" is the mode of the locale.
  p->genie->partialLocale = Parser::newMoid(a68);
  p->genie->partialLocale->attribute = PROC_SYMBOL;
  p->genie->partialLocale->pack = nullptr;
  p->genie->partialLocale->sub = n->sub;
  // "partial_proc" is the mode of the resulting proc.
  p->genie->partialProc = Parser::newMoid(a68);
  p->genie->partialProc->attribute = PROC_SYMBOL;
  p->genie->partialProc->pack = nullptr;
  p->genie->partialProc->sub = n->sub;
  // Check arguments and construct modes.
  Soid *d = new Soid();
  Moid *partialLocale = p->genie->partialLocale;
  Moid *partialProc = p->genie->partialProc;
  modeCheckArgumentList2(a68, p->next, n->pack, d, ref(&partialLocale->pack), ref(&partialProc->pack));
  p->genie->partialProc->dim = ModeBuilder::countPackMembers(a68, p->genie->partialProc->pack);
  p->genie->partialLocale->dim = ModeBuilder::countPackMembers(a68, p->genie->partialLocale->pack);
  p->genie->partialProc = ModeBuilder::registerExtraMode(a68, ref(&a68.job.topMoid), p->genie->partialProc);
  p->genie->partialLocale =
      ModeBuilder::registerExtraMode(a68, ref(&a68.job.topMoid), p->genie->partialLocale);
  if (d->type->dim != n->dim) {
    Fmt m = Fmt::moid(a68, n);
    a68.diagnostics->error(p, "incorrect number of arguments for %e", m);
    MoidsMisc::makeSoid(a68, y, x->sort, n->sub, STOP);
    // a68_make_soid (y, SORT (x), M_ERROR, 0);.
  } else {
    if (!MoidsMisc::isCoercible(a68, d->type, n, STRONG, ALIAS_DEFLEXING)) {
      MoidsDiagnostics::cannotCoerce(a68, p, d->type, n, STRONG, ALIAS_DEFLEXING, ARGUMENT);
    }
    if (p->genie->partialProc->dim == 0) {
      MoidsMisc::makeSoid(a68, y, x->sort, n->sub, STOP);
    } else {
      Fmt c = Fmt::construct(p->next);
      a68.diagnostics->warning(p->next, Warn::EXTENSIONS, "%e is an extension", c);
      MoidsMisc::makeSoid(a68, y, x->sort, p->genie->partialProc, STOP);
    }
  }
}

// Mode check slice (mode_check_slice).
static void modeCheckSlice(A68 &a68, Node *p, Moid *ori, Soid *x, Soid *y) {
  Moid *m = MoidsMisc::deprefCompletely(a68, ori), *n = ori;
  // WEAK coercion.
  while ((isRef(n) && !MoidsMisc::isRefRow(a68, n)) || (n->attribute == PROC_SYMBOL && n->pack == nullptr)) {
    n = MoidsMisc::deprefOnce(a68, n);
  }

  if (n == nullptr || !(n->deflex()->slice != nullptr || MoidsMisc::isRefRow(a68, n))) {
    if (ifModeIsWell(a68, n)) {
      Fmt m1 = Fmt::moid(a68, n);
      Fmt a = Fmt::attr(p->sub->attribute);
      a68.diagnostics->error(p, "%e %e does not yield a row or procedure", m1, a);
    }
    MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
    // Sic: no return; the code below carries on with n.
  }

  p->type = n;
  int dim = 0;
  int subs[] = {0}, trims[] = {0};
  modeCheckIndexer(a68, p->next->sub, subs, trims);
  bool isRef;
  if ((isRef = MoidsMisc::isRefRow(a68, n))) {
    dim = n->sub->deflex()->dim;
  } else {
    dim = n->deflex()->dim;
  }

  if ((subs[0] + trims[0]) != dim) {
    Fmt m1 = Fmt::moid(a68, n);
    a68.diagnostics->error(p, "incorrect number of indexers for %e", m1);
    MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
  } else {
    if (subs[0] > 0 && trims[0] == 0) {
      p->next->annotation = SLICE;
      m = n;
    } else {
      p->next->annotation = TRIMMER;
      m = n;
    }
    while (subs[0] > 0) {
      if (isRef) {
        m = m->name;
      } else {
        if (isFlex(m)) {
          m = m->sub;
        }
        m = m->slice;
      }
      Parser::gccAssert(m != nullptr);
      subs[0]--;
    }
    // A trim cannot be but deflexed.
    if (p->next->annotation == TRIMMER && m->trim != nullptr) {
      Parser::gccAssert(m->trim != nullptr);
      MoidsMisc::makeSoid(a68, y, x->sort, m->trim, STOP);
    } else {
      MoidsMisc::makeSoid(a68, y, x->sort, m, STOP);
    }
  }
}

// Mode check specification (mode_check_specification).
static Attribute modeCheckSpecification(A68 &a68, Node *p, Soid *x, Soid *y) {
  Soid *w = new Soid(), *d = new Soid();
  MoidsMisc::makeSoid(a68, w, WEAK, nullptr, STOP);
  modeCheckUnit(a68, p->sub, w, d);
  Moid *ori = MoidsMisc::determineUniqueMode(a68, d, SAFE_DEFLEXING);
  Moid *m = MoidsMisc::deprefCompletely(a68, ori);
  if (m->attribute == PROC_SYMBOL) {
    // Assume CALL.
    modeCheckCall(a68, p, m, x, y);
    return CALL;
  } else if (isRow(m) || isFlex(m)) {
    // Assume SLICE.
    modeCheckSlice(a68, p, ori, x, y);
    return SLICE;
  } else {
    if (m != a68.modes.ERROR) {
      Fmt m1 = Fmt::moid(a68, m);
      a68.diagnostics->error(p, "%e construct must yield a routine or a row value", m1);
    }
    MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
    return PRIMARY;
  }
}

// Mode check selection (mode_check_selection).
static void modeCheckSelection(A68 &a68, Node *p, Soid *x, Soid *y) {
  bool deflex = false;
  Node *secondary = p->next->sub;
  Soid *w = new Soid(), *d = new Soid();
  MoidsMisc::makeSoid(a68, w, WEAK, nullptr, STOP);
  modeCheckUnit(a68, secondary, w, d);
  Moid *n, *ori;
  n = ori = MoidsMisc::determineUniqueMode(a68, d, SAFE_DEFLEXING);
  Pack *t = nullptr, *t2 = nullptr;
  bool coerce = true;
  while (coerce) {
    if (n->attribute == STRUCT_SYMBOL) {
      coerce = false;
      t = n->pack;
    } else if (isRef(n) && (isRow(n->sub) || isFlex(n->sub)) && n->multipleMode != nullptr) {
      coerce = false;
      deflex = true;
      t = n->multipleMode->pack;
    } else if ((isRow(n) || isFlex(n)) && n->multipleMode != nullptr) {
      coerce = false;
      deflex = true;
      t = n->multipleMode->pack;
    } else if (isRef(n) && MoidsMisc::isNameStruct(a68, n)) {
      coerce = false;
      t = n->name->pack;
    } else if (MoidsMisc::isDeprefable(a68, n)) {
      coerce = true;
      n = n->sub;
      t = nullptr;
    } else {
      coerce = false;
      t = nullptr;
    }
  }
  if (t == nullptr) {
    if (ifModeIsWell(a68, d->type)) {
      Fmt m = Fmt::moid(a68, ori);
      Fmt a = Fmt::attr(secondary->attribute);
      a68.diagnostics->error(secondary, "%e %e does not yield a structured value", m, a);
    }
    MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
    return;
  }

  p->next->type = n;
  String fs = p->sub->info->symbol;
  Moid *str = n;
  while (isRef(str)) {
    str = str->sub;
  }
  if (isFlex(str)) {
    str = str->sub;
  }
  if (isRow(str)) {
    str = str->sub;
  }
  t2 = str->pack;
  while (t != nullptr && t2 != nullptr) {
    if (t->text.same(fs) || t->text.equals(fs)) {
      Moid *ret = t->type;
      if (deflex && ret->trim != nullptr) {
        ret = ret->trim;
      }
      MoidsMisc::makeSoid(a68, y, x->sort, ret, STOP);
      p->type = ret;
      p->sub->pack = t2;
      return;
    }
    t = t->next;
    t2 = t2->next;
  }
  // Sic: d is set up but not used afterwards.
  MoidsMisc::makeSoid(a68, d, NO_SORT, n, STOP);
  Fmt m = Fmt::moid(a68, str);
  a68.diagnostics->error(p, "%e has no field %qs", m, fs);
  MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
}

// a68j: -fformats. Rejects the parts of a format text that the module
// Genie_Formats does not have: the pattern h, the C patterns (%), and g
// with more than three parameters. The units of the format text are not
// entered; a format text in them is checked by its own mode check.
static void checkGenieFormat(A68 &a68, Node *p) {
  for (; p != nullptr; p = p->next) {
    switch (p->attribute) {
      case ENCLOSED_CLAUSE: {
        // A unit of the format text.
      } break;
      case GENERAL_PATTERN: {
        if (p->sub->is(FORMAT_ITEM_H)) {
          a68.diagnostics->error(p, "format item h is not supported");
        } else if (p->sub->next != nullptr && p->sub->next->sub->is(COLLATERAL_CLAUSE) &&
                   countUnits(p->sub->next->sub) > 3) {
          a68.diagnostics->error(p, "format item g takes at most three parameters");
        }
      } break;
      case BITS_C_PATTERN:
      case CHAR_C_PATTERN:
      case FIXED_C_PATTERN:
      case FLOAT_C_PATTERN:
      case GENERAL_C_PATTERN:
      case INTEGRAL_C_PATTERN:
      case STRING_C_PATTERN: a68.diagnostics->error(p, "C-style patterns are not supported"); break;
      default: checkGenieFormat(a68, p->sub); break;
    }
  }
}

// a68j: -fformats. The identifier NAME of the module Genie_Formats as
// revealed in the range of TABLE, or null; a declaration of the program
// with the same name does not hide it. The back end calls gfmt and gfmtd
// through these tags.
Tag *genieFormatsTag(Table *table, String name) {
  for (Table *t = table; t != nullptr; t = t->previous) {
    for (Tag *z = t->identifiers; z != nullptr; z = z->next) {
      if (z->moif != nullptr && z->moif->name.equals("GENIEFORMATS") && z->node->info->symbol.equals(name)) {
        return z;
      }
    }
  }
  return nullptr;
}

// a68j: the number of units in P, not entering them.
static int countUnits(Node *p) {
  int n = 0;
  for (; p != nullptr; p = p->next) {
    n += p->is(UNIT) ? 1 : countUnits(p->sub);
  }
  return n;
}

// Mode check format text (mode_check_format_text).
static void modeCheckFormatText(A68 &a68, Node *p) {
  for (; p != nullptr; p = p->next) {
    modeCheckFormatText(a68, p->sub);
    if (p->is(FORMAT_PATTERN)) {
      Soid *x = new Soid(), *y = new Soid();
      MoidsMisc::makeSoid(a68, x, STRONG, a68.modes.FORMAT, STOP);
      modeCheckEnclosed(a68, p->sub->next->sub, x, y);
      if (!MoidsMisc::isCoercibleInContext(a68, y, x, SAFE_DEFLEXING)) {
        MoidsDiagnostics::cannotCoerce(a68, p, y->type, x->type, STRONG, SAFE_DEFLEXING, ENCLOSED_CLAUSE);
      }
    } else if (p->is(GENERAL_PATTERN) && p->sub->next != nullptr) {
      Soid *x = new Soid(), *y = new Soid();
      MoidsMisc::makeSoid(a68, x, STRONG, a68.modes.ROW_INT, STOP);
      modeCheckEnclosed(a68, p->sub->next->sub, x, y);
      if (!MoidsMisc::isCoercibleInContext(a68, y, x, SAFE_DEFLEXING)) {
        MoidsDiagnostics::cannotCoerce(a68, p, y->type, x->type, STRONG, SAFE_DEFLEXING, ENCLOSED_CLAUSE);
      }
    } else if (p->is(DYNAMIC_REPLICATOR)) {
      Soid *x = new Soid(), *y = new Soid();
      MoidsMisc::makeSoid(a68, x, STRONG, a68.modes.INT, STOP);
      modeCheckEnclosed(a68, p->sub->next->sub, x, y);
      if (!MoidsMisc::isCoercibleInContext(a68, y, x, SAFE_DEFLEXING)) {
        MoidsDiagnostics::cannotCoerce(a68, p, y->type, x->type, STRONG, SAFE_DEFLEXING, ENCLOSED_CLAUSE);
      }
    }
  }
}

// Mode check unit (mode_check_unit).
static void modeCheckUnit(A68 &a68, Node *p, Soid *x, Soid *y) {
  if (p == nullptr) {
    return;
  } else if (Parser::isOneOf(a68, p, UNIT, TERTIARY, SECONDARY, PRIMARY)) {
    modeCheckUnit(a68, p->sub, x, y);
    // Ex primary.
  } else if (p->is(SPECIFICATION)) {
    p->attribute = modeCheckSpecification(a68, p->sub, x, y);
    MoidsDiagnostics::warnForVoiding(a68, p, x, y, p->attribute);
  } else if (p->is(CAST)) {
    modeCheckCast(a68, p->sub, x, y);
    MoidsDiagnostics::warnForVoiding(a68, p, x, y, CAST);
  } else if (p->is(DENOTATION)) {
    MoidsMisc::makeSoid(a68, y, x->sort, p->sub->type, STOP);
    MoidsDiagnostics::warnForVoiding(a68, p, x, y, DENOTATION);
  } else if (p->is(IDENTIFIER)) {
    if ((p->tag == nullptr) && (p->type == nullptr)) {
      Attribute att = Taxes::firstTagGlobal(a68, p->symbolTable, p->info->symbol);
      if (att == STOP) {
        Taxes::addTag(a68, p->symbolTable, IDENTIFIER, p, a68.modes.ERROR, ordinal(NORMAL_IDENTIFIER));
        a68.diagnostics->error(p, "tag %qs has not been declared properly", p->info->symbol);
        p->type = a68.modes.ERROR;
      } else {
        Tag *z = Taxes::findTagGlobal(a68, p->symbolTable, att, p->info->symbol);
        if (att == IDENTIFIER && z != nullptr) {
          p->type = z->type;
        } else {
          Taxes::addTag(a68, p->symbolTable, IDENTIFIER, p, a68.modes.ERROR, ordinal(NORMAL_IDENTIFIER));
          a68.diagnostics->error(p, "tag %qs has not been declared properly", p->info->symbol);
          p->type = a68.modes.ERROR;
        }
      }
    }
    MoidsMisc::makeSoid(a68, y, x->sort, p->type, STOP);
    MoidsDiagnostics::warnForVoiding(a68, p, x, y, IDENTIFIER);
  } else if (p->is(ENCLOSED_CLAUSE)) {
    modeCheckEnclosed(a68, p->sub, x, y);
  } else if (p->is(FORMAT_TEXT)) {
    // a68j: format texts exist only with -fformats; they need the
    // module Genie_Formats, which yields the mode FORMAT.
    if (a68.modes.FORMAT == nullptr || genieFormatsTag(p->symbolTable, "gfmtd") == nullptr) {
      a68.diagnostics->error(p, "format text needs access to Genie_Formats");
      MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.ERROR, STOP);
      return;
    }
    checkGenieFormat(a68, p->sub);
    modeCheckFormatText(a68, p);
    MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.FORMAT, STOP);
    MoidsDiagnostics::warnForVoiding(a68, p, x, y, FORMAT_TEXT);
    // Ex secondary.
  } else if (p->is(GENERATOR)) {
    modeCheckDeclarer(a68, p->sub);
    MoidsMisc::makeSoid(a68, y, x->sort, p->sub->type, STOP);
    MoidsDiagnostics::warnForVoiding(a68, p, x, y, GENERATOR);
  } else if (p->is(SELECTION)) {
    modeCheckSelection(a68, p->sub, x, y);
    MoidsDiagnostics::warnForVoiding(a68, p, x, y, SELECTION);
    // Ex tertiary.
  } else if (p->is(NIHIL)) {
    MoidsMisc::makeSoid(a68, y, STRONG, a68.modes.HIP, STOP);
  } else if (p->is(FORMULA)) {
    modeCheckFormula(a68, p, x, y);
    if (!isRef(y->type)) {
      MoidsDiagnostics::warnForVoiding(a68, p, x, y, FORMULA);
    }
  } else if (Parser::isOneOf(a68, p, JUMP, SKIP)) {
    if (x->sort != STRONG) {
      Fmt c = Fmt::construct(p);
      Fmt s = Fmt::sort(x->sort);
      a68.diagnostics->warning(p, nullptr, "%e should not be in %e context", c, s);
    }
    // a68_make_soid (y, STRONG, M_HIP, 0);
    MoidsMisc::makeSoid(a68, y, x->sort, a68.modes.HIP, STOP);
  } else if (p->is(ASSIGNATION)) {
    modeCheckAssignation(a68, p->sub, x, y);
  } else if (p->is(IDENTITY_RELATION)) {
    modeCheckIdentityRelation(a68, p->sub, x, y);
    MoidsDiagnostics::warnForVoiding(a68, p, x, y, IDENTITY_RELATION);
  } else if (p->is(ROUTINE_TEXT)) {
    modeCheckRoutineText(a68, p->sub, y);
    MoidsMisc::makeSoid(a68, y, x->sort, p->type, STOP);
    MoidsDiagnostics::warnForVoiding(a68, p, x, y, ROUTINE_TEXT);
  } else if (p->is(ASSERTION)) {
    modeCheckAssertion(a68, p->sub);
    MoidsMisc::makeSoid(a68, y, STRONG, a68.modes.VOID, STOP);
  } else if (p->is(AND_FUNCTION)) {
    modeCheckBoolFunction(a68, p->sub, x, y);
    MoidsDiagnostics::warnForVoiding(a68, p, x, y, AND_FUNCTION);
  } else if (p->is(OR_FUNCTION)) {
    modeCheckBoolFunction(a68, p->sub, x, y);
    MoidsDiagnostics::warnForVoiding(a68, p, x, y, OR_FUNCTION);
  } else if (p->is(FORMAL_HOLE)) {
    Node *tertiary = nullptr;

    for (Node *q = p->sub; q != nullptr; q = q->next) {
      if (q->is(TERTIARY)) {
        tertiary = q;
        break;
      }
    }

    Node *str = tertiary;
    while (str != nullptr && !str->is(ROW_CHAR_DENOTATION)) {
      str = str->sub;
    }
    Parser::gccAssert(str->is(ROW_CHAR_DENOTATION));

    if (x->sort == STRONG && isJavaHole(p)) {
      // a68j: nest Java "..." (-fnest-java) or nest Runtime "...".
      // The mode is checked against the Java method or field, or
      // the function of the runtime, by the backend.
      if (!MoidsMisc::isJavaMode(a68, x->type)) {
        Fmt m = Fmt::moid(a68, x->type);
        a68.diagnostics->error(p, "formal hole cannot be of mode %e", m);
        MoidsMisc::makeSoid(a68, y, STRONG, a68.modes.ERROR, STOP);
      } else {
        Soid *z = new Soid();
        modeCheckUnit(a68, tertiary, x, z);
        MoidsMisc::makeSoid(a68, y, x->sort, x->type, STOP);
      }
    } else if (x->sort != STRONG) {
      // A formal hole should appear in a strong context, and its mode is
      // the goal mode of the context.
      a68.diagnostics->error(p, "formal hole should be in a strong context");
      MoidsMisc::makeSoid(a68, y, STRONG, a68.modes.ERROR, STOP);
    } else if (!MoidsMisc::isCMode(a68, x->type)) {
      // Additionally, the mode of the formal hole should be amenable to be
      // somehow "translated" to C semantics.
      Fmt m = Fmt::moid(a68, x->type);
      a68.diagnostics->error(p, "formal hole cannot be of mode %e", m);
      MoidsMisc::makeSoid(a68, y, STRONG, a68.modes.ERROR, STOP);
    } else if (!str->info->symbol.isEmpty() && str->info->symbol.charAt(0) == '&' && !isRef(x->type)) {
      // A C formal whole whose string starts with & requires
      // a ref mode.
      a68.diagnostics->error(p, "formal hole should be a name (ref to a mode)");
      MoidsMisc::makeSoid(a68, y, STRONG, a68.modes.ERROR, STOP);
    } else {
      Soid *z = new Soid();
      modeCheckUnit(a68, tertiary, x, z);
      MoidsMisc::makeSoid(a68, y, x->sort, x->type, STOP);
      MoidsDiagnostics::warnForVoiding(a68, p, x, y, FORMAL_HOLE);
    }
  }

  p->type = y->type;
}

// Whether the formal hole P names something in Java (a68j, -fnest-java) or
// in the runtime, which the JVM back end has in Java too.
bool isJavaHole(Node *p) {
  String language = holeLanguage(p);
  return (language != nullptr && Extractor::isJavaLanguage(language)) || isRuntimeHole(p);
}

// Whether the formal hole P names a function of the runtime (nest Runtime).
bool isRuntimeHole(Node *p) {
  String language = holeLanguage(p);
  return language != nullptr && Extractor::isRuntimeLanguage(language);
}

static String holeLanguage(Node *p) {
  for (Node *q = p->sub; q != nullptr; q = q->next) {
    if (q->is(LANGUAGE_INDICANT)) {
      return q->info->symbol;
    }
  }
  return nullptr;
}

// Mode check a module text (mode_check_module_text).
static void modeCheckModuleText(A68 &a68, Node *p) {
  for (; p != nullptr; p = p->next) {
    if (p->is(DEF_PART) || p->is(POSTLUDE_PART)) {
      // XXX unde def is an enquiry clause
      Ref<Soid *> z = box<Soid *>(nullptr);
      Soid *ix = new Soid();
      MoidsMisc::makeSoid(a68, ix, STRONG, a68.modes.VOID, STOP);
      modeCheckSerial(a68, z, p->sub->next, ix, true);
      MoidsMisc::freeSoidList(a68, z.val());
    }
  }
}

// Mode check a module declaration (mode_check_module_declaration).
static void modeCheckModuleDeclaration(A68 &a68, Node *p) {
  for (; p != nullptr; p = p->next) {
    if (p->is(MODULE_TEXT)) {
      modeCheckModuleText(a68, p->sub);
    } else {
      modeCheckModuleDeclaration(a68, p->sub);
    }
  }
}

}  // namespace MoidsCheck
}  // namespace a68c
