// C++ port of a68j's Parser.java, itself a port of ga68's
// a68-parser.cc: parser driver and utilities.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/Parser.h"

#include "front/Keywords.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

namespace Parser {

// ------------------------------------------------------------------
// Assertions.
// ------------------------------------------------------------------

// gcc_assert
void gccAssert(bool cond) {
  if (!cond) {
    throw InternalError("gcc_assert failed");
  }
}

// gcc_unreachable
InternalError gccUnreachable() {
  return InternalError("gcc_unreachable");
}

// ------------------------------------------------------------------
// Classifiers.
// ------------------------------------------------------------------

// a68_is_ref_refety_flex
bool isRefRefetyFlex(A68 &a68, Moid *m) {
  if (m->attribute == REF_SYMBOL && m->sub->attribute == FLEX_SYMBOL) {
    return true;
  } else if (m->attribute == REF_SYMBOL) {
    return isRefRefetyFlex(a68, m->sub);
  } else {
    return false;
  }
}

// a68_count_operands: number of operands in an operator parameter list.
int countOperands(A68 &a68, Node *p) {
  if (p != nullptr) {
    if (p->is(DECLARER)) {
      return countOperands(a68, p->next);
    } else if (p->is(COMMA_SYMBOL)) {
      return 1 + countOperands(a68, p->next);
    } else {
      return countOperands(a68, p->next) + countOperands(a68, p->sub);
    }
  }
  return 0;
}

// a68_count_formal_bounds
int countFormalBounds(A68 &a68, Node *p) {
  if (p == nullptr) {
    return 0;
  } else if (p->is(COMMA_SYMBOL)) {
    return 1;
  } else {
    return countFormalBounds(a68, p->next) + countFormalBounds(a68, p->sub);
  }
}

// a68_count_pictures
void countPictures(A68 &a68, Node *p, int *k) {
  for (; p != nullptr; p = p->next) {
    if (p->is(PICTURE)) {
      k[0]++;
    }
    countPictures(a68, p->sub, k);
  }
}

// a68_is_semicolon_less: whether token cannot follow semicolon or EXIT.
bool isSemicolonLess(A68 &a68, Node *p) {
  switch (p->attribute) {
    case BUS_SYMBOL:
    case CLOSE_SYMBOL:
    case END_SYMBOL:
    case SEMI_SYMBOL:
    case EXIT_SYMBOL:
    case THEN_BAR_SYMBOL:
    case ELSE_BAR_SYMBOL:
    case THEN_SYMBOL:
    case ELIF_SYMBOL:
    case ELSE_SYMBOL:
    case FI_SYMBOL:
    case IN_SYMBOL:
    case OUT_SYMBOL:
    case OUSE_SYMBOL:
    case ESAC_SYMBOL:
    case OD_SYMBOL:
    case FED_SYMBOL:
    case POSTLUDE_SYMBOL: return true;
    default: return false;
  }
}

// a68_is_formal_bounds
bool isFormalBounds(A68 &a68, Node *p) {
  if (p == nullptr) {
    return true;
  }
  switch (p->attribute) {
    case OPEN_SYMBOL:
    case CLOSE_SYMBOL:
    case SUB_SYMBOL:
    case BUS_SYMBOL:
    case COMMA_SYMBOL:
    case COLON_SYMBOL:
    case INT_DENOTATION:
    case IDENTIFIER:
    case OPERATOR: return isFormalBounds(a68, p->sub) && isFormalBounds(a68, p->next);
    default: return false;
  }
}

// a68_is_unit_terminator
bool isUnitTerminator(A68 &a68, Node *p) {
  switch (p->attribute) {
    case BUS_SYMBOL:
    case CLOSE_SYMBOL:
    case END_SYMBOL:
    case SEMI_SYMBOL:
    case EXIT_SYMBOL:
    case COMMA_SYMBOL:
    case THEN_BAR_SYMBOL:
    case ELSE_BAR_SYMBOL:
    case THEN_SYMBOL:
    case ELIF_SYMBOL:
    case ELSE_SYMBOL:
    case FI_SYMBOL:
    case IN_SYMBOL:
    case OUT_SYMBOL:
    case OUSE_SYMBOL:
    case ESAC_SYMBOL:
    case FED_SYMBOL:
    case POSTLUDE_SYMBOL: return true;
    default: return false;
  }
}

// a68_is_loop_keyword; P is null after the last symbol of a clause.
bool isLoopKeyword(A68 &a68, Node *p) {
  if (p == nullptr) {
    return false;
  }
  switch (p->attribute) {
    case FOR_SYMBOL:
    case FROM_SYMBOL:
    case BY_SYMBOL:
    case TO_SYMBOL:
    case WHILE_SYMBOL:
    case DO_SYMBOL: return true;
    default: return false;
  }
}

// a68_is_declaration
bool isDeclaration(A68 &a68, Node *p) {
  switch (p->attribute) {
    case IDENTITY_DECLARATION:
    case VARIABLE_DECLARATION:
    case PROCEDURE_DECLARATION:
    case PROCEDURE_VARIABLE_DECLARATION:
    case PRIORITY_DECLARATION:
    case BRIEF_OPERATOR_DECLARATION:
    case OPERATOR_DECLARATION:
    case MODE_DECLARATION: return true;
    default: return false;
  }
}

// a68_yields_value
bool yieldsValue(A68 &a68, Node *p) {
  switch (p->attribute) {
    case ACCESS_CLAUSE:
    case ASSERTION:
    case UNIT:
    case ROUTINE_TEXT:
    case ASSIGNATION:
    case TERTIARY:
    case MONADIC_FORMULA:
    case FORMULA:
    case SECONDARY:
    case SLICE:
    case SELECTION:
    case PRIMARY:
    case GENERATOR:
    case CALL:
    case CAST:
    case AND_FUNCTION:
    case OR_FUNCTION:
    case FORMAL_HOLE:
    case IDENTITY_RELATION:
    case EMPTY_SYMBOL:
    case NIHIL:
    case SKIP:
    case PARALLEL_CLAUSE:
    case SERIAL_CLAUSE:
    case CLOSED_CLAUSE:
    case ENCLOSED_CLAUSE:
    case LOOP_CLAUSE:
    case CONDITIONAL_CLAUSE:
    case CASE_CLAUSE:
    case CONFORMITY_CLAUSE:
    case COLLATERAL_CLAUSE:
    case DENOTATION:
    case IDENTIFIER:
    case DEREFERENCING:
    case DEPROCEDURING:
    case PROCEDURING:
    case WIDENING:
    case UNITING:
    case ROWING:
    case VOIDING:
    case JUMP: return true;
    // a68j: format texts exist only with -fformats.
    case FORMAT_TEXT: return true;
    default: return false;
  }
}

// a68_get_good_attribute
Attribute getGoodAttribute(A68 &a68, Node *p) {
  switch (p->attribute) {
    case UNIT:
    case TERTIARY:
    case SECONDARY:
    case PRIMARY: return getGoodAttribute(a68, p->sub);
    default: return p->attribute;
  }
}

// a68_dont_mark_here: preferably don't put intelligible diagnostic here.
bool dontMarkHere(A68 &a68, Node *p) {
  switch (p->attribute) {
    case ALT_DO_SYMBOL:
    case ALT_EQUALS_SYMBOL:
    case ANDF_SYMBOL:
    case ASSERT_SYMBOL:
    case ASSIGN_SYMBOL:
    case ASSIGN_TO_SYMBOL:
    case AT_SYMBOL:
    case BEGIN_SYMBOL:
    case BITS_SYMBOL:
    case BOLD_COMMENT_SYMBOL:
    case BOLD_PRAGMAT_SYMBOL:
    case BOLD_COMMENT_BEGIN_SYMBOL:
    case BOLD_COMMENT_END_SYMBOL:
    case BOOL_SYMBOL:
    case BUS_SYMBOL:
    case BY_SYMBOL:
    case BYTES_SYMBOL:
    case CASE_SYMBOL:
    case CHANNEL_SYMBOL:
    case CHAR_SYMBOL:
    case CLOSE_SYMBOL:
    case COLON_SYMBOL:
    case COMMA_SYMBOL:
    case COMPL_SYMBOL:
    case DO_SYMBOL:
    case ELIF_SYMBOL:
    case ELSE_BAR_SYMBOL:
    case ELSE_SYMBOL:
    case EMPTY_SYMBOL:
    case END_SYMBOL:
    case EQUALS_SYMBOL:
    case ESAC_SYMBOL:
    case EXIT_SYMBOL:
    case FALSE_SYMBOL:
    case FILE_SYMBOL:
    case FI_SYMBOL:
    case FLEX_SYMBOL:
    case FOR_SYMBOL:
    case FROM_SYMBOL:
    case GO_SYMBOL:
    case GOTO_SYMBOL:
    case HEAP_SYMBOL:
    case IF_SYMBOL:
    case IN_SYMBOL:
    case INT_SYMBOL:
    case ISNT_SYMBOL:
    case IS_SYMBOL:
    case LOC_SYMBOL:
    case LONG_SYMBOL:
    case MAIN_SYMBOL:
    case MODE_SYMBOL:
    case NIL_SYMBOL:
    case OD_SYMBOL:
    case OF_SYMBOL:
    case QUOTE_SYMBOL:
    case OPEN_SYMBOL:
    case OP_SYMBOL:
    case ORF_SYMBOL:
    case OUSE_SYMBOL:
    case OUT_SYMBOL:
    case PAR_SYMBOL:
    case POINT_SYMBOL:
    case PRIO_SYMBOL:
    case PROC_SYMBOL:
    case REAL_SYMBOL:
    case REF_SYMBOL:
    case ROWS_SYMBOL:
    case ROW_SYMBOL:
    case SEMA_SYMBOL:
    case SEMI_SYMBOL:
    case SHORT_SYMBOL:
    case SKIP_SYMBOL:
    case STRING_SYMBOL:
    case STRUCT_SYMBOL:
    case STYLE_I_COMMENT_SYMBOL:
    case STYLE_II_COMMENT_SYMBOL:
    case STYLE_I_PRAGMAT_SYMBOL:
    case SUB_SYMBOL:
    case THEN_BAR_SYMBOL:
    case THEN_SYMBOL:
    case TO_SYMBOL:
    case TRUE_SYMBOL:
    case UNION_SYMBOL:
    case VOID_SYMBOL:
    case WHILE_SYMBOL:
    case SERIAL_CLAUSE:
    case ENQUIRY_CLAUSE:
    case INITIALISER_SERIES:
    case DECLARATION_LIST:
    case DEF_SYMBOL:
    case FED_SYMBOL:
    case POSTLUDE_SYMBOL:
    case ACCESS_SYMBOL: return true;
    default: return false;
  }
}

// renumber_nodes: renumber nodes in subtree P, starting with n[0].
void renumberNodes(A68 &a68, Node *p, int *n) {
  for (; p != nullptr; p = p->next) {
    p->number = n[0]++;
    renumberNodes(a68, p->sub, n);
  }
}

// ------------------------------------------------------------------
// Constructors.
// ------------------------------------------------------------------

// a68_new_node_info
NodeInfo *newNodeInfo(A68 &a68) {
  a68.newNodeInfos++;
  return new NodeInfo();
}

// a68_new_genie_info
GInfo *newGenieInfo(A68 &a68) {
  a68.newGenieInfos++;
  return new GInfo();
}

// a68_new_node: a new parse tree node with proper defaults.
Node *newNode(A68 &a68) {
  a68.newNodes++;
  Node *z = new Node();
  z->access = Access::ACCESS_DIR;
  return z;
}

// a68_some_node
Node *someNode(A68 &a68, String t) {
  Node *z = newNode(a68);
  z->info = newNodeInfo(a68);
  z->genie = newGenieInfo(a68);
  z->info->symbol = t;
  return z;
}

// a68_new_symbol_table
Table *newSymbolTable(A68 &a68, Table *p) {
  Table *z = new Table();
  z->num = a68.symbolTableCount;
  z->level = a68.symbolTableCount++;
  z->nest = a68.symbolTableCount;
  z->attribute = STOP;
  z->initialiseFrame = true;
  z->procOps = true;
  z->initialiseAnon = true;
  z->previous = p;
  z->outer = nullptr;
  z->publicRange = false;
  return z;
}

// a68_new_moid
Moid *newMoid(A68 &a68) {
  a68.newModes++;
  Moid *z = new Moid();
  z->attribute = STOP;
  z->number = 0;
  z->dim = 0;
  z->use = false;
  z->hasRows = false;
  z->hasRefs = false;
  z->portable = true;
  z->derivate = false;
  return z;
}

// a68_new_pack
Pack *newPack(A68 &a68) {
  return new Pack();
}

// a68_new_tag
Tag *newTag(A68 &a68) {
  Tag *z = new Tag();
  z->status = Status::NULL_MASK;
  z->scope = PRIMAL_SCOPE;
  z->scopeAssigned = false;
  z->priority = 0;
  z->use = false;
  z->inProc = false;
  z->nestProc = false;
  z->heap = STOP;
  z->youngestEnviron = PRIMAL_SCOPE;
  z->locAssigned = false;
  z->portable = true;
  z->variable = false;
  z->isRecursive = false;
  z->publicized = false;
  z->ascribedRoutineText = false;
  z->access = Access::ACCESS_DIR;
  z->number = ++a68.parserState.tagNumber;
  return z;
}

// make_special_mode: make a special, internal mode with number M.
Moid *makeSpecialMode(A68 &a68, int m) {
  Moid *n = newMoid(a68);
  n->attribute = STOP;
  n->number = m;
  return n;
}

// ------------------------------------------------------------------
// Matching and tree surgery.
// ------------------------------------------------------------------

// -a in an a68_whether argument list.
Not not_(Attribute a) {
  return Not{a};
}

// a68_whether: whether attributes match in subsequent nodes. Pattern
// elements are Attributes (WILDCARD and KEYWORD have their special
// meaning) or not for a negated attribute. The terminating STOP of
// the C version is omitted.
bool whether(A68 &a68, Node *p, std::initializer_list<Pat> pattern) {
  for (const Pat &o : pattern) {
    if (o.negated) {
      if (p != nullptr && o.attribute != p->attribute) {
        p = p->next;
      } else {
        return false;
      }
      continue;
    }
    Attribute a = o.attribute;
    if (p != nullptr && a == WILDCARD) {
      p = p->next;
    } else if (p != nullptr && a == KEYWORD) {
      if (Keywords::findKeywordFromAttribute(a68.topKeyword, p->attribute) != nullptr) {
        p = p->next;
      } else {
        return false;
      }
    } else if (p != nullptr && a == p->attribute) {
      p = p->next;
    } else {
      return false;
    }
  }
  return true;
}

// a68_is_one_of: whether one of a series of attributes matches a node (STOP omitted).
bool isOneOf(A68 &a68, Node *p, std::initializer_list<Attribute> as) {
  if (p != nullptr) {
    bool match = false;
    for (Attribute a : as) {
      match = match | p->is(a);
    }
    return match;
  }
  return false;
}

// a68_make_sub: isolate nodes p-q making p a branch to p-q.
//
//
// From x - p - a - b - c - q - y
// To   x - t - y
//          |
//          p - a - b - c - q
//
void makeSub(A68 &a68, Node *p, Node *q, Attribute t) {
  Node *z = newNode(a68);
  gccAssert(p != nullptr && q != nullptr);
  z->copyFrom(p);
  if (p->genie != nullptr) {
    z->genie = newGenieInfo(a68);
  }
  z->previous = nullptr;
  if (p == q) {
    z->next = nullptr;
  } else {
    if (p->next != nullptr) {
      p->next->previous = z;
    }
    p->next = q->next;
    if (p->next != nullptr) {
      p->next->previous = p;
    }
    q->next = nullptr;
  }
  p->sub = z;
  p->attribute = t;
}

// find_level: find symbol table at level I.
Table *findLevel(A68 &a68, Node *n, int i) {
  if (n == nullptr) {
    return nullptr;
  }
  Table *s = n->symbolTable;
  if (s != nullptr && s->level == i) {
    return s;
  } else if ((s = findLevel(a68, n->sub, i)) != nullptr) {
    return s;
  } else if ((s = findLevel(a68, n->next, i)) != nullptr) {
    return s;
  } else {
    return nullptr;
  }
}

// a68_is_new_lexical_level: whether P is top of lexical level.
bool isNewLexicalLevel(A68 &a68, Node *p) {
  switch (p->attribute) {
    case ALT_DO_PART:
    case BRIEF_ELIF_PART:
    case BRIEF_OUSE_PART:
    case BRIEF_CONFORMITY_OUSE_PART:
    case CHOICE:
    case CLOSED_CLAUSE:
    case CONDITIONAL_CLAUSE:
    case DO_PART:
    case ELIF_PART:
    case ELSE_PART:
    case CASE_CLAUSE:
    case CASE_CHOICE_CLAUSE:
    case CASE_IN_PART:
    case CASE_OUSE_PART:
    case OUT_PART:
    case ROUTINE_TEXT:
    case SPECIFIED_UNIT:
    case THEN_PART:
    case CONFORMITY_CLAUSE:
    case CONFORMITY_CHOICE:
    case CONFORMITY_IN_PART:
    case CONFORMITY_OUSE_PART:
    case WHILE_PART:
    case DEF_PART:
    case POSTLUDE_PART:
    case ACCESS_CLAUSE: {
      return true;
    } break;
    case MODULE_TEXT: {
      // Module texts introduce an additional lexical level
      // encompassing all its parts only if endowed with revelations.
      return p->sub != nullptr && p->sub->is(REVELATION_PART);
    } break;
    default: {
      return false;
    } break;
  }
}

// ------------------------------------------------------------------
// Strings and labels.
// ------------------------------------------------------------------

// a68_new_string: concatenation of the arguments; null if the first is null.
String newString(std::initializer_list<String> parts) {
  if (parts.size() == 0 || *parts.begin() == nullptr) {
    return nullptr;
  }
  StringBuilder sb;
  for (String s : parts) {
    if (s == nullptr) {
      break;
    }
    sb.append(s);
  }
  return sb.toString();
}

// tie_label_to_serial: tie label to the clause it is defined in.
void tieLabelToSerial(A68 &a68, Node *p) {
  for (; p != nullptr; p = p->next) {
    if (p->is(SERIAL_CLAUSE)) {
      bool validFollow;
      if (p->next == nullptr) {
        validFollow = true;
      } else if (p->next->is(CLOSE_SYMBOL)) {
        validFollow = true;
      } else if (p->next->is(END_SYMBOL)) {
        validFollow = true;
      } else if (p->next->is(OD_SYMBOL)) {
        validFollow = true;
      } else {
        validFollow = false;
      }
      if (validFollow) {
        p->sub->symbolTable->jumpTo = nullptr;
      }
    }
    tieLabelToSerial(a68, p->sub);
  }
}

// tie_label
void tieLabel(A68 &a68, Node *p, Node *unit) {
  for (; p != nullptr; p = p->next) {
    if (p->is(DEFINING_IDENTIFIER)) {
      p->tag->unit = unit;
    }
    tieLabel(a68, p->sub, unit);
  }
}

// tie_label_to_unit
void tieLabelToUnit(A68 &a68, Node *p) {
  for (; p != nullptr; p = p->next) {
    if (p->is(LABELED_UNIT)) {
      tieLabel(a68, p->sub->sub, p->sub->next);
    }
    tieLabelToUnit(a68, p->sub);
  }
}

// a68_attribute_name
String attributeName(Attribute attr) {
  return description(attr);
}

}  // namespace Parser
}  // namespace a68c
