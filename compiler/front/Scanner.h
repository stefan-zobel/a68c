// C++ port of a68j's Scanner.java, itself a port of ga68's
// a68-parser-scanner.cc: context-dependent Algol 68 tokeniser.
//
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// Context-dependent Algol 68 tokeniser, supporting the UPPER and SUPPER
// stropping regimes.
//
// Porting notes:
// - A C char * pointing into a line is represented by a Cursor: the line
//   (LINE_T *), the text the pointer points into and an index.  As in C, the
//   text stays valid when the line pointer has run off the end of the line
//   list.
// - The scratch buffer scan_buf is an array of characters with explicit NUL
//   terminators, so that the buffer arithmetic of the original (including
//   strlen (sym) on stale buffer contents) behaves identically.
// - The source is read byte-wise, like the C version.
// - SCAN_ERROR throws ScanError; in C it exits the compiler.
//
// Quirks of the original are preserved on purpose and marked with "Sic".
class Scanner {
 public:
  static inline const jchar NULL_CHAR = '\0';
  static inline const jchar STOP_CHAR = 127;
  static inline const jchar FORMFEED_CHAR = '\f';
  static inline const jchar CR_CHAR = '\r';
  static inline const jchar SINGLE_QUOTE_CHAR = '\'';
  static inline const jchar QUOTE_CHAR = '"';
  static inline const jchar APOSTROPHE_CHAR = '\'';
  static inline const jchar BACKSLASH_CHAR = '\\';
  static inline const jchar NEWLINE_CHAR = '\n';
  static inline const jchar EXPONENT_CHAR = 'e';
  static inline const jchar RADIX_CHAR = 'r';
  static inline const jchar POINT_CHAR = '.';
  // a68.h
  static inline const String MONADS = "%^&+-~!?";
  static inline const String NOMADS = "></=*";
  static inline const int BUFFER_SIZE = 1024;

  // Result of lexicalAnalyser.
  struct Result {
    bool emptyProgram;
  };

  // A position in the internal source: the C pair (LINE_T *, char *).  The
  // text T is the string S points into; it may belong to a line other than
  // L (or L may be null) exactly when it does so in C.
  struct Cursor {
    Line *l;
    String t;
    int s;

    Cursor(Line *l, String t, int s) : l(l), t(t), s(s) {}

    Cursor copy() const {
      return Cursor(l, t, s);
    }

    void set(const Cursor &o) {
      l = o.l;
      t = o.t;
      s = o.s;
    }

    // v[k]
    jchar at(int k) const {
      int i = s + k;
      return t != nullptr && i >= 0 && i < t.length() ? t.charAt(i) : NULL_CHAR;
    }

    // v[0]
    jchar ch() const {
      return at(0);
    }

    // v = &(STRING (u)[0]), or NO_TEXT if u is null.
    void startOf(Line *u) {
      l = u;
      if (u != nullptr) {
        t = u->string;
        s = 0;
      } else {
        t = nullptr;
        s = 0;
      }
    }

    // v == NO_TEXT
    bool noText() const {
      return t == nullptr;
    }

    // strlen (v)
    int strlen() const {
      if (t == nullptr) {
        return 0;
      }
      int end = t.indexOf(NULL_CHAR, s);
      return (end < 0 ? t.length() : end) - s;
    }
  };

  explicit Scanner(A68 &a68);

  // a68_lexical_analyser: tokenise the source file and build the initial
  // syntax tree (a linear list of tokens starting at a68.job.topNode).
  Result lexicalAnalyser(String filename);

  static int streq(const Cursor &u, String v);
  static int strneq(const Cursor &u, String v, int n);

 private:
  A68 &a68;
  Options &opts;
  ParserState &ps;
  Diagnostics *diag;
  // The tokeniser's position (l, s in a68_lexical_analyser).
  Cursor cur = Cursor(nullptr, nullptr, 0);
  // Start of the current token (start_l, start_c).
  Line *startL = nullptr;
  int startC = 0;
  // Last node appended to the token list (root).
  Node *root = nullptr;
  // Write index into scan_buf (sym in get_next_token).
  int sym = 0;
  String saveT;

  bool upper();
  bool supper();
  void scanError(bool c, Line *u, int v, String txt);
  void scanError(bool c, const Cursor &at, String txt);
  void saveState(jchar ch);
  jchar restoreState();
  Line *appendSourceLine(String str, Line *refL, String filename, int *lineNum);
  Line *appendEnviron(const List<String> &str, Line *refL, String name);
  [[noreturn]] void unworthy(Line *u, int v, jchar ch);
  void scanBufPut(int at, jchar c);
  void ensureScanBuf(int size);
  bool readSourceFile(String filename);
  jchar nextChar(Cursor &c, bool allowTypo, bool allowOneUnder, bool *foundUnder);
  jchar nextChar(bool allowTypo);
  jchar getGoodChar(jchar c);
  bool isBold(const Cursor &u, String v);
  bool skipString(Cursor &top);
  bool skipComment(Cursor &top, Attribute delim);
  bool skipPragmat(Cursor &top, Attribute delim, bool whitespace);
  bool getPragmatItem(Cursor &top);
  bool nextPreprocessorItem(Cursor &top, Attribute *delim);
  static String ldirname(String filename);
  static String lbasename(String filename);
  static int lastDirSeparator(String filename);
  String relpath(String p1, String p2, String fn);
  static String lrealpath(String q);
  static String homeDirectory();
  static String windowsLongNames(String dir);
  static bool isAbsolute(String filename);
  static bool fileReadP(String filename);
  String findIncludeFile(String curfile, String filename);
  void includeFiles(Line *top);
  void filterError(const SourceFilter::Result *filtered, Line *first);
  String pragment(Attribute type);
  std::vector<jchar> &addOneChar(int at, jchar ch);
  bool isExpChar(jchar ch);
  bool isRadixChar(jchar ch);
  bool isDecimalPoint(jchar ch);
  static Attribute getFormatItem(jchar ch);
  void put(jchar c);
  void terminate();
  jchar scanDigits(jchar c);
  jchar scanExponentPart(jchar c);
  void getNextToken(bool inFormat, Attribute *att);
  void scanStringDenotation(bool inFormat, Attribute *att);
  static bool openNestedClause(Attribute att);
  static bool closeNestedClause(Attribute att);
  void changeCase(bool toUpper);
  void tokeniseSource(int level, bool inFormat);
  void accessGenieFormats();
  Node *insertToken(Node *p, Attribute att, String symbol);
};

}  // namespace a68c
