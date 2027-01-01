// C++ port of a68j's Brackets.java, itself a port of ga68's
// a68-parser-brackets.cc: recursive-descent parenthesis checker.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/Brackets.h"

#include "front/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

namespace Brackets {

static void bufcat(A68 &a68, StringBuilder &dst, String src, int len);
// snprintf (buf, size, fmt, ...): at most SIZE - 1 characters.
template <typename... T>
static String snprintf(A68 &a68, int size, String fmt, const T &...args) {
  String s = Diagnostics::format(fmt, {Arg(args)...});
  return s.length() > size - 1 ? s.substring(0, size - 1) : s;
}
static void bracketCheckError(A68 &a68, StringBuilder &txt, int n, String bra, String ket, Ref<String> item);
static String bracketCheckDiagnose(A68 &a68, Node *p, Ref<String> item);
static Node *bracketCheckParse(A68 &a68, Node *top, Node *p);

// a68.h
static const int BUFFER_SIZE = 1024;

static const int SNPRINTF_SIZE = BUFFER_SIZE - 1;

// a68_bufcat (a68-parser.cc, not yet in Parser): safely append SRC
// to DST; the result holds at most LEN - 1 characters.
static void bufcat(A68 &a68, StringBuilder &dst, String src, int len) {
  if (src != nullptr) {
    dst.append(src);
    if (dst.length() > len - 1) {
      dst.setLength(len - 1);
    }
  }
}

// Intelligible diagnostics for the bracket checker.
static void bracketCheckError(A68 &a68, StringBuilder &txt, int n, String bra, String ket, Ref<String> item) {
  String buf;

  if (n == 0) {
    return;
  }

  String stropKet = Keywords::stropKeyword(a68, ket);
  String stropBra = Keywords::stropKeyword(a68, bra);

  // C: BUFCLR (buf);
  // C: if (snprintf (...) < 0) gcc_unreachable ();
  buf = snprintf(a68, SNPRINTF_SIZE, "missing matching %%<%s%%>", (n > 0 ? stropKet : stropBra));

  item.set(n > 0 ? stropKet : stropBra);

  if (txt.length() > 0) {
    bufcat(a68, txt, " or ", BUFFER_SIZE);
  }
  bufcat(a68, txt, buf, BUFFER_SIZE);
}

// Diagnose brackets in local branch of the tree.
static String bracketCheckDiagnose(A68 &a68, Node *p, Ref<String> item) {
  int begins = 0, opens = 0, formatDelims = 0, formatOpens = 0;
  int subs = 0, ifs = 0, cases = 0, dos = 0;

  for (; p != nullptr; p = p->next) {
    switch (p->attribute) {
      case BEGIN_SYMBOL: begins++; break;
      case END_SYMBOL: begins--; break;
      case OPEN_SYMBOL: opens++; break;
      case CLOSE_SYMBOL: opens--; break;
      case FORMAT_DELIMITER_SYMBOL:
        if (formatDelims == 0) {
          formatDelims = 1;
        } else {
          formatDelims = 0;
        }
        break;
      case FORMAT_OPEN_SYMBOL: formatOpens++; break;
      case FORMAT_CLOSE_SYMBOL: formatOpens--; break;
      case SUB_SYMBOL: subs++; break;
      case BUS_SYMBOL: subs--; break;
      case IF_SYMBOL: ifs++; break;
      case FI_SYMBOL: ifs--; break;
      case CASE_SYMBOL: cases++; break;
      case ESAC_SYMBOL: cases--; break;
      case DO_SYMBOL: dos++; break;
      case OD_SYMBOL: dos--; break;
      default: break;
    }
  }

  // C: A68 (edit_line)[0] = '\0';
  StringBuilder editLine;
  bracketCheckError(a68, editLine, begins, "BEGIN", "END", item);
  bracketCheckError(a68, editLine, opens, "(", ")", item);
  bracketCheckError(a68, editLine, formatOpens, "(", ")", item);
  bracketCheckError(a68, editLine, formatDelims, "$", "$", item);
  bracketCheckError(a68, editLine, subs, "[", "]", item);
  bracketCheckError(a68, editLine, ifs, "IF", "FI", item);
  bracketCheckError(a68, editLine, cases, "CASE", "ESAC", item);
  bracketCheckError(a68, editLine, dos, "DO", "OD", item);
  return editLine.toString();
}

// Driver for locally diagnosing non-matching tokens.
static Node *bracketCheckParse(A68 &a68, Node *top, Node *p) {
  for (; p != nullptr; p = p->next) {
    Attribute ket = STOP;
    Node *q = nullptr;
    bool ignoreToken = false;

    switch (p->attribute) {
      case BEGIN_SYMBOL:
        ket = END_SYMBOL;
        q = bracketCheckParse(a68, top, p->next);
        break;
      case OPEN_SYMBOL:
        ket = CLOSE_SYMBOL;
        q = bracketCheckParse(a68, top, p->next);
        break;
      case FORMAT_OPEN_SYMBOL:
        ket = FORMAT_CLOSE_SYMBOL;
        q = bracketCheckParse(a68, top, p->next);
        break;
      case SUB_SYMBOL:
        ket = BUS_SYMBOL;
        q = bracketCheckParse(a68, top, p->next);
        break;
      case IF_SYMBOL:
        ket = FI_SYMBOL;
        q = bracketCheckParse(a68, top, p->next);
        break;
      case CASE_SYMBOL:
        ket = ESAC_SYMBOL;
        q = bracketCheckParse(a68, top, p->next);
        break;
      case DO_SYMBOL:
        ket = OD_SYMBOL;
        q = bracketCheckParse(a68, top, p->next);
        break;
      case END_SYMBOL:
      case CLOSE_SYMBOL:
      case FORMAT_CLOSE_SYMBOL:
      case BUS_SYMBOL:
      case FI_SYMBOL:
      case ESAC_SYMBOL:
      case OD_SYMBOL: return p;
      default: ignoreToken = true;
    }

    if (ignoreToken) {
      ;
    } else if (q != nullptr && q->is(ket)) {
      p = q;
    } else if (q == nullptr) {
      Ref<String> item = box<String>(nullptr);
      String diag = bracketCheckDiagnose(a68, top, item);
      if (diag.length() == 0) {
        a68.diagnostics->error(p, "incorrect nesting, check for missing or unmatched keyword");
      } else {
        String fmt1 = diag;
        String fmt2 = String("incorrect nesting, check for ") << fmt1;
        a68.diagnostics->error(p, fmt2, item.get());
        // C: free (item);
      }
      throw CrashExit();
    } else {
      Ref<String> item = box<String>(nullptr);
      String diag = bracketCheckDiagnose(a68, top, item);
      Fmt a = Fmt::attr(q->attribute);

      if (diag.length() == 0) {
        a68.diagnostics->error(q, "unexpected %e, check for missing or unmatched keyword", a);
      } else {
        String fmt1 = diag;
        String fmt2 = String("unexpected %e, check for ") << fmt1;
        a68.diagnostics->error(q, fmt2, a, item.get());
        // C: free (item);
      }
      throw CrashExit();
    }
  }
  return nullptr;
}

// Driver for globally diagnosing non-matching tokens.
void checkParenthesis(A68 &a68, Node *top) {
  // C: if (!setjmp (A68_PARSER (top_down_crash_exit)))
  try {
    if (bracketCheckParse(a68, top, top) != nullptr) {
      a68.diagnostics->error(top, "incorrect nesting, check for missing or unmatched keyword");
    }
  } catch (const CrashExit &e) {
    // longjmp target: nothing to do.
  }
}

}  // namespace Brackets
}  // namespace a68c
