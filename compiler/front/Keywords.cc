// C++ port of a68j's Keywords.java, itself a port of ga68's
// a68-parser-keywords.cc.
//
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/Keywords.h"

namespace a68c {
namespace Keywords {

static bool caseInsensitive(A68 &a68) {
  return a68.options().stropping == Stropping::SUPPER;
}

String stropKeyword(A68 &a68, const String &keyword) {
  if (a68.options().stropping == Stropping::SUPPER) {
    StringBuilder sb(keyword.length());
    for (int i = 0; i < keyword.length(); i++) {
      sb.append(CType::toLower(keyword.charAt(i)));
    }
    return sb.toString();
  }
  return keyword;
}

Token *addToken(A68 &a68, const String &t) {
  if (a68.topToken == nullptr) {
    return a68.topToken = new Token(t);
  }
  Token *p = a68.topToken;
  while (true) {
    int k = CType::strcmp(t, p->text);
    if (k < 0) {
      if (p->less == nullptr) {
        return p->less = new Token(t);
      }
      p = p->less;
    } else if (k > 0) {
      if (p->more == nullptr) {
        return p->more = new Token(t);
      }
      p = p->more;
    } else {
      return p;
    }
  }
}

Keyword *findKeyword(A68 &a68, const String &t) {
  Keyword *p = a68.topKeyword;
  while (p != nullptr) {
    int k = caseInsensitive(a68) ? CType::strcasecmp(t, p->text) : CType::strcmp(t, p->text);
    if (k < 0) {
      p = p->less;
    } else if (k > 0) {
      p = p->more;
    } else {
      return p;
    }
  }
  return nullptr;
}

Keyword *findKeywordFromAttribute(Keyword *p, Attribute a) {
  if (p == nullptr) {
    return nullptr;
  } else if (a == p->attribute) {
    return p;
  }
  Keyword *z = findKeywordFromAttribute(p->less, a);
  if (z != nullptr) {
    return z;
  }
  return findKeywordFromAttribute(p->more, a);
}

// add_keyword: equal keys go to the right (MORE), as in C.
static void addKeyword(A68 &a68, Attribute a, const String &t) {
  Keyword *z = new Keyword(a, t);
  if (a68.topKeyword == nullptr) {
    a68.topKeyword = z;
    return;
  }
  Keyword *p = a68.topKeyword;
  while (true) {
    int k = caseInsensitive(a68) ? CType::strcasecmp(t, p->text) : CType::strcmp(t, p->text);
    if (k < 0) {
      if (p->less == nullptr) {
        p->less = z;
        return;
      }
      p = p->less;
    } else {
      if (p->more == nullptr) {
        p->more = z;
        return;
      }
      p = p->more;
    }
  }
}

void setUpTables(A68 &a68) {
  Options &o = a68.options();
  // Entries are randomised to balance the tree.
  if (!o.strict) {
    // Symbols from GNU extensions.
    addKeyword(a68, Attribute::ANDF_SYMBOL, "ANDTH");
    addKeyword(a68, Attribute::ORF_SYMBOL, "OREL");
    addKeyword(a68, Attribute::BRIEF_COMMENT_BEGIN_SYMBOL, "{");
    addKeyword(a68, Attribute::BRIEF_COMMENT_END_SYMBOL, "}");
    addKeyword(a68, Attribute::STYLE_I_PRAGMAT_BEGIN_SYMBOL, "[[");
    addKeyword(a68, Attribute::STYLE_I_PRAGMAT_END_SYMBOL, "]]");
    addKeyword(a68, Attribute::QUOTE_SYMBOL, "'");
    addKeyword(a68, Attribute::WORD_SYMBOL, "WORD");

    if (o.stropping != Stropping::SUPPER) {
      addKeyword(a68, Attribute::BOLD_COMMENT_BEGIN_SYMBOL, "NOTE");
      addKeyword(a68, Attribute::BOLD_COMMENT_END_SYMBOL, "ETON");
      addKeyword(a68, Attribute::BOLD_PRAGMAT_BEGIN_SYMBOL, "ORDER");
      addKeyword(a68, Attribute::BOLD_PRAGMAT_END_SYMBOL, "REDRO");
    }

    // Symbols from MR.
    addKeyword(a68, Attribute::ACCESS_SYMBOL, "ACCESS");
    addKeyword(a68, Attribute::DEF_SYMBOL, "DEF");
    addKeyword(a68, Attribute::POSTLUDE_SYMBOL, "POSTLUDE");
    addKeyword(a68, Attribute::FED_SYMBOL, "FED");
    addKeyword(a68, Attribute::FORMAL_NEST_SYMBOL, "NEST");
    addKeyword(a68, Attribute::MODULE_SYMBOL, "MODULE");
    addKeyword(a68, Attribute::EGG_SYMBOL, "EGG");
    addKeyword(a68, Attribute::PUBLIC_SYMBOL, "PUB");
  }

  if (o.stropping != Stropping::SUPPER) {
    // The following representations do not work well with stropping
    // regimes in which reserved words live in the same namespace than
    // tags/identifiers. The alternative "brief" representations for
    // these symbols shall be used instead.
    addKeyword(a68, Attribute::STYLE_I_COMMENT_SYMBOL, "CO");
    addKeyword(a68, Attribute::BOLD_COMMENT_SYMBOL, "COMMENT");
    addKeyword(a68, Attribute::STYLE_II_COMMENT_SYMBOL, "#");
    addKeyword(a68, Attribute::BOLD_PRAGMAT_SYMBOL, "PRAGMAT");
    addKeyword(a68, Attribute::STYLE_I_PRAGMAT_SYMBOL, "PR");
  }

  addKeyword(a68, Attribute::POINT_SYMBOL, ".");
  addKeyword(a68, Attribute::COLON_SYMBOL, ":");
  addKeyword(a68, Attribute::THEN_BAR_SYMBOL, "|");
  addKeyword(a68, Attribute::SUB_SYMBOL, "[");
  addKeyword(a68, Attribute::BY_SYMBOL, "BY");
  addKeyword(a68, Attribute::OP_SYMBOL, "OP");
  addKeyword(a68, Attribute::COMMA_SYMBOL, ",");
  addKeyword(a68, Attribute::AT_SYMBOL, "AT");
  addKeyword(a68, Attribute::PRIO_SYMBOL, "PRIO");
  addKeyword(a68, Attribute::END_SYMBOL, "END");
  addKeyword(a68, Attribute::GO_SYMBOL, "GO");
  addKeyword(a68, Attribute::TO_SYMBOL, "TO");
  addKeyword(a68, Attribute::ELSE_BAR_SYMBOL, "|:");
  addKeyword(a68, Attribute::THEN_SYMBOL, "THEN");
  addKeyword(a68, Attribute::TRUE_SYMBOL, "TRUE");
  addKeyword(a68, Attribute::PROC_SYMBOL, "PROC");
  addKeyword(a68, Attribute::FOR_SYMBOL, "FOR");
  addKeyword(a68, Attribute::GOTO_SYMBOL, "GOTO");
  addKeyword(a68, Attribute::WHILE_SYMBOL, "WHILE");
  addKeyword(a68, Attribute::IS_SYMBOL, ":=:");
  addKeyword(a68, Attribute::ASSIGN_TO_SYMBOL, "=:");
  addKeyword(a68, Attribute::COMPL_SYMBOL, "COMPL");
  addKeyword(a68, Attribute::FROM_SYMBOL, "FROM");
  addKeyword(a68, Attribute::DO_SYMBOL, "DO");
  addKeyword(a68, Attribute::CASE_SYMBOL, "CASE");
  addKeyword(a68, Attribute::LOC_SYMBOL, "LOC");
  addKeyword(a68, Attribute::CHAR_SYMBOL, "CHAR");
  addKeyword(a68, Attribute::ISNT_SYMBOL, ":/=:");
  addKeyword(a68, Attribute::REF_SYMBOL, "REF");
  addKeyword(a68, Attribute::NIL_SYMBOL, "NIL");
  addKeyword(a68, Attribute::ASSIGN_SYMBOL, ":=");
  addKeyword(a68, Attribute::FI_SYMBOL, "FI");
  addKeyword(a68, Attribute::FILE_SYMBOL, "FILE");
  addKeyword(a68, Attribute::PAR_SYMBOL, "PAR");
  addKeyword(a68, Attribute::ASSERT_SYMBOL, "ASSERT");
  addKeyword(a68, Attribute::OUSE_SYMBOL, "OUSE");
  addKeyword(a68, Attribute::IN_SYMBOL, "IN");
  addKeyword(a68, Attribute::LONG_SYMBOL, "LONG");
  addKeyword(a68, Attribute::SEMI_SYMBOL, ";");
  addKeyword(a68, Attribute::EMPTY_SYMBOL, "EMPTY");
  addKeyword(a68, Attribute::MODE_SYMBOL, "MODE");
  addKeyword(a68, Attribute::IF_SYMBOL, "IF");
  addKeyword(a68, Attribute::OD_SYMBOL, "OD");
  addKeyword(a68, Attribute::OF_SYMBOL, "OF");
  addKeyword(a68, Attribute::STRUCT_SYMBOL, "STRUCT");
  addKeyword(a68, Attribute::BUS_SYMBOL, "]");
  addKeyword(a68, Attribute::SKIP_SYMBOL, "SKIP");
  addKeyword(a68, Attribute::SHORT_SYMBOL, "SHORT");
  addKeyword(a68, Attribute::IS_SYMBOL, "IS");
  addKeyword(a68, Attribute::ESAC_SYMBOL, "ESAC");
  addKeyword(a68, Attribute::CHANNEL_SYMBOL, "CHANNEL");
  addKeyword(a68, Attribute::REAL_SYMBOL, "REAL");
  addKeyword(a68, Attribute::STRING_SYMBOL, "STRING");
  addKeyword(a68, Attribute::BOOL_SYMBOL, "BOOL");
  addKeyword(a68, Attribute::ISNT_SYMBOL, "ISNT");
  addKeyword(a68, Attribute::FALSE_SYMBOL, "FALSE");
  addKeyword(a68, Attribute::UNION_SYMBOL, "UNION");
  addKeyword(a68, Attribute::OUT_SYMBOL, "OUT");
  // Sic: the C original maps "{" to BRIEF_COMMENT_END_SYMBOL here. With
  // GNU extensions enabled the earlier "{" entry wins in lookups.
  addKeyword(a68, Attribute::BRIEF_COMMENT_END_SYMBOL, "{");
  addKeyword(a68, Attribute::OPEN_SYMBOL, "(");
  addKeyword(a68, Attribute::BEGIN_SYMBOL, "BEGIN");
  addKeyword(a68, Attribute::FLEX_SYMBOL, "FLEX");
  addKeyword(a68, Attribute::VOID_SYMBOL, "VOID");
  addKeyword(a68, Attribute::BITS_SYMBOL, "BITS");
  addKeyword(a68, Attribute::ELSE_SYMBOL, "ELSE");
  addKeyword(a68, Attribute::EXIT_SYMBOL, "EXIT");
  addKeyword(a68, Attribute::HEAP_SYMBOL, "HEAP");
  addKeyword(a68, Attribute::INT_SYMBOL, "INT");
  addKeyword(a68, Attribute::BYTES_SYMBOL, "BYTES");
  addKeyword(a68, Attribute::SEMA_SYMBOL, "SEMA");
  addKeyword(a68, Attribute::CLOSE_SYMBOL, ")");
  addKeyword(a68, Attribute::AT_SYMBOL, "@");
  addKeyword(a68, Attribute::ELIF_SYMBOL, "ELIF");
  // -fformats. ga68 has no format texts; the scanner turns the
  // bold word FORMAT into the indicant GFORMAT (Scanner::tokeniseSource).
  if (o.formats) {
    addKeyword(a68, Attribute::FORMAT_DELIMITER_SYMBOL, "$");
    addKeyword(a68, Attribute::FORMAT_SYMBOL, "FORMAT");
  }
}

}  // namespace Keywords
}  // namespace a68c
