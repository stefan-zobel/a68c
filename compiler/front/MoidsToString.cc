// C++ port of a68j's MoidsToString.java, itself a port of ga68's
// a68-moids-to-string.cc: pretty-print a MOID.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/MoidsToString.h"

#include "front/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

namespace MoidsToString {

static bool ge(long long a, long long b);
static void bufcat(StringBuilder &dst, String src, int len);
static void addToMoidText(A68 &a68, StringBuilder &dst, String str, long long *w);
static Tag *findIndicantGlobal(A68 &a68, Table *table, Moid *mode);
static void packToString(A68 &a68, StringBuilder &b, Pack *p, long long *w, bool text, Node *idf,
                         bool indicantValue);
static void moidToString2(A68 &a68, StringBuilder &b, Moid *n, long long *w, Node *idf, bool indicantValue);

// a68.h
static const int BUFFER_SIZE = 1024;

static const int SMALL_BUFFER_SIZE = 128;

// #define MAX_MTS in a68_moid_to_string.
static const int MAX_MTS = 8;

// a >= b for C size_t operands.
static bool ge(long long a, long long b) {
  return Long::compareUnsigned(a, b) >= 0;
}

// a68_bufcat (a68-parser.cc): safely append SRC to the NUL-terminated
// buffer DST of LEN chars. Not available in Parser.java, so ported here
// on the StringBuilder that represents the buffer.
static void bufcat(StringBuilder &dst, String src, int len) {
  if (src != nullptr) {
    int d = 0;
    int s = 0;
    int n = len;
    // Find end of dst and left-adjust; do not go past end
    for (; n-- != 0 && d < dst.length(); d++) {
      ;
    }
    int dlen = d;
    n = len - dlen;
    if (n > 0) {
      dst.setLength(d);
      while (s < src.length()) {
        if (n != 1) {
          dst.append(src.charAt(s));
          d++;
          n--;
        }
        s++;
      }
      // d[0] = '\0'
      dst.setLength(d);
    }
    // Better sure than sorry
    if (dst.length() > len - 1) {
      dst.setLength(len - 1);
    }
  }
}

// Add string to MOID text (add_to_moid_text).
static void addToMoidText(A68 &a68, StringBuilder &dst, String str, long long *w) {
  bufcat(dst, str, BUFFER_SIZE);
  w[0] -= str.length();
}

// Find a tag, searching symbol tables towards the root (find_indicant_global).
static Tag *findIndicantGlobal(A68 &a68, Table *table, Moid *mode) {
  if (table != nullptr) {
    for (Tag *s = table->indicants; s != nullptr; s = s->next) {
      if (s->type == mode) {
        return s;
      }
    }
    return findIndicantGlobal(a68, table->previous, mode);
  } else {
    return nullptr;
  }
}

// Pack to string (pack_to_string).
static void packToString(A68 &a68, StringBuilder &b, Pack *p, long long *w, bool text, Node *idf,
                         bool indicantValue) {
  for (; p != nullptr; p = p->next) {
    moidToString2(a68, b, p->type, w, idf, indicantValue);
    if (text) {
      if (p->text != nullptr) {
        addToMoidText(a68, b, " ", w);
        addToMoidText(a68, b, p->text, w);
      }
    }
    if (p != nullptr && p->next != nullptr) {
      addToMoidText(a68, b, ", ", w);
    }
  }
}

// Moid to string 2 (moid_to_string_2).
static void moidToString2(A68 &a68, StringBuilder &b, Moid *n, long long *w, Node *idf, bool indicantValue) {
  bool supperStropping = (a68.options().stropping == Stropping::SUPPER);
  String stropSelf = supperStropping ? "self" : "SELF";
  String stropHip = supperStropping ? "hip" : "HIP";
  String stropCompl = supperStropping ? "compl" : "COMPL";
  String stropLongCompl = supperStropping ? "long compl" : "LONG COMPL";
  String stropLongLongCompl = supperStropping ? "long long compl" : "LONG LONG COMPL";
  String stropWordCompl = supperStropping ? "word compl" : "WORD COMPL";
  String stropString = supperStropping ? "string" : "STRING";
  String stropCollitem = supperStropping ? "collitem" : "COLLITEM";
  // Sic: these are not format strings, so the text contains "%%" literally.
  String stropSimplin = supperStropping ? "%%<simplin%%>" : "%%<SIMPLIN%%>";
  String stropSimplout = supperStropping ? "%%<simplout%%>" : "%%<SIMPLOUT%%>";
  String stropRows = supperStropping ? "%%<rows%%>" : "%%<ROWS%%>";
  String stropVacuum = supperStropping ? "%%<vacuum%%>" : "%%<VACUUM%%>";
  String stropLong = supperStropping ? "long" : "LONG";
  String stropShort = supperStropping ? "short" : "SHORT";
  String stropWord = supperStropping ? "word" : "WORD";
  String stropRef = supperStropping ? "ref" : "REF";
  String stropFlex = supperStropping ? "flex" : "FLEX";
  String stropStruct = supperStropping ? "struct" : "STRUCT";
  String stropUnion = supperStropping ? "union" : "UNION";
  String stropProc = supperStropping ? "proc" : "PROC";

  if (n == nullptr) {
    // Oops. Should not happen.
    addToMoidText(a68, b, "null", w);
    return;
  }

  // Reference to self through REF or PROC.
  if (Postulates::isPostulated(a68, a68.postulates, n) != nullptr) {
    addToMoidText(a68, b, stropSelf, w);
    return;
  }

  // a68j: -fformats. The mode FORMAT is the mode Gformat of the module
  // Genie_Formats; it is presented as FORMAT.
  if (n == a68.modes.FORMAT) {
    addToMoidText(a68, b, supperStropping ? "format" : "FORMAT", w);
    return;
  }

  // If declared by a mode-declaration, present the indicant.
  if (idf != nullptr && !(n->attribute == STANDARD)) {
    Tag *indy = findIndicantGlobal(a68, idf->symbolTable, n);

    if (indy != nullptr) {
      addToMoidText(a68, b, indy->node->info->symbol, w);
      if (!indicantValue) {
        return;
      } else {
        addToMoidText(a68, b, " = ", w);
      }
    }
  }

  // Write the standard modes.
  if (n == a68.modes.HIP) {
    addToMoidText(a68, b, stropHip, w);
  } else if (n == a68.modes.ERROR) {
    addToMoidText(a68, b, "ERROR", w);
  } else if (n == a68.modes.UNDEFINED) {
    addToMoidText(a68, b, "unresolved mode", w);
  } else if (n == a68.modes.C_STRING) {
    addToMoidText(a68, b, "C-STRING", w);
  } else if (n == a68.modes.COMPLEX) {
    addToMoidText(a68, b, stropCompl, w);
  } else if (n == a68.modes.LONG_COMPLEX) {
    addToMoidText(a68, b, stropLongCompl, w);
  } else if (n == a68.modes.LONG_LONG_COMPLEX) {
    addToMoidText(a68, b, stropLongLongCompl, w);
  } else if (n == a68.modes.WORD_COMPLEX) {
    addToMoidText(a68, b, stropWordCompl, w);
  } else if (n == a68.modes.STRING) {
    addToMoidText(a68, b, stropString, w);
  } else if (n == a68.modes.COLLITEM) {
    addToMoidText(a68, b, stropCollitem, w);
  } else if (n->attribute == IN_TYPE_MODE) {
    addToMoidText(a68, b, stropSimplin, w);
  } else if (n->attribute == OUT_TYPE_MODE) {
    addToMoidText(a68, b, stropSimplout, w);
  } else if (n->attribute == ROWS_SYMBOL) {
    addToMoidText(a68, b, stropRows, w);
  } else if (n == a68.modes.VACUUM) {
    addToMoidText(a68, b, stropVacuum, w);
  } else if (n->attribute == VOID_SYMBOL || n->attribute == STANDARD || n->attribute == INDICANT) {
    if (n->dim == 100 /* special DIM value for word */) {
      if (ge(w[0], String("WORD ").length() + n->node->info->symbol.length())) {
        addToMoidText(a68, b, stropWord, w);
        addToMoidText(a68, b, " ", w);
        String stropSymbol = Keywords::stropKeyword(a68, n->node->info->symbol);
        addToMoidText(a68, b, stropSymbol, w);
      } else {
        addToMoidText(a68, b, "..", w);
      }
    } else if (n->dim > 0) {
      long long k = n->dim;

      if (ge(w[0], k * String("LONG ").length() + n->node->info->symbol.length())) {
        while (k-- != 0) {
          addToMoidText(a68, b, stropLong, w);
          addToMoidText(a68, b, " ", w);
        }

        String stropSymbol = Keywords::stropKeyword(a68, n->node->info->symbol);
        addToMoidText(a68, b, stropSymbol, w);
      } else {
        addToMoidText(a68, b, "..", w);
      }
    } else if (n->dim < 0) {
      long long k = -n->dim;

      if (ge(w[0], k * String("SHORT ").length() + n->node->info->symbol.length())) {
        while (k-- != 0) {
          addToMoidText(a68, b, stropShort, w);
          addToMoidText(a68, b, " ", w);
        }

        String stropSymbol = Keywords::stropKeyword(a68, n->node->info->symbol);
        addToMoidText(a68, b, stropSymbol, w);
      } else {
        addToMoidText(a68, b, "..", w);
      }
    } else if (n->dim == 0) {
      String stropSymbol = Keywords::stropKeyword(a68, n->node->info->symbol);
      addToMoidText(a68, b, stropSymbol, w);
    }

    //  Write compxounded modes.
  } else if (n->attribute == REF_SYMBOL) {
    if (ge(w[0], String("REF ..").length())) {
      addToMoidText(a68, b, stropRef, w);
      addToMoidText(a68, b, " ", w);
      moidToString2(a68, b, n->sub, w, idf, indicantValue);
    } else {
      addToMoidText(a68, b, stropRef, w);
      addToMoidText(a68, b, " ..", w);
    }
  } else if (n->attribute == FLEX_SYMBOL) {
    if (ge(w[0], String("FLEX ..").length())) {
      addToMoidText(a68, b, stropFlex, w);
      addToMoidText(a68, b, " ", w);
      moidToString2(a68, b, n->sub, w, idf, indicantValue);
    } else {
      addToMoidText(a68, b, stropFlex, w);
      addToMoidText(a68, b, " ..", w);
    }
  } else if (n->attribute == ROW_SYMBOL) {
    long long j = String("[] ..").length() + (long long)(n->dim - 1) * String(",").length();

    if (ge(w[0], j)) {
      long long k = n->dim - 1;
      addToMoidText(a68, b, "[", w);
      // C: while (k-- > 0) with k a size_t.
      while (k-- != 0) {
        addToMoidText(a68, b, ",", w);
      }
      addToMoidText(a68, b, "] ", w);
      moidToString2(a68, b, n->sub, w, idf, indicantValue);
    } else if (n->dim == 1) {
      addToMoidText(a68, b, "[] ..", w);
    } else {
      long long k = n->dim;
      addToMoidText(a68, b, "[", w);
      while (k-- != 0) {
        addToMoidText(a68, b, ",", w);
      }
      addToMoidText(a68, b, "] ..", w);
    }
  } else if (n->attribute == STRUCT_SYMBOL) {
    long long j = (String("STRUCT ()").length() + (long long)(n->dim - 1) * String(".., ").length() +
                   String("..").length());

    if (ge(w[0], j)) {
      Postulate *save = a68.postulates;
      Postulates::makePostulate(a68, ref(&a68.postulates), n, nullptr);
      addToMoidText(a68, b, stropStruct, w);
      addToMoidText(a68, b, " (", w);
      packToString(a68, b, n->pack, w, true, idf, indicantValue);
      addToMoidText(a68, b, ")", w);
      Postulates::freePostulateList(a68, a68.postulates, save);
      a68.postulates = save;
    } else {
      long long k = n->dim;
      addToMoidText(a68, b, stropStruct, w);
      addToMoidText(a68, b, " (", w);
      // C: while (k-- > 0) with k a size_t.
      while (k-- != 0) {
        addToMoidText(a68, b, ",", w);
      }
      addToMoidText(a68, b, ")", w);
    }
  } else if (n->attribute == UNION_SYMBOL) {
    long long j = (String("UNION ()").length() + (long long)(n->dim - 1) * String(".., ").length() +
                   String("..").length());

    if (ge(w[0], j)) {
      Postulate *save = a68.postulates;
      Postulates::makePostulate(a68, ref(&a68.postulates), n, nullptr);
      addToMoidText(a68, b, stropUnion, w);
      addToMoidText(a68, b, " (", w);
      packToString(a68, b, n->pack, w, false, idf, indicantValue);
      addToMoidText(a68, b, ")", w);
      Postulates::freePostulateList(a68, a68.postulates, save);
      a68.postulates = save;
    } else {
      long long k = n->dim;
      addToMoidText(a68, b, stropUnion, w);
      addToMoidText(a68, b, " (", w);
      // C: while (k-- > 0) with k a size_t.
      while (k-- != 0) {
        addToMoidText(a68, b, ",", w);
      }
      addToMoidText(a68, b, ")", w);
    }
  } else if (n->attribute == PROC_SYMBOL && n->dim == 0) {
    if (ge(w[0], String("PROC ..").length())) {
      addToMoidText(a68, b, stropProc, w);
      addToMoidText(a68, b, " ", w);
      moidToString2(a68, b, n->sub, w, idf, indicantValue);
    } else {
      addToMoidText(a68, b, stropProc, w);
      addToMoidText(a68, b, " ..", w);
    }
  } else if (n->attribute == PROC_SYMBOL && n->dim > 0) {
    long long j = (String("PROC () ..").length() + (long long)(n->dim - 1) * String(".., ").length() +
                   String("..").length());

    if (ge(w[0], j)) {
      Postulate *save = a68.postulates;
      Postulates::makePostulate(a68, ref(&a68.postulates), n, nullptr);
      addToMoidText(a68, b, stropProc, w);
      addToMoidText(a68, b, " (", w);
      packToString(a68, b, n->pack, w, false, idf, indicantValue);
      addToMoidText(a68, b, ") ", w);
      moidToString2(a68, b, n->sub, w, idf, indicantValue);
      Postulates::freePostulateList(a68, a68.postulates, save);
      a68.postulates = save;
    } else {
      long long k = n->dim;

      addToMoidText(a68, b, stropProc, w);
      addToMoidText(a68, b, " (", w);
      // C: while (k-- > 0) with k a size_t.
      while (k-- != 0) {
        addToMoidText(a68, b, ",", w);
      }
      addToMoidText(a68, b, ") ..", w);
    }
  } else if (n->attribute == SERIES_MODE || n->attribute == STOWED_MODE) {
    long long j =
        (String("()").length() + (long long)(n->dim - 1) * String(".., ").length() + String("..").length());

    if (ge(w[0], j)) {
      addToMoidText(a68, b, "(", w);
      packToString(a68, b, n->pack, w, false, idf, indicantValue);
      addToMoidText(a68, b, ")", w);
    } else {
      long long k = n->dim;

      addToMoidText(a68, b, "(", w);
      // C: while (k-- > 0) with k a size_t.
      while (k-- != 0) {
        addToMoidText(a68, b, ",", w);
      }
      addToMoidText(a68, b, ")", w);
    }
  } else {
    // C: snprintf (str, SMALL_BUFFER_SIZE, "\\%d", ATTRIBUTE (n)), which
    // only fails (gcc_unreachable) on an encoding error and cannot
    // truncate an int here.
    String str = String("\\") << ordinal(n->attribute);
    if (str.length() > SMALL_BUFFER_SIZE - 1) {
      str = str.substring(0, SMALL_BUFFER_SIZE - 1);
    }
    addToMoidText(a68, b, str, w);
  }
}

// Pretty-formatted mode N; W is a measure of width (a68_moid_to_string),
// with the default indicant_value = false.
String moidToString(A68 &a68, Moid *n, int w, Node *idf) {
  return moidToString(a68, n, w, idf, false);
}

// Pretty-formatted mode N; W is a measure of width (a68_moid_to_string).
String moidToString(A68 &a68, Moid *n, int w, Node *idf, bool indicantValue) {
  State &st = a68.state<State>();
  // We use a static buffer of MAX_MTS strings. This value 8 should be safe.
  // No more than MAX_MTS calls can be pending in for instance printf.  Instead
  // we could allocate each string on the heap but that leaks memory.
  StringBuilder a;
  st.mtsBuffPtr++;
  if (st.mtsBuffPtr >= MAX_MTS) {
    st.mtsBuffPtr = 0;
  }
  // a[0] = '\0'
  // C: W is a size_t; an int argument is converted with sign extension.
  long long ww[] = {w};
  if (ge(ww[0], BUFFER_SIZE)) {
    ww[0] = BUFFER_SIZE - 1;
  }
  a68.postulates = nullptr;
  if (n != nullptr) {
    moidToString2(a68, a, n, ww, idf, indicantValue);
  } else {
    bufcat(a, "null", BUFFER_SIZE);
  }
  return a.toString();
}

}  // namespace MoidsToString
}  // namespace a68c
