// C++ port of a68j's Extractor.java, itself a port of ga68's
// a68-parser-extract.cc: extract tags from phrases.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/Extractor.h"

#include "front/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

namespace Extractor {

static void copyNodeInfo(NodeInfo *dst, NodeInfo *src);
static void copyGenieInfo(GInfo *dst, GInfo *src);
static void insertAltEquals(A68 &a68, Node *p);
static void detectRedefinedKeyword(A68 &a68, Node *p, Attribute construct);
static Node *skipModuleText(A68 &a68, Node *p);
static Node *skipUnit(A68 &a68, Node *p);
static int findTagDefinition(A68 &a68, Table *table, String name);
static Node *skipPackDeclarer(A68 &a68, Node *p);
static int atoi(String s, bool *erange);
static int getPriority(A68 &a68, Node *q);
static void extractIdentities(A68 &a68, Node *p);
static void extractVariables(A68 &a68, Node *p);
static void extractProcIdentities(A68 &a68, Node *p);
static void extractProcVariables(A68 &a68, Node *p);

// a68.h: MAX_PRIORITY.
static const int MAX_PRIORITY = 9;

// Struct assignment *INFO (q) = *INFO (p).
static void copyNodeInfo(NodeInfo *dst, NodeInfo *src) {
  dst->procedureLevel = src->procedureLevel;
  dst->priority = src->priority;
  dst->charInLine = src->charInLine;
  dst->commentType = src->commentType;
  dst->comment = src->comment;
  dst->commentLine = src->commentLine;
  dst->commentCharInLine = src->commentCharInLine;
  dst->pragmatType = src->pragmatType;
  dst->pragmat = src->pragmat;
  dst->pragmatLine = src->pragmatLine;
  dst->pragmatCharInLine = src->pragmatCharInLine;
  dst->symbol = src->symbol;
  dst->line = src->line;
}

// Struct assignment *GINFO (q) = *GINFO (p).
static void copyGenieInfo(GInfo *dst, GInfo *src) {
  dst->partialProc = src->partialProc;
  dst->partialLocale = src->partialLocale;
}

// insert_alt_equals: Insert alt equals symbol.
static void insertAltEquals(A68 &a68, Node *p) {
  Node *q = Parser::newNode(a68);
  q->copyFrom(p);
  q->info = Parser::newNodeInfo(a68);
  copyNodeInfo(q->info, p->info);
  q->genie = Parser::newGenieInfo(a68);
  copyGenieInfo(q->genie, p->genie);
  q->attribute = ALT_EQUALS_SYMBOL;
  q->info->symbol = Keywords::addToken(a68, "=")->text;
  p->next = q;
  q->previous = p;
  if (q->next != nullptr) {
    q->next->previous = q;
  }
}

// detect_redefined_keyword: Detect redefined keyword.
static void detectRedefinedKeyword(A68 &a68, Node *p, Attribute construct) {
  if (p != nullptr && Parser::whether(a68, p, KEYWORD, EQUALS_SYMBOL)) {
    Fmt a = Fmt::attr(construct);
    a68.diagnostics->error(p, "attempt to redefine keyword %s in %e", p->info->symbol, a);
  }
}

// skip_module_text: Skip anything until a FED or ALT_ACCESS_SYMBOL is found.
static Node *skipModuleText(A68 &a68, Node *p) {
  for (; p != nullptr; p = p->next) {
    if (p->is(FED_SYMBOL) || p->is(ALT_ACCESS_SYMBOL)) {
      return p;
    }
  }

  return nullptr;
}

// skip_unit: Skip anything until a comma, semicolon or EXIT is found.
static Node *skipUnit(A68 &a68, Node *p) {
  for (; p != nullptr; p = p->next) {
    if (p->is(COMMA_SYMBOL)) {
      return p;
    } else if (p->is(SEMI_SYMBOL)) {
      return p;
    } else if (p->is(EXIT_SYMBOL)) {
      return p;
    }
  }
  return nullptr;
}

// find_tag_definition: Attribute of entry in symbol table.
//
// Returns the sum of the C enum values (ordinals) of INDICANT, OPERATOR
// and MODULE_INDICANT for each kind of definition found, 0 if none. This is
// kept an int because, as in C, the sum need not be an attribute.
static int findTagDefinition(A68 &a68, Table *table, String name) {
  if (table != nullptr) {
    int ret = 0;
    bool found = false;
    for (Tag *s = table->indicants; s != nullptr && !found; s = s->next) {
      if (s->node->info->symbol.same(name) || s->node->info->symbol.equals(name)) {
        ret += ordinal(INDICANT);
        found = true;
      }
    }
    found = false;
    for (Tag *s = table->operators; s != nullptr && !found; s = s->next) {
      if (s->node->info->symbol.same(name) || s->node->info->symbol.equals(name)) {
        ret += ordinal(OPERATOR);
        found = true;
      }
    }
    found = false;
    for (Tag *s = table->modules; s != nullptr && !found; s = s->next) {
      if (s->node->info->symbol.same(name) || s->node->info->symbol.equals(name)) {
        ret += ordinal(MODULE_INDICANT);
        found = true;
      }
    }

    if (ret == 0) {
      return findTagDefinition(a68, table->previous, name);
    } else {
      return ret;
    }
  } else {
    return 0;
  }
}

// Whether S is the language indication Java (-fnest-java): Java in SUPPER, JAVA in UPPER stropping.
bool isJavaLanguage(String s) {
  return s.equals("Java") || s.equals("JAVA");
}

// Whether S is the language indication Runtime: RUNTIME in UPPER stropping.
// The formal holes of the bundled modules name functions of the runtime
// with it, whatever language the runtime is written in.
bool isRuntimeLanguage(String s) {
  return s.equals("Runtime") || s.equals("RUNTIME");
}

// a68_elaborate_bold_tags: Fill in whether bold tag is operator, indicant,
// module indicant or language indicant.
void elaborateBoldTags(A68 &a68, Node *p) {
  for (Node *q = p; q != nullptr; q = q->next) {
    if (q->is(BOLD_TAG)) {
      if (q->previous != nullptr && q->previous->is(FORMAL_NEST_SYMBOL)) {
        if (!q->info->symbol.equals("C") && !isRuntimeLanguage(q->info->symbol) &&
            !(a68.options().nestJava && isJavaLanguage(q->info->symbol))) {
          Fmt s = Fmt::symbol(q);
          a68.diagnostics->error(q, "%e is not a valid language indication", s);
        } else {
          q->attribute = LANGUAGE_INDICANT;
        }
      } else {
        // C: switch (find_tag_definition (...)) with cases 0,
        // INDICANT, OPERATOR and MODULE_INDICANT; sums of several
        // kinds match no case and are left alone.
        int def = findTagDefinition(a68, q->symbolTable, q->info->symbol);
        if (def == 0 && a68.options().formats && q->info->symbol.equals("GFORMAT")) {
          // a68j: -fformats. FORMAT is the mode Gformat of
          // Genie_Formats (Scanner#tokeniseSource).
          a68.diagnostics->error(q, "mode FORMAT needs access to Genie_Formats");
        } else if (def == 0) {
          Fmt s = Fmt::symbol(q);
          a68.diagnostics->error(q, "indicant %e has not been declared properly", s);
        } else if (def == ordinal(INDICANT)) {
          q->attribute = INDICANT;
        } else if (def == ordinal(OPERATOR)) {
          q->attribute = OPERATOR;
        } else if (def == ordinal(MODULE_INDICANT)) {
          q->attribute = MODULE_INDICANT;
        }
      }
    }
  }
}

// skip_pack_declarer: Skip declarer, or argument pack and declarer.
static Node *skipPackDeclarer(A68 &a68, Node *p) {
  // Skip PUB () REF [] REF FLEX [] [] ...
  while (p != nullptr && (Parser::isOneOf(a68, p, SUB_SYMBOL, OPEN_SYMBOL, REF_SYMBOL, FLEX_SYMBOL,
                                          SHORT_SYMBOL, LONG_SYMBOL))) {
    p = p->next;
  }

  // Skip STRUCT (), UNION () or PROC [()].
  if (p != nullptr && (Parser::isOneOf(a68, p, STRUCT_SYMBOL, UNION_SYMBOL))) {
    return p->next;
  } else if (p != nullptr && p->is(PROC_SYMBOL)) {
    return skipPackDeclarer(a68, p->next);
  } else {
    return p;
  }
}

// a68_extract_revelation: Extract the revelation associated with the
// module MODULE.
//
// The node Q is used for symbol table and diagnostic purposes
//
// Publicized modules are recursively extracted as well. This call may
// result in one or more errors.
//
// If FILENAME is not NULL then the module exports are looked in
// libFILENAME.so, FILENAME.o, etc. If it is NULL, the filename is derived
// from the module name.
//
// This function is visible externally because it is used to extract
// revelations of modules distributed as part of libga68, in
// a68-parser-prelude.cc
void extractRevelation(A68 &a68, Node *q, String module, String filename, Tag *tag) {
  // Import the MOIF and install it in the tag.
  Moif *moif = Imports::openPacket(a68, module, filename);
  if (moif == nullptr) {
    a68.diagnostics->error(q, "cannot find module %qs", module);
    return;
  }

  if (tag != nullptr) {
    tag->moif = moif;
  }
  // a68j: -fgenie, -fformats. The mode FORMAT is the mode Gformat of
  // Genie_Formats (-fformats), and the items of print and printf may be
  // straightened (MoidsMisc#straightensTo).
  if (a68.options().genie || a68.options().formats) {
    if (a68.genieFormats == nullptr && moif->name.equals("GENIEFORMATS")) {
      a68.genieFormats = moif;
    }
    if (a68.genieTransput == nullptr && moif->name.equals("GENIETRANSPUT")) {
      a68.genieTransput = moif;
    }
  }

  // Store all the modes from the MOIF in the moid list.
  //
  // The front-end depends on being able to compare any two modes by
  // pointer value. For example, the parser mode equivalence and coercion
  // code relies on this. The lowerer also relies on this to make sure
  // the same lowered trees are used for the same modes.

  for (Moid *m : moif->modes) {
    // Note that m == NO_MOID if the imported mode was already known to
    // the compiler and has been replaced.
    if (m != nullptr) {
      Moid *r = ModeBuilder::registerExtraMode(a68, ref(&a68.job.topMoid), m);
      if (r != m) {
        std::printf("r: %s\n", MoidsToString::moidToString(a68, r, 80, nullptr, false).str().c_str());
        std::printf("m: %s\n", MoidsToString::moidToString(a68, m, 80, nullptr, false).str().c_str());
        throw Parser::gccUnreachable();
      }
    }
  }

  // Second thing to do is to extract the revelations of publicized
  // modules in this moif. This leads to recursive calls of this
  // function. Note that this should be done _after_ the modes get added
  // to the global list of modes so mode deduplication in a68_open_packet
  // in the recursive extract_revelation calls is properly done.

  for (Extract *e : moif->modules) {
    extractRevelation(a68, q, e->symbol, filename, nullptr);
  }

  // Store mode indicants from the MOIF in the symbol table,
  // and also in the moid list.
  for (Extract *e : moif->indicants) {
    // Indicants stored in the indicants area of a symbol
    // table are expected to be INDICANT nodes originating in
    // parsing, with the following subtree:
    //
    // INDICANT - EQUALS_SYMBOL - DECLARER
    //
    // where MOID (DECLARER) is determined to be the mode
    // associated by INDICANT, or its "equivalent" mode.
    // Therefore we have to synthesize something like that
    // here, since the mode comes from a module interface and
    // we don't have a declarer tree for it..

    // INDICANT node.
    Node *n = Parser::someNode(a68, Low::demangleSymbol(a68, moif->name, e->symbol));
    n->type = e->mode;
    // EQUALS_SYMBOL node.
    n->next = Parser::someNode(a68, "=");
    n->next->attribute = EQUALS_SYMBOL;
    // DECLARER node.
    n->next->next = Parser::someNode(a68, "");
    n->info->line = q->info->line;
    // C: NCHAR_IN_LINE (n) = STRING (LINE (INFO (n))), the start of the line.
    n->info->charInLine = 0;
    n->next->next->type = e->mode;
    n->symbolTable = q->symbolTable;

    // Now add the INDICANT subtree to the symbol table of
    // this access clause lexical level.
    // C: the local is called tag, shadowing the parameter.
    Tag *t = Taxes::addTag(a68, q->symbolTable, INDICANT, n, nullptr, 0);
    Parser::gccAssert(t != nullptr);

    // Finally add the mode indicant to the moids list. Note
    // that the mode in DECLARER is associated to the
    // INDICANT in the table at some point later, via
    // EQUIVALENT. Hence the NO_MOID in the call to
    // a68_add_mode.
    Moid *effectiveMode = ModeBuilder::addMode(a68, ref(&a68.job.topMoid), INDICANT, 0, n, nullptr, nullptr);
    Parser::gccAssert(effectiveMode != nullptr);
  }

  // Store priorities from the MOIF.
  for (Extract *e : moif->prios) {
    Node *n = Parser::someNode(a68, Low::demangleSymbol(a68, moif->name, e->symbol));
    // XXX sensible location somehow?
    n->info->line = q->info->line;
    // C: NCHAR_IN_LINE (n) = STRING (LINE (INFO (n))), the start of the line.
    n->info->charInLine = 0;
    n->symbolTable = q->symbolTable;
    // C: the local is called tag, shadowing the parameter.
    Tag *t = Taxes::addTag(a68, q->symbolTable, PRIO_SYMBOL, n, nullptr, e->priority);
    Parser::gccAssert(t != nullptr);
    t->moif = moif;  // XXX add to existing list of moifs.
  }

  // Store identifiers from the MOIF.
  for (Extract *e : moif->identifiers) {
    Node *n = Parser::someNode(a68, Low::demangleSymbol(a68, moif->name, e->symbol));
    // XXX sensible location somehow?
    n->info->line = q->info->line;
    // C: NCHAR_IN_LINE (n) = STRING (LINE (INFO (n))), the start of the line.
    n->info->charInLine = 0;
    n->symbolTable = q->symbolTable;

    // It is necessary to resolve equivalences because the dummy
    // declarer is not in the parse tree and therefore it is not handled
    // by the call to computed_derived_modes in a68_make_moid_list.
    ModeBuilder::resolveEquivalent(a68, ref(&e->mode));

    n->type = e->mode;
    // C: the local is called tag, shadowing the parameter.
    Tag *t = Taxes::addTag(a68, q->symbolTable, IDENTIFIER, n, e->mode, ordinal(NORMAL_IDENTIFIER));
    Parser::gccAssert(t != nullptr);

    t->externSymbol = e->symbol;
    t->variable = e->variable;
    t->inProc = e->inProc;
    t->heap = STATIC_SYMBOL;
    t->moif = moif;
  }

  // Store operators from the MOIF.
  for (Extract *e : moif->operators) {
    Node *n = Parser::someNode(a68, Low::demangleSymbol(a68, moif->name, e->symbol, true /* operator */));
    n->type = e->mode;
    n->info->line = q->info->line;
    // C: NCHAR_IN_LINE (n) = STRING (LINE (INFO (n))), the start of the line.
    n->info->charInLine = 0;
    n->symbolTable = q->symbolTable;
    // C: the local is called tag, shadowing the parameter.
    Tag *t = Taxes::addTag(a68, q->symbolTable, OP_SYMBOL, n, e->mode, ordinal(STOP));
    Parser::gccAssert(t != nullptr);
    t->variable = e->variable;
    t->inProc = e->inProc;
    t->heap = STATIC_SYMBOL;
    t->moif = moif;
    t->externSymbol = e->symbol;
  }
}

// Overload for the C default argument tag = NO_TAG.
void extractRevelation(A68 &a68, Table *t, Line *l, String module, String filename) {
  extractRevelation(a68, t, l, module, filename, nullptr);
}

// Overload for the C default argument tag = NO_TAG.
void extractRevelation(A68 &a68, Node *q, String module, String filename) {
  extractRevelation(a68, q, module, filename, nullptr);
}

// a68_extract_revelation: This version of a68_extract_revelation gets a
// symbol table and line info rather than a node. It is used to extract
// revelations from standard modules distributed in the run-time library.
// See a68-parser-prelude.cc
void extractRevelation(A68 &a68, Table *t, Line *l, String module, String filename, Tag *tag) {
  Node *q = Parser::someNode(a68, "");
  q->symbolTable = t;
  q->info->line = l;
  extractRevelation(a68, q, module, filename, tag);
}

// a68_extract_indicants: Search [MODE|MODULE] A = .., B = .. and ACCESS A,
// B, .. and store indicants.
void extractIndicants(A68 &a68, Node *p) {
  Node *q = p;

  while (q != nullptr) {
    if (q->is(ACCESS_SYMBOL) || q->is(ALT_ACCESS_SYMBOL)) {
      // An access clause implies the declaration of module indicants,
      // provided they are found in a suitable packet.
      do {
        q = q->next;
        if (q != nullptr) {
          Node *boldTag = nullptr;

          if (q->is(BOLD_TAG)) {
            boldTag = q;
            q = q->next;
          } else if (Parser::whether(a68, q, PUBLIC_SYMBOL, BOLD_TAG)) {
            boldTag = q->next;
            q = q->next;
            q = q->next;
          }

          if (boldTag != nullptr) {
            Tag *tag =
                Taxes::addTag(a68, boldTag->symbolTable, MODULE_SYMBOL, boldTag, nullptr, ordinal(STOP));
            Parser::gccAssert(tag != nullptr);
            extractRevelation(a68, boldTag, boldTag->info->symbol, nullptr /* filename */, tag);
          }
        }
      } while (q != nullptr && q->is(COMMA_SYMBOL));
    } else if (q->is(MODULE_SYMBOL)) {
      bool siga = true;
      do {
        q = q->next;
        detectRedefinedKeyword(a68, q, MODULE_DECLARATION);
        if (Parser::whether(a68, q, BOLD_TAG, EQUALS_SYMBOL)) {
          q->attribute = DEFINING_MODULE_INDICANT;
          q = q->next;
          q->attribute = EQUALS_SYMBOL; /* XXX why not ALT_EQUALS_SYMBOL */
          if (q->next != nullptr && q->next->is(ACCESS_SYMBOL)) {
            a68.diagnostics->error(q->next, "nested access clauses not allowed in module texts");
            siga = false;
          } else {
            q = skipModuleText(a68, q->next);
            if (q == nullptr) {
              siga = false;
            } else {
              q = q->next;
            }
          }
        } else {
          siga = false;
        }
      } while (siga && q != nullptr && q->is(COMMA_SYMBOL));
    } else if (q->is(MODE_SYMBOL) || Parser::whether(a68, q, PUBLIC_SYMBOL, MODE_SYMBOL)) {
      bool siga = true;
      bool isPublic = false;

      if (q->is(PUBLIC_SYMBOL)) {
        isPublic = true;
        q = q->next;
      }

      do {
        q = q->next;
        detectRedefinedKeyword(a68, q, MODE_DECLARATION);
        if (Parser::whether(a68, q, BOLD_TAG, EQUALS_SYMBOL)) {
          // Store in the symbol table, but also in the moid list.
          // Position of definition (q) connects to this lexical
          // level!
          Tag *t = Taxes::addTag(a68, p->symbolTable, INDICANT, q, nullptr, ordinal(STOP));
          if (t == nullptr) {
            throw Parser::gccUnreachable();
          }
          t->publicized = isPublic;
          if (ModeBuilder::addMode(a68, ref(&a68.job.topMoid), INDICANT, 0, q, nullptr, nullptr) == nullptr) {
            throw Parser::gccUnreachable();
          }
          q->attribute = DEFINING_INDICANT;
          q->publicized = isPublic;
          q = q->next;
          q->attribute = ALT_EQUALS_SYMBOL;
          q = skipPackDeclarer(a68, q->next);
          q = q->next;
        } else {
          siga = false;
        }
      } while (siga && q != nullptr && q->is(COMMA_SYMBOL));
    } else {
      q = q->next;
    }
  }
}

// atoi as in glibc, i.e. (int) strtol (s, NULL, 10).
// erange[0] is set if strtol overflowed (errno_ = ERANGE).
static int atoi(String s, bool *erange) {
  int i = 0;
  int n = s.length();
  while (i < n && CType::isSpace(s.charAt(i))) {
    i++;
  }
  bool neg = false;
  if (i < n && (s.charAt(i) == '+' || s.charAt(i) == '-')) {
    neg = s.charAt(i) == '-';
    i++;
  }
  int start = i;
  while (i < n && CType::isDigit(s.charAt(i))) {
    i++;
  }
  if (i == start) {
    return 0;
  }
  // The magnitude, up to 2 ** 63; more than that is out of range.
  const unsigned long long limit = 1ULL << 63;
  unsigned long long v = 0;
  bool big = false;
  for (int k = start; k < i; k++) {
    unsigned digit = s.charAt(k) - '0';
    if (v > (limit - digit) / 10) {
      big = true;
    } else {
      v = v * 10 + digit;
    }
  }
  long long l;
  if (big || (!neg && v == limit)) {
    erange[0] = true;
    l = neg ? LLONG_MIN : LLONG_MAX;
  } else {
    l = neg ? static_cast<long long>(0 - v) : static_cast<long long>(v);
  }
  return (int)l;
}

// GET_PRIORITY (q, k): returns k.
static int getPriority(A68 &a68, Node *q) {
  int k;
  bool errno_[] = {false};
  k = atoi(q->info->symbol, errno_);
  if (errno_[0]) {
    a68.diagnostics->error(q, "invalid priority declaration");
    k = MAX_PRIORITY;
  } else if (k < 1 || k > MAX_PRIORITY) {
    a68.diagnostics->error(q, "invalid priority declaration");
    k = MAX_PRIORITY;
  }
  return k;
}

// a68_extract_priorities: Search PRIO X = .., Y = .. and store priorities.
void extractPriorities(A68 &a68, Node *p) {
  Node *q = p;
  while (q != nullptr) {
    if (q->is(PRIO_SYMBOL) || Parser::whether(a68, q, PUBLIC_SYMBOL, PRIO_SYMBOL)) {
      bool siga = true;
      bool isPublic = false;

      if (q->is(PUBLIC_SYMBOL)) {
        isPublic = true;
        q = q->next;
      }

      do {
        q = q->next;
        detectRedefinedKeyword(a68, q, PRIORITY_DECLARATION);
        // An operator tag like ++ or && gives strange errors so we
        // catch it here.
        if (Parser::whether(a68, q, OPERATOR, OPERATOR)) {
          Node *y = q;
          a68.diagnostics->error(q, "invalid operator tag");
          q->attribute = DEFINING_OPERATOR;
          q->publicized = isPublic;
          // Remove one superfluous operator, and hope it was only
          // one.
          q->next = q->next->next;
          q->next->previous = q;
          q = q->next;
          q->attribute = ALT_EQUALS_SYMBOL;
          q = q->next;
          int k;
          k = getPriority(a68, q);
          q->attribute = PRIORITY;
          if (Taxes::addTag(a68, p->symbolTable, PRIO_SYMBOL, y, nullptr, k) == nullptr) {
            throw Parser::gccUnreachable();
          }
          q = q->next;
        } else if (Parser::whether(a68, q, OPERATOR, EQUALS_SYMBOL, INT_DENOTATION) ||
                   Parser::whether(a68, q, EQUALS_SYMBOL, EQUALS_SYMBOL, INT_DENOTATION)) {
          Node *y = q;
          q->attribute = DEFINING_OPERATOR;
          q->publicized = isPublic;
          q = q->next;
          q->attribute = ALT_EQUALS_SYMBOL;
          q = q->next;
          int k;
          k = getPriority(a68, q);
          q->attribute = PRIORITY;
          if (Taxes::addTag(a68, p->symbolTable, PRIO_SYMBOL, y, nullptr, k) == nullptr) {
            throw Parser::gccUnreachable();
          }
          q = q->next;
        } else if (Parser::whether(a68, q, BOLD_TAG, IDENTIFIER)) {
          siga = false;
        } else if (Parser::whether(a68, q, BOLD_TAG, EQUALS_SYMBOL, INT_DENOTATION)) {
          Node *y = q;
          q->attribute = DEFINING_OPERATOR;
          q->publicized = isPublic;
          q = q->next;
          q->attribute = ALT_EQUALS_SYMBOL;
          q = q->next;
          int k;
          k = getPriority(a68, q);
          q->attribute = PRIORITY;
          if (Taxes::addTag(a68, p->symbolTable, PRIO_SYMBOL, y, nullptr, k) == nullptr) {
            throw Parser::gccUnreachable();
          }
          q = q->next;
        } else if (Parser::whether(a68, q, BOLD_TAG, INT_DENOTATION) ||
                   Parser::whether(a68, q, OPERATOR, INT_DENOTATION) ||
                   Parser::whether(a68, q, EQUALS_SYMBOL, INT_DENOTATION)) {
          // The scanner cannot separate operator and "=" sign so
          // we do this here.
          int len = q->info->symbol.length();
          if (len > 1 && q->info->symbol.charAt(len - 1) == '=') {
            Node *y = q;
            String sym = q->info->symbol.substring(0, len - 1);
            q->info->symbol = Keywords::addToken(a68, sym)->text;
            if (len > 2 && q->info->symbol.charAt(len - 2) == ':' && q->info->symbol.charAt(len - 3) != '=') {
              Fmt s = Fmt::symbol(q);
              a68.diagnostics->error(q, "probably a missing symbol near invalid operator %e", s);
            }
            q->attribute = DEFINING_OPERATOR;
            q->publicized = isPublic;
            insertAltEquals(a68, q);
            q = q->next->next;
            int k;
            k = getPriority(a68, q);
            q->attribute = PRIORITY;
            if (Taxes::addTag(a68, p->symbolTable, PRIO_SYMBOL, y, nullptr, k) == nullptr) {
              throw Parser::gccUnreachable();
            }
            q = q->next;
          } else {
            siga = false;
          }
        } else {
          siga = false;
        }
      } while (siga && q != nullptr && q->is(COMMA_SYMBOL));
    } else {
      q = q->next;
    }
  }
}

// a68_extract_operators: Search OP [( .. ) ..] X = .., Y = .. and store operators.
void extractOperators(A68 &a68, Node *p) {
  Node *q = p;

  while (q != nullptr) {
    if (q->is(OP_SYMBOL) || Parser::whether(a68, q, PUBLIC_SYMBOL, OP_SYMBOL)) {
      bool siga = true;
      bool inProc = true;
      bool isPublic = false;

      if (q->is(PUBLIC_SYMBOL)) {
        isPublic = true;
        q = q->next;
      }

      // Skip operator plan.
      if (q->next != nullptr && q->next->is(OPEN_SYMBOL)) {
        q = skipPackDeclarer(a68, q->next);
        inProc = false;
      }
      // Sample operators.
      if (q != nullptr) {
        do {
          q = q->next;
          detectRedefinedKeyword(a68, q, OPERATOR_DECLARATION);
          // Unacceptable operator tags like ++ or && could give
          // strange errors.
          if (Parser::whether(a68, q, OPERATOR, OPERATOR)) {
            a68.diagnostics->error(q, "invalid operator tag");
            q->attribute = DEFINING_OPERATOR;
            q->publicized = isPublic;
            Tag *t = Taxes::addTag(a68, p->symbolTable, OP_SYMBOL, q, nullptr, ordinal(STOP));
            if (t == nullptr) {
              throw Parser::gccUnreachable();
            }
            t->inProc = inProc;
            // Remove one superfluous operator, and hope it was
            // only one.
            q->next = q->next->next;
            q->next->previous = q;
            q = q->next;
            q->attribute = ALT_EQUALS_SYMBOL;
            q = skipUnit(a68, q);
          } else if (Parser::whether(a68, q, OPERATOR, EQUALS_SYMBOL) ||
                     Parser::whether(a68, q, EQUALS_SYMBOL, EQUALS_SYMBOL)) {
            q->attribute = DEFINING_OPERATOR;
            q->publicized = isPublic;
            Tag *t = Taxes::addTag(a68, p->symbolTable, OP_SYMBOL, q, nullptr, ordinal(STOP));
            if (t == nullptr) {
              throw Parser::gccUnreachable();
            }
            t->inProc = inProc;
            q = q->next;
            q->attribute = ALT_EQUALS_SYMBOL;
            q = skipUnit(a68, q);
          } else if (Parser::whether(a68, q, BOLD_TAG, IDENTIFIER)) {
            siga = false;
          } else if (Parser::whether(a68, q, BOLD_TAG, EQUALS_SYMBOL)) {
            q->attribute = DEFINING_OPERATOR;
            q->publicized = isPublic;
            Tag *t = Taxes::addTag(a68, p->symbolTable, OP_SYMBOL, q, nullptr, ordinal(STOP));
            if (t == nullptr) {
              throw Parser::gccUnreachable();
            }
            t->inProc = inProc;
            q = q->next;
            q->attribute = ALT_EQUALS_SYMBOL;
            q = skipUnit(a68, q);
          } else if (q != nullptr && (Parser::isOneOf(a68, q, OPERATOR, BOLD_TAG, EQUALS_SYMBOL))) {
            // The scanner cannot separate operator and "=" sign
            // so we do this here.
            int len = q->info->symbol.length();
            if (len > 1 && q->info->symbol.charAt(len - 1) == '=') {
              String sym = q->info->symbol.substring(0, len - 1);
              q->info->symbol = Keywords::addToken(a68, sym)->text;
              if (len > 2 && q->info->symbol.charAt(len - 2) == ':' &&
                  q->info->symbol.charAt(len - 3) != '=') {
                Fmt s = Fmt::symbol(q);
                a68.diagnostics->error(q, "probably a missing symbol near invalid operator %e", s);
              }
              q->attribute = DEFINING_OPERATOR;
              q->publicized = isPublic;
              insertAltEquals(a68, q);
              Tag *t = Taxes::addTag(a68, p->symbolTable, OP_SYMBOL, q, nullptr, ordinal(STOP));
              if (t == nullptr) {
                throw Parser::gccUnreachable();
              }
              t->inProc = inProc;
              q = q->next;
              q = skipUnit(a68, q);
            } else {
              siga = false;
            }
          } else {
            siga = false;
          }
        } while (siga && q != nullptr && q->is(COMMA_SYMBOL));
      }
    } else {
      q = q->next;
    }
  }
}

// a68_extract_labels: Search and store labels.
void extractLabels(A68 &a68, Node *p, Attribute expect) {
  // Only handle candidate phrases as not to search indexers!.
  if (expect == SERIAL_CLAUSE || expect == ENQUIRY_CLAUSE || expect == SOME_CLAUSE) {
    for (Node *q = p; q != nullptr; q = q->next) {
      if (Parser::whether(a68, q, IDENTIFIER, COLON_SYMBOL)) {
        Tag *z = Taxes::addTag(a68, p->symbolTable, LABEL, q, nullptr, ordinal(LOCAL_LABEL));
        q->attribute = DEFINING_IDENTIFIER;
        z->unit = nullptr;
      }
    }
  }
}

// extract_identities: Search MOID x = .., y = .. and store identifiers.
static void extractIdentities(A68 &a68, Node *p) {
  Node *q = p;

  while (q != nullptr) {
    if (Parser::whether(a68, q, DECLARER, IDENTIFIER, EQUALS_SYMBOL) ||
        Parser::whether(a68, q, PUBLIC_SYMBOL, DECLARER, IDENTIFIER, EQUALS_SYMBOL)) {
      bool siga = true;
      bool isPublic = false;

      if (q->is(PUBLIC_SYMBOL)) {
        isPublic = true;
        q = q->next;
      }

      Node *declarer = q;
      do {
        q = q->next;
        if (Parser::whether(a68, q, IDENTIFIER, EQUALS_SYMBOL)) {
          Tag *tag = Taxes::addTag(a68, p->symbolTable, IDENTIFIER, q, nullptr, ordinal(NORMAL_IDENTIFIER));
          if (tag == nullptr) {
            throw Parser::gccUnreachable();
          }
          q->attribute = DEFINING_IDENTIFIER;
          q->publicized = isPublic;
          if (declarer->sub->is(PROC_SYMBOL)) {
            Node *actualParam = q->next->next;
            if (actualParam != nullptr && actualParam->is(FORMAL_NEST_SYMBOL)) {
              tag->nestProc = true;
            }
          }
          q = q->next;
          q->attribute = ALT_EQUALS_SYMBOL;
          q = skipUnit(a68, q);
        } else if (Parser::whether(a68, q, IDENTIFIER, ASSIGN_SYMBOL)) {
          // Handle common error in ALGOL 68 programs.
          a68.diagnostics->error(q, "mixed identity-declaration and variable-declaration");
          if (Taxes::addTag(a68, p->symbolTable, IDENTIFIER, q, nullptr, ordinal(NORMAL_IDENTIFIER)) ==
              nullptr) {
            throw Parser::gccUnreachable();
          }
          q->attribute = DEFINING_IDENTIFIER;
          q->publicized = isPublic;
          q = q->next;
          q->attribute = ALT_EQUALS_SYMBOL;
          q = skipUnit(a68, q);
        } else {
          siga = false;
        }
      } while (siga && q != nullptr && q->is(COMMA_SYMBOL));
    } else {
      q = q->next;
    }
  }
}

// extract_variables: Search MOID x [:= ..], y [:= ..] and store identifiers.
static void extractVariables(A68 &a68, Node *p) {
  Node *q = p;

  while (q != nullptr) {
    if (Parser::whether(a68, q, HEAP_SYMBOL, DECLARER, IDENTIFIER) ||
        Parser::whether(a68, q, LOC_SYMBOL, DECLARER, IDENTIFIER) ||
        Parser::whether(a68, q, DECLARER, IDENTIFIER) ||
        Parser::whether(a68, q, PUBLIC_SYMBOL, HEAP_SYMBOL, DECLARER, IDENTIFIER) ||
        Parser::whether(a68, q, PUBLIC_SYMBOL, LOC_SYMBOL, DECLARER, IDENTIFIER) ||
        Parser::whether(a68, q, PUBLIC_SYMBOL, DECLARER, IDENTIFIER)) {
      bool isPublic = q->is(PUBLIC_SYMBOL);
      while (!q->is(DECLARER)) {
        q = q->next;
      }

      bool siga = true;
      do {
        q = q->next;
        if (Parser::whether(a68, q, IDENTIFIER)) {
          if (Parser::whether(a68, q, IDENTIFIER, EQUALS_SYMBOL)) {
            // Handle common error in ALGOL 68 programs.
            a68.diagnostics->error(q, "mixed identity-declaration and variable-declaration");
            q->next->attribute = ASSIGN_SYMBOL;
          }
          Tag *tag = Taxes::addTag(a68, p->symbolTable, IDENTIFIER, q, nullptr, ordinal(NORMAL_IDENTIFIER));
          if (tag == nullptr) {
            throw Parser::gccUnreachable();
          }
          tag->variable = true;
          q->attribute = DEFINING_IDENTIFIER;
          q->publicized = isPublic;
          q = skipUnit(a68, q);
        } else {
          siga = false;
        }
      } while (siga && q != nullptr && q->is(COMMA_SYMBOL));
    } else {
      q = q->next;
    }
  }
}

// extract_proc_identities: Search PROC x = .., y = .. and stores identifiers.
static void extractProcIdentities(A68 &a68, Node *p) {
  Node *q = p;

  while (q != nullptr) {
    if (Parser::whether(a68, q, PROC_SYMBOL, IDENTIFIER, EQUALS_SYMBOL) ||
        Parser::whether(a68, q, PUBLIC_SYMBOL, PROC_SYMBOL, IDENTIFIER, EQUALS_SYMBOL)) {
      bool siga = true;
      bool isPublic = false;

      if (q->is(PUBLIC_SYMBOL)) {
        isPublic = true;
        q = q->next;
      }

      do {
        q = q->next;
        if (Parser::whether(a68, q, IDENTIFIER, EQUALS_SYMBOL)) {
          Tag *t = Taxes::addTag(a68, p->symbolTable, IDENTIFIER, q, nullptr, ordinal(NORMAL_IDENTIFIER));
          t->inProc = true;
          q->attribute = DEFINING_IDENTIFIER;
          q->publicized = isPublic;
          q = q->next;
          q->attribute = ALT_EQUALS_SYMBOL;
          q = skipUnit(a68, q);
        } else if (Parser::whether(a68, q, IDENTIFIER, ASSIGN_SYMBOL)) {
          // Handle common error in ALGOL 68 programs.
          a68.diagnostics->error(q, "mixed identity-declaration and variable-declaration");
          if (Taxes::addTag(a68, p->symbolTable, IDENTIFIER, q, nullptr, ordinal(NORMAL_IDENTIFIER)) ==
              nullptr) {
            throw Parser::gccUnreachable();
          }
          q->attribute = DEFINING_IDENTIFIER;
          q->publicized = isPublic;
          q = q->next;
          q->attribute = ALT_EQUALS_SYMBOL;
          q = skipUnit(a68, q);
        } else {
          siga = false;
        }
      } while (siga && q != nullptr && q->is(COMMA_SYMBOL));
    } else {
      q = q->next;
    }
  }
}

// extract_proc_variables: Search PROC x [:= ..], y [:= ..]; store identifiers.
static void extractProcVariables(A68 &a68, Node *p) {
  Node *q = p;

  while (q != nullptr) {
    if (Parser::whether(a68, q, PROC_SYMBOL, IDENTIFIER) ||
        Parser::whether(a68, q, PUBLIC_SYMBOL, PROC_SYMBOL, IDENTIFIER)) {
      bool siga = true;
      bool isPublic = false;

      if (q->is(PUBLIC_SYMBOL)) {
        isPublic = true;
        q = q->next;
      }

      do {
        q = q->next;
        if (Parser::whether(a68, q, IDENTIFIER, ASSIGN_SYMBOL)) {
          Tag *tag = Taxes::addTag(a68, p->symbolTable, IDENTIFIER, q, nullptr, ordinal(NORMAL_IDENTIFIER));
          Parser::gccAssert(tag != nullptr);
          tag->variable = true;
          q->attribute = DEFINING_IDENTIFIER;
          q->publicized = isPublic;
          q = q->next;
          q = skipUnit(a68, q);
        } else if (Parser::whether(a68, q, IDENTIFIER, EQUALS_SYMBOL)) {
          // Handle common error in ALGOL 68 programs.
          a68.diagnostics->error(q, "mixed identity-declaration and variable-declaration");
          Tag *tag = Taxes::addTag(a68, p->symbolTable, IDENTIFIER, q, nullptr, ordinal(NORMAL_IDENTIFIER));
          Parser::gccAssert(tag != nullptr);
          q->attribute = DEFINING_IDENTIFIER;
          q->publicized = isPublic;
          q = q->next;
          q->attribute = ASSIGN_SYMBOL;
          q = skipUnit(a68, q);
        } else {
          siga = false;
        }
      } while (siga && q != nullptr && q->is(COMMA_SYMBOL));
    } else {
      q = q->next;
    }
  }
}

// a68_extract_declarations: Schedule gathering of definitions in a phrase.
void extractDeclarations(A68 &a68, Node *p) {
  // Get definitions so we know what is defined in this range.
  extractIdentities(a68, p);
  extractVariables(a68, p);
  extractProcIdentities(a68, p);
  extractProcVariables(a68, p);
  // By now we know whether "=" is an operator or not.
  for (Node *q = p; q != nullptr; q = q->next) {
    if (q->is(EQUALS_SYMBOL)) {
      q->attribute = OPERATOR;
    } else if (q->is(ALT_EQUALS_SYMBOL)) {
      q->attribute = EQUALS_SYMBOL;
    }
  }

  // Get qualifiers.
  for (Node *q = p; q != nullptr; q = q->next) {
    if (Parser::whether(a68, q, LOC_SYMBOL, DECLARER, DEFINING_IDENTIFIER)) {
      Parser::makeSub(a68, q, q, QUALIFIER);
    }
    if (Parser::whether(a68, q, HEAP_SYMBOL, DECLARER, DEFINING_IDENTIFIER)) {
      Parser::makeSub(a68, q, q, QUALIFIER);
    }
    if (Parser::whether(a68, q, LOC_SYMBOL, PROC_SYMBOL, DEFINING_IDENTIFIER)) {
      Parser::makeSub(a68, q, q, QUALIFIER);
    }
    if (Parser::whether(a68, q, HEAP_SYMBOL, PROC_SYMBOL, DEFINING_IDENTIFIER)) {
      Parser::makeSub(a68, q, q, QUALIFIER);
    }
  }

  // Give priorities to operators.
  for (Node *q = p; q != nullptr; q = q->next) {
    if (q->is(OPERATOR)) {
      if (Taxes::findTagGlobal(a68, q->symbolTable, OP_SYMBOL, q->info->symbol) != nullptr) {
        Tag *s = Taxes::findTagGlobal(a68, q->symbolTable, PRIO_SYMBOL, q->info->symbol);

        if (s != nullptr) {
          q->info->priority = s->priority;
        } else {
          q->info->priority = 0;
        }
      } else {
        Fmt s = Fmt::symbol(q);
        a68.diagnostics->error(q, "indicant %e has not been declared properly", s);
        q->info->priority = 1;
      }
    }
  }
}

}  // namespace Extractor
}  // namespace a68c
