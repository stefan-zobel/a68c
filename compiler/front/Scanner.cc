// C++ port of a68j's Scanner.java, itself a port of ga68's
// a68-parser-scanner.cc: context-dependent Algol 68 tokeniser.
//
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/Scanner.h"

#include "front/Keywords.h"
#include "support/Files.h"

#include "front/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

// Standard prelude and postlude for particular programs, per stropping regime.
static const List<String> UPPER_PRELUDE_START = {"BEGIN", "      BEGIN"};

static const List<String> UPPER_POSTLUDE = {"      END;", "      stop: SKIP", "END"};

static const List<String> SUPPER_PRELUDE_START = {"begin", "     begin"};

static const List<String> SUPPER_POSTLUDE = {"      end;", "      stop: skip", "end"};

// a68j: -fgenie (Options#genie) puts the program into an access clause,
// on lines of the environ, so that the lines of the program keep their
// numbers and a file included by a pragmat on the first line, which
// goes before that line, is inside the clause too.
static const List<String> GENIE_POSTLUDE = {")"};

Scanner::Scanner(A68 &a68)
    : a68(a68), opts(a68.options()), ps(a68.parserState), diag(a68.diagnostics.get()) {}

bool Scanner::upper() {
  return opts.stropping == Stropping::UPPER;
}

bool Scanner::supper() {
  return opts.stropping == Stropping::SUPPER;
}

// SCAN_ERROR (c, u, v, txt) with v given as an index into u's text (-1 = NO_TEXT).
void Scanner::scanError(bool c, Line *u, int v, String txt) {
  if (c) {
    diag->scanError(u, v, txt);
  }
}

void Scanner::scanError(bool c, const Cursor &at, String txt) {
  if (c) {
    diag->scanError(at.l, at.s, txt);
  }
}

// ------------------------------------------------------------------
// Scanner state for character look-ahead.
// ------------------------------------------------------------------

// save_state
void Scanner::saveState(jchar ch) {
  a68.job.scanStateL = cur.l;
  saveT = cur.t;
  a68.job.scanStateS = cur.s;
  a68.job.scanStateC = ch;
}

// restore_state; returns the saved character.
jchar Scanner::restoreState() {
  cur.l = a68.job.scanStateL;
  cur.t = saveT;
  cur.s = a68.job.scanStateS;
  return a68.job.scanStateC;
}

// ------------------------------------------------------------------
// Reading the source file.
// ------------------------------------------------------------------

// append_source_line; returns the new last line.
Line *Scanner::appendSourceLine(String str, Line *refL, String filename, int *lineNum) {
  Line *z = new Line(str, filename, lineNum[0]);
  z->maps = &a68.lineTable;
  z->location = a68.lineTable.lineStart(lineNum[0]++, 80 /* max_column_hint */);
  z->next = nullptr;
  z->previous = refL;
  if (a68.job.topLine == nullptr) {
    a68.job.topLine = z;
  }
  if (refL != nullptr) {
    refL->next = z;
  }
  return z;
}

// append_environ
Line *Scanner::appendEnviron(const List<String> &str, Line *refL, String name) {
  std::string file = name.str();
  a68.lineTable.add(LineMaps::Reason::LC_ENTER, true /* sys_p */, &file, 0 /* to_line */);
  for (String s : str) {
    int lineNum[] = {1};
    refL = appendSourceLine(s, refL, name, lineNum);
  }
  a68.lineTable.add(LineMaps::Reason::LC_LEAVE, false, nullptr, 0);
  return refL;
}

// unworthy: emit a diagnostic if CH is an unworthy character.
void Scanner::unworthy(Line *u, int v, jchar ch) {
  // Sic: the test is inverted in the original.
  if (CType::isPrint(ch)) {
    diag->scanError(u, v, "*%s", "unworthy character");
  } else {
    diag->scanError(u, v, "*%s %c", "unworthy character", ch);
  }
}

// Write a C string into scan_buf at offset 0, followed by NUL.
void Scanner::scanBufPut(int at, jchar c) {
  ensureScanBuf(at + 2);
  ps.scanBuf[at] = c;
}

void Scanner::ensureScanBuf(int size) {
  if (static_cast<int>(ps.scanBuf.size()) < size) {
    ps.scanBuf.resize(std::max(size, static_cast<int>(ps.scanBuf.size()) * 2), NULL_CHAR);
  }
}

// read_source_file: read FILENAME and make the internal copy.
bool Scanner::readSourceFile(String filename) {
  if (!Files::isValidName(filename) || !Files::exists(filename)) {
    diag->fatal(String("could not open source file ") << filename);
  }
  if (Files::isDirectory(filename)) {
    diag->fatal(String("specified file ") << filename << " is a directory");
  }
  a68.job.fileSourceName = filename;
  String buffer;
  if (!Files::readAllBytes(filename, buffer)) {
    diag->fatal(String("could not open source file ") << filename);
  }
  // a68j: -fgenie and -fformats rewrite the text first (A68::sourceFilter).
  SourceFilter::Result filteredResult;
  const SourceFilter::Result *filtered = nullptr;
  if (a68.sourceFilter != nullptr) {
    filteredResult = a68.sourceFilter->apply(buffer);
    filtered = &filteredResult;
    buffer = filtered->text;
  }
  int sourceFileSize = buffer.length();

  // scan_buf is an auxiliary buffer known to be big enough to hold any
  // string contained in the source file.
  ps.maxScanBufLength = sourceFileSize + 1 + 1024;  // +1024 for the environment.
  ps.scanBuf.assign(ps.maxScanBufLength, NULL_CHAR);

  Line *refL = nullptr;
  // Prelude.
  refL = appendEnviron(upper() ? UPPER_PRELUDE_START : SUPPER_PRELUDE_START, refL, "prelude");
  // a68j: the access clause of -fgenie.
  if (opts.genie) {
    refL =
        appendEnviron(List<String>{String("ACCESS ") << opts.genieModules << String(" (")}, refL, "prelude");
  }
  Line *beforeFile = refL;

  // Link all lines into the list. As in C, each line is assembled in
  // scan_buf first (this determines the stale buffer contents later on).
  int lineNum[] = {1};
  std::string mainFile = filename.str();
  a68.lineTable.add(LineMaps::Reason::LC_ENTER, false /* sys_p */, &mainFile, 0 /* to_line */);
  int k = 0;
  std::vector<jchar> &sb = ps.scanBuf;
  while (k < sourceFileSize) {
    int l = 0;
    sb[0] = NULL_CHAR;
    while (k < sourceFileSize && buffer.charAt(k) != NEWLINE_CHAR) {
      if (k < sourceFileSize - 1 && buffer.charAt(k) == CR_CHAR && buffer.charAt(k + 1) == NEWLINE_CHAR) {
        k++;
      } else {
        sb[l++] = buffer.charAt(k++);
        sb[l] = NULL_CHAR;
      }
    }
    sb[l++] = NEWLINE_CHAR;
    sb[l] = NULL_CHAR;
    if (k < sourceFileSize) {
      k++;
    }
    String text = CType::cString(sb, 0);
    refL = appendSourceLine(text, refL, filename, lineNum);
    scanError(l != text.length(), nullptr, -1, "invalid characters in source file");
  }
  // a68j: an error found by the rewrite of -fgenie or -fformats.
  filterError(filtered, beforeFile->next);

  // Extra line before adding postlude.
  a68.lineTable.lineStart(lineNum[0], 80 /* max_column_hint */);

  // a68j: the end of the access clause of -fgenie.
  if (opts.genie) {
    refL = appendEnviron(GENIE_POSTLUDE, refL, "postlude");
  }

  // Postlude.
  refL = appendEnviron(upper() ? UPPER_POSTLUDE : SUPPER_POSTLUDE, refL, "postlude");

  // Include files.
  includeFiles(a68.job.topLine);

  a68.lineTable.add(LineMaps::Reason::LC_LEAVE, false, nullptr, 0);
  return true;
}

// ------------------------------------------------------------------
// Character level.
// ------------------------------------------------------------------

// next_char: get the next character from the internal copy of the source.
// If allowTypo, typographical display features are skipped. If
// allowOneUnder, a single underscore is skipped (and foundUnder[0] set).
jchar Scanner::nextChar(Cursor &c, bool allowTypo, bool allowOneUnder, bool *foundUnder) {
  // Empty source.
  if (c.l == nullptr) {
    return STOP_CHAR;
  }
  if (c.ch() == NEWLINE_CHAR || c.ch() == NULL_CHAR) {
    // Go to new line.
    c.l = c.l->next;
    if (c.l == nullptr) {
      return STOP_CHAR;
    }
    c.t = c.l->string;
    c.s = 0;
  } else {
    c.s++;
  }
  // Skip backslash at the end of lines.
  if (c.ch() == BACKSLASH_CHAR && c.at(1) == NEWLINE_CHAR) {
    c.s++;
    return nextChar(c, allowTypo, allowOneUnder, foundUnder);
  }
  // Deliver next char.
  jchar ch = c.ch();
  if ((allowTypo && (CType::isSpace(ch) || ch == FORMFEED_CHAR)) || (allowOneUnder && ch == '_')) {
    if (ch == '_' && foundUnder != nullptr) {
      foundUnder[0] = true;
    }
    ch = nextChar(c, allowTypo, false, nullptr);
  }
  return ch;
}

jchar Scanner::nextChar(bool allowTypo) {
  return nextChar(cur, allowTypo, false, nullptr);
}

// get_good_char: find the first character that can start a valid symbol.
jchar Scanner::getGoodChar(jchar c) {
  while (c != STOP_CHAR && (CType::isSpace(c) || c == NULL_CHAR)) {
    c = nextChar(false);
  }
  return c;
}

// streq: case-insensitive comparison of u against v, up to the end of either.
int Scanner::streq(const Cursor &u, String v) {
  int diff = 0;
  int i = 0;
  while (diff == 0 && u.at(i) != NULL_CHAR && i < v.length()) {
    diff = CType::toLower(u.at(i)) - CType::toLower(v.charAt(i));
    i++;
  }
  return diff;
}

// strneq: case-insensitive comparison for at most n chars.
int Scanner::strneq(const Cursor &u, String v, int n) {
  int diff = 0;
  int pos = 0;
  while (diff == 0 && u.at(pos) != NULL_CHAR && pos < v.length() && pos < n) {
    diff = CType::toLower(u.at(pos)) - CType::toLower(v.charAt(pos));
    pos++;
  }
  return diff;
}

// is_bold: whether the text at u is bold tag v, for the current stropping regime.
bool Scanner::isBold(const Cursor &u, String v) {
  int len = v.length();
  if (upper()) {
    // UPPER stropping: strncmp (u, v, len) == 0 && !ISUPPER (u[len]).
    for (int i = 0; i < len; i++) {
      if (u.at(i) != v.charAt(i)) {
        return false;
      }
    }
    return !CType::isUpper(u.at(len));
  } else {
    // SUPPER stropping.
    return u.strlen() >= len && CType::isLower(u.at(0)) && strneq(u, v, len) == 0 &&
           !CType::isAlpha(u.at(len)) && !CType::isDigit(u.at(len));
  }
}

// ------------------------------------------------------------------
// Skipping strings, comments and pragmats (used when looking for INCLUDE).
// ------------------------------------------------------------------

// skip_string: returns true if the end of the string denotation is found.
bool Scanner::skipString(Cursor &top) {
  Cursor v = top.copy();
  v.s++;
  while (v.l != nullptr) {
    while (v.ch() != NULL_CHAR) {
      if (v.ch() == QUOTE_CHAR && v.at(1) != QUOTE_CHAR) {
        top.set(v);
        top.s++;
        return true;
      } else if (v.ch() == QUOTE_CHAR && v.at(1) == QUOTE_CHAR) {
        v.s += 2;
      } else {
        v.s++;
      }
    }
    v.startOf(v.l->next);
  }
  return false;
}

// skip_comment: returns true if the end of the comment is found.
bool Scanner::skipComment(Cursor &top, Attribute delim) {
  Cursor v = top.copy();
  int nestingLevel = 1;
  v.s++;
  while (v.l != nullptr) {
    while (v.ch() != NULL_CHAR) {
      Cursor c = v.copy();
      if (v.ch() == QUOTE_CHAR && skipString(c) &&
          (delim == BOLD_COMMENT_BEGIN_SYMBOL || delim == BRIEF_COMMENT_BEGIN_SYMBOL)) {
        v.set(c);
      } else if (isBold(v, "COMMENT") && delim == BOLD_COMMENT_SYMBOL) {
        top.set(v);
        top.s++;
        return true;
      } else if (isBold(v, "CO") && delim == STYLE_I_COMMENT_SYMBOL) {
        top.set(v);
        top.s++;
        return true;
      } else if (v.ch() == '#' && delim == STYLE_II_COMMENT_SYMBOL) {
        top.set(v);
        top.s++;
        return true;
      } else if (isBold(v, "ETON") && delim == BOLD_COMMENT_BEGIN_SYMBOL) {
        nestingLevel -= 1;
        if (nestingLevel == 0) {
          top.set(v);
          top.s++;
          return true;
        }
      } else if (v.ch() == '}' && delim == BRIEF_COMMENT_BEGIN_SYMBOL) {
        nestingLevel -= 1;
        if (nestingLevel == 0) {
          top.set(v);
          top.s++;
          return true;
        }
      } else {
        if ((isBold(v, "NOTE") && delim == BOLD_COMMENT_BEGIN_SYMBOL) ||
            (v.ch() == '{' && delim == BRIEF_COMMENT_BEGIN_SYMBOL)) {
          nestingLevel += 1;
        }
        v.s++;
      }
    }
    v.startOf(v.l->next);
  }
  return false;
}

// skip_pragmat: returns true if the end of the pragmat is found.
bool Scanner::skipPragmat(Cursor &top, Attribute delim, bool whitespace) {
  Cursor v = top.copy();
  while (v.l != nullptr) {
    while (v.ch() != NULL_CHAR) {
      if (isBold(v, "PRAGMAT") && delim == BOLD_PRAGMAT_SYMBOL) {
        top.set(v);
        top.s++;
        return true;
      } else if (isBold(v, "REDRO") && delim == BOLD_PRAGMAT_BEGIN_SYMBOL) {
        top.set(v);
        top.s++;
        return true;
      } else if (isBold(v, "PR") && delim == STYLE_I_PRAGMAT_SYMBOL) {
        top.set(v);
        top.s++;
        return true;
      } else if (v.ch() == ']' && v.at(1) == ']' && delim == STYLE_I_PRAGMAT_BEGIN_SYMBOL) {
        top.set(v);
        top.s++;
        return true;
      } else {
        if (whitespace && !CType::isSpace(v.ch()) && v.ch() != NEWLINE_CHAR) {
          scanError(true, v, "error in pragment");
        } else if (upper() && CType::isUpper(v.ch())) {
          // Skip a bold word as you may trigger on REPR, for instance.
          while (CType::isUpper(v.ch())) {
            v.s++;
          }
        } else if (supper() && CType::isLower(v.ch())) {
          // Skip a tag as you may trigger on expr, for instance.
          while (CType::isLower(v.ch()) || CType::isDigit(v.ch()) || v.ch() == '_') {
            v.s++;
          }
        } else {
          v.s++;
        }
      }
    }
    v.startOf(v.l->next);
  }
  return false;
}

// get_pragmat_item: position of the next token within a pragmat; false if none.
bool Scanner::getPragmatItem(Cursor &top) {
  Cursor v = top.copy();
  while (v.l != nullptr) {
    while (v.ch() != NULL_CHAR) {
      if (!CType::isSpace(v.ch()) && v.ch() != NEWLINE_CHAR) {
        top.set(v);
        return true;
      } else {
        v.s++;
      }
    }
    v.startOf(v.l->next);
  }
  return false;
}

// next_preprocessor_item: scan for the next pragmat. Returns true and
// leaves top at its first item if that item is INCLUDE; returns
// false at the end of the source. delim[0] receives the pragmat
// delimiter.
bool Scanner::nextPreprocessorItem(Cursor &top, Attribute *delim) {
  Cursor v = top.copy();
  delim[0] = STOP;
  while (v.l != nullptr) {
    while (v.ch() != NULL_CHAR) {
      Line *startLine = v.l;
      int startPos = v.s;

      if (v.ch() == QUOTE_CHAR) {
        // Skip string denotation.
        scanError(!skipString(v), startLine, startPos, "unterminated string");
      } else if (Keywords::findKeyword(a68, "COMMENT") != nullptr && isBold(v, "COMMENT")) {
        scanError(!skipComment(v, BOLD_COMMENT_SYMBOL), startLine, startPos, "unterminated comment");
      } else if (Keywords::findKeyword(a68, "CO") != nullptr && isBold(v, "CO")) {
        scanError(!skipComment(v, STYLE_I_COMMENT_SYMBOL), startLine, startPos, "unterminated comment");
      } else if (Keywords::findKeyword(a68, "#") != nullptr && v.ch() == '#') {
        scanError(!skipComment(v, STYLE_II_COMMENT_SYMBOL), startLine, startPos, "unterminated comment");
      } else if (Keywords::findKeyword(a68, "NOTE") != nullptr && isBold(v, "NOTE")) {
        scanError(!skipComment(v, BOLD_COMMENT_BEGIN_SYMBOL), startLine, startPos, "unterminated comment");
      } else if (Keywords::findKeyword(a68, "{") != nullptr && v.ch() == '{') {
        scanError(!skipComment(v, BRIEF_COMMENT_BEGIN_SYMBOL), startLine, startPos, "unterminated comment");
      } else if ((Keywords::findKeyword(a68, "PRAGMAT") != nullptr && isBold(v, "PRAGMAT")) ||
                 (Keywords::findKeyword(a68, "PR") != nullptr && isBold(v, "PR")) ||
                 (Keywords::findKeyword(a68, "ORDER") != nullptr && isBold(v, "ORDER")) ||
                 (Keywords::findKeyword(a68, "[[") != nullptr && v.ch() == '[' && v.at(1) == '[')) {
        // We caught a PRAGMAT.
        if (isBold(v, "PRAGMAT")) {
          delim[0] = BOLD_PRAGMAT_SYMBOL;
          v.s += String("PRAGMAT").length();
        } else if (isBold(v, "PR")) {
          delim[0] = STYLE_I_PRAGMAT_SYMBOL;
          v.s += String("PR").length();
        } else if (v.ch() == '[' && v.at(1) == '[' && !opts.strict && supper()) {
          delim[0] = STYLE_I_PRAGMAT_BEGIN_SYMBOL;
          v.s += String("[[").length();
        }
        // Sic: an ORDER pragmat sets no delimiter.
        bool found = getPragmatItem(v);
        scanError(!found, startLine, startPos, "unterminated pragmat");
        if (streq(v, "INCLUDE") == 0) {
          // Item "INCLUDE" includes a file.
          top.set(v);
          return true;
        } else {
          // Unrecognised item - probably options handled later by the tokeniser.
          scanError(!skipPragmat(v, delim[0], false), startLine, startPos, "unterminated pragmat");
        }
      } else if (upper() && CType::isUpper(v.ch())) {
        // Skip a bold word as you may trigger on REPR, for instance.
        while (CType::isUpper(v.ch())) {
          v.s++;
        }
      } else if (supper() && CType::isLower(v.ch())) {
        // Skip a tag as you may trigger on expr, for instance.
        while (CType::isLower(v.ch()) || CType::isDigit(v.ch()) || v.ch() == '_') {
          v.s++;
        }
      } else {
        v.s++;
      }
    }
    v.startOf(v.l->next);
  }
  top.set(v);
  return false;
}

// ------------------------------------------------------------------
// Include files.
// ------------------------------------------------------------------

// libiberty ldirname: directory part, without trailing slash; "" if none.
String Scanner::ldirname(String filename) {
  int i = lastDirSeparator(filename);
  return i < 0 ? "" : filename.substring(0, i);
}

// libiberty lbasename
String Scanner::lbasename(String filename) {
  int i = lastDirSeparator(filename);
  return i < 0 ? filename : filename.substring(i + 1);
}

// The index of the last directory separator of FILENAME, or -1. As
// libiberty's IS_DIR_SEPARATOR, a backslash is one too on Windows, where
// the path of an included file (relpath) has backslashes.
int Scanner::lastDirSeparator(String filename) {
  int i = filename.lastIndexOf('/');
  if (Files::separatorChar == '\\') {
    i = std::max(i, filename.lastIndexOf('\\'));
  }
  return i;
}

// a68_relpath: concatenate P1/P2/FN and canonicalise it (lrealpath).
String Scanner::relpath(String p1, String p2, String fn) {
  // a68j: with -fgenie, as in Algol 68 Genie (a68g-path.c,
  // a68g_relpath), a directory of the filename that starts with ~ is
  // one in the home directory, and a ~ elsewhere is an ordinary
  // character.
  if (opts.genie && p2.startsWith("~")) {
    return lrealpath(homeDirectory() << p2.substring(1) << String("/") << fn);
  }
  String q = windowsLongNames(p1 << String("/") << p2) << String("/") << fn;
  // Home directory shortcut ~ is a shell extension.
  // Sic: any ~ in the path makes the file not found, also one in the
  // name of a directory (docs/ga68-bug-reports.md, entry 27). a68j:
  // not with -fgenie, see above.
  if (!opts.genie && q.indexOf('~') >= 0) {
    return nullptr;
  }
  return lrealpath(q);
}

// libiberty lrealpath: the canonical path, or a copy of Q on failure.
String Scanner::lrealpath(String q) {
  String r = Files::realPath(q);
  return r != nullptr ? r : q;
}

// The home directory: $HOME, as Algol 68 Genie takes it, else the one of the user.
String Scanner::homeDirectory() {
  return Files::homeDirectory();
}

// a68j: on Windows, DIR with its short (8.3) names, such as STEFAN~1,
// replaced by the long ones, if DIR exists, so that the ~ of a short
// name does not make an included file not found. A ~ in a long name
// stays.
String Scanner::windowsLongNames(String dir) {
  if (Files::separatorChar != '\\' || dir.indexOf('~') < 0) {
    return dir;
  }
  String r = Files::realPath(dir);
  return r != nullptr ? r : dir;
}

// a68j: whether FILENAME is an absolute path (false for a name that the
// file system cannot have: one with a NUL character, and on Windows also
// with a ':', '*', '?', '<', '>' or '|' out of place). In C such a name
// just names no file, so such a file is not found, as in ga68.
bool Scanner::isAbsolute(String filename) {
  return Files::isAbsolute(filename);
}

// file_read_p
bool Scanner::fileReadP(String filename) {
  return filename != nullptr && Files::isReadable(filename);
}

// find_include_file
String Scanner::findIncludeFile(String curfile, String filename) {
  String fnbdir = ldirname(filename);
  String incfile = lbasename(filename);
  // isAbsolute instead of a test for a leading '/', for Windows paths.
  if (!isAbsolute(filename)) {
    String sourcedir = ldirname(curfile);
    // Sic: if the including file has no directory but the filename
    // has one, the path becomes "/dir/file", absolute, and the file
    // is not found (docs/ga68-bug-reports.md, entry 25). a68j: with
    // -fgenie the file is looked for relative to the including
    // file, as Algol 68 Genie does.
    if (sourcedir.isEmpty() && (fnbdir.isEmpty() || opts.genie)) {
      sourcedir = ".";
    }
    String tmpfpath = relpath(sourcedir, fnbdir, incfile);
    if (fileReadP(tmpfpath)) {
      return tmpfpath;
    }
    for (String includeDir : a68.includePaths) {
      tmpfpath = relpath(includeDir, fnbdir, incfile);
      if (tmpfpath == nullptr || !isAbsolute(tmpfpath)) {
        tmpfpath = relpath(sourcedir, fnbdir, incfile);
      }
      if (fileReadP(tmpfpath)) {
        return tmpfpath;
      }
    }
    return nullptr;
  } else {
    return fileReadP(filename) ? filename : nullptr;
  }
}

// include_files: handle the INCLUDE pragmat. Syntax: PR include "filename" PR.
// The file gets inserted before the line containing the pragmat, which
// preserves line numbers. A file is included at most once.
void Scanner::includeFiles(Line *top) {
  bool makePass = true;
  while (makePass) {
    Cursor v = Cursor(top, top->string, 0);
    makePass = false;
    while (v.l != nullptr) {
      Attribute prLim[1] = {STOP};
      bool item = nextPreprocessorItem(v, prLim);
      Line *startL = v.l;
      int startC = v.s;
      // Search for PR include "filename" PR.
      if (item && streq(v, "INCLUDE") == 0) {
        // Skip to filename.
        while (CType::isAlpha(v.ch())) {
          v.s++;
        }
        while (CType::isSpace(v.ch())) {
          v.s++;
        }
        // Scan quoted filename.
        scanError(v.ch() != QUOTE_CHAR && v.ch() != '\'', startL, startC, "incorrect filename");
        jchar delim = v.ch();
        v.s++;
        StringBuilder fnb;
        // Scan Algol 68 string (note: "" denotes a ").
        do {
          scanError(v.ch() == NEWLINE_CHAR || v.ch() == NULL_CHAR, startL, startC, "incorrect filename");
          scanError(fnb.length() == BUFFER_SIZE - 1, startL, startC, "incorrect filename");
          if (v.ch() == delim) {
            while (v.ch() == delim && v.at(1) == delim) {
              scanError(fnb.length() == BUFFER_SIZE - 1, startL, startC, "incorrect filename");
              fnb.append(delim);
              v.s += 2;
            }
          } else if (CType::isPrint(v.ch())) {
            fnb.append(v.ch());
            v.s++;
          } else {
            scanError(true, startL, startC, "incorrect filename");
          }
        } while (v.ch() != delim);

        // Insist that the pragmat is closed properly.
        v.s++;
        scanError(!skipPragmat(v, prLim[0], true), startL, startC, "unterminated pragmat");
        scanError(fnb.length() == 0, startL, startC, "incorrect filename");

        String sourcefile = v.l->filename != nullptr ? v.l->filename : String(".");
        String fn = findIncludeFile(sourcefile, fnb.toString());
        scanError(fn == nullptr, startL, startC, "included file not found");

        // Ignore the file when included more than once.
        bool already = false;
        for (Line *t = top; t != nullptr; t = t->next) {
          if (t->filename.equals(fn)) {
            already = true;
            break;
          }
        }
        if (already) {
          continue;
        }

        // Access the file.
        String fbuf;
        if (!Files::readAllBytes(fn, fbuf)) {
          scanError(true, startL, startC, "error opening included file");
        }
        // a68j: -fgenie and -fformats rewrite the text first (A68::sourceFilter).
        SourceFilter::Result filteredResult;
        const SourceFilter::Result *filtered = nullptr;
        if (a68.sourceFilter != nullptr) {
          filteredResult = a68.sourceFilter->apply(fbuf);
          filtered = &filteredResult;
          fbuf = filtered->text;
        }
        int fsize = fbuf.length();

        // Buffer still usable?
        if (fsize > ps.maxScanBufLength) {
          ps.maxScanBufLength = fsize;
          ps.scanBuf.assign(8 + ps.maxScanBufLength, NULL_CHAR);
        }
        std::vector<jchar> &sb = ps.scanBuf;

        std::string included = fn.str();
        a68.lineTable.add(LineMaps::Reason::LC_ENTER, false /* sys_p */, &included, 0 /* to_line */);

        // Link all lines into the list.
        int linum[] = {1};
        Line *s = v.l;
        Line *t = s->previous;
        int k = 0;
        if (fsize == 0) {
          // If file is empty, insert single empty line.
          sb[0] = NEWLINE_CHAR;
          sb[1] = NULL_CHAR;
          t = appendSourceLine("\n", t, fn, linum);
        } else {
          while (k < fsize) {
            int n = 0;
            sb[0] = NULL_CHAR;
            while (k < fsize && fbuf.charAt(k) != NEWLINE_CHAR) {
              jchar fc = fbuf.charAt(k);
              // In C, char is signed: bytes >= 128 are not control characters.
              scanError((CType::isCntrl(fc) && !CType::isSpace(fc)) || fc == STOP_CHAR, startL, startC,
                        "invalid characters in included file");
              sb[n++] = fbuf.charAt(k++);
              sb[n] = NULL_CHAR;
            }
            sb[n++] = NEWLINE_CHAR;
            sb[n] = NULL_CHAR;
            if (k < fsize) {
              k++;
            }
            t = appendSourceLine(CType::cString(sb, 0), t, fn, linum);
          }
        }

        // Conclude and go find another include directive, if any.
        a68.lineTable.add(LineMaps::Reason::LC_LEAVE, false, nullptr, 0);
        // a68j: the line before the included file, for filterError.
        Line *beforeFile = s->previous;
        t->next = s;
        s->previous = t;
        filterError(filtered, beforeFile->next);
        makePass = true;
      }
    }
  }
}

// a68j: reports the error that the rewrite of a source file (-fgenie,
// -fformats, A68#sourceFilter) found, if any, at its line among the
// lines of the file that start at FIRST.
void Scanner::filterError(const SourceFilter::Result *filtered, Line *first) {
  if (filtered == nullptr || filtered->error == nullptr) {
    return;
  }
  Line *u = first;
  for (int n = 1; n < filtered->errorLine && u != nullptr && u->next != nullptr &&
                  u->next->filename.equals(first->filename);
       n++) {
    u = u->next;
  }
  diag->scanError(u, 0, "%s", filtered->error);
}

// ------------------------------------------------------------------
// Pragments (pragmats and comments).
// ------------------------------------------------------------------

// pragment: handle a pragmat or comment; returns its text including the delimiters.
String Scanner::pragment(Attribute type) {
  String termS = nullptr;
  String begS = nullptr;
  jchar c = cur.ch();
  Line *startLine = cur.l;
  int startPos = cur.s;
  bool pragmat = false;

  // Set terminator to look for.
  if (upper()) {
    if (type == STYLE_I_COMMENT_SYMBOL) {
      termS = "CO";
    } else if (type == STYLE_II_COMMENT_SYMBOL) {
      termS = "#";
    } else if (type == BOLD_COMMENT_SYMBOL) {
      termS = "COMMENT";
    } else if (type == BOLD_COMMENT_BEGIN_SYMBOL) {
      begS = "NOTE";
      termS = "ETON";
    } else if (type == BRIEF_COMMENT_BEGIN_SYMBOL) {
      begS = "{";
      termS = "}";
    } else if (type == STYLE_I_PRAGMAT_SYMBOL) {
      termS = "PR";
      pragmat = true;
    } else if (type == BOLD_PRAGMAT_SYMBOL) {
      termS = "PRAGMAT";
      pragmat = true;
    }
  } else {
    // SUPPER stropping.
    if (type == STYLE_I_COMMENT_SYMBOL) {
      termS = "co";
    } else if (type == STYLE_II_COMMENT_SYMBOL) {
      termS = "#";
    } else if (type == BOLD_COMMENT_SYMBOL) {
      termS = "comment";
    } else if (type == BOLD_COMMENT_BEGIN_SYMBOL) {
      begS = "note";
      termS = "eton";
    } else if (type == BRIEF_COMMENT_BEGIN_SYMBOL) {
      begS = "{";
      termS = "}";
    } else if (type == STYLE_I_PRAGMAT_SYMBOL) {
      termS = "pr";
      pragmat = true;
    } else if (type == STYLE_I_PRAGMAT_BEGIN_SYMBOL) {
      termS = "]]";
      pragmat = true;
    } else if (type == BOLD_PRAGMAT_SYMBOL) {
      termS = "pragmat";
      pragmat = true;
    }
  }
  if (termS == nullptr) {
    // In C this would dereference a NULL pointer.
    throw InternalError("no terminator for pragment");
  }

  int begSLength = begS != nullptr ? begS.length() : 0;
  int termSLength = termS.length();

  // Scan for terminator.
  bool nestableComment = begS != nullptr;
  int nestingLevel = 1;
  std::vector<jchar> &sb = ps.scanBuf;
  int charsInBuf = 0;
  sb[charsInBuf] = NULL_CHAR;
  bool stop = false;
  while (!stop) {
    scanError(c == STOP_CHAR, startLine, startPos, "unterminated pragment");

    // A ".." or '..' delimited string in a PRAGMAT, or a ".." in a nestable comment.
    if ((pragmat && (c == QUOTE_CHAR || c == '\'')) || (nestableComment && c == QUOTE_CHAR)) {
      jchar delim = c;
      bool eos = false;
      sb = addOneChar(charsInBuf++, c);
      c = nextChar(false);
      while (!eos) {
        scanError(c == NEWLINE_CHAR || c == NULL_CHAR, startLine, startPos,
                  "string within pragment exceeds end of line");
        if (c == delim) {
          sb = addOneChar(charsInBuf++, delim);
          saveState(c);
          c = nextChar(false);
          if (c == delim) {
            c = nextChar(false);
          } else {
            c = restoreState();
            eos = true;
          }
        } else if (CType::isPrint(c)) {
          sb = addOneChar(charsInBuf++, c);
          c = nextChar(false);
        } else {
          unworthy(startLine, startPos, c);
        }
      }
    } else if (c == NEWLINE_CHAR || c == NULL_CHAR) {
      sb = addOneChar(charsInBuf++, NEWLINE_CHAR);
    } else if (CType::isPrint(c) || CType::isSpace(c)) {
      sb = addOneChar(charsInBuf++, c);
    }

    bool skipTerminatorCheck = false;
    if (nestableComment && charsInBuf >= begSLength) {
      // If we find another instance of the nestable begin mark, bump the
      // nesting level and continue scanning.
      if (CType::cString(sb, charsInBuf - begSLength).equals(begS)) {
        nestingLevel += 1;
        skipTerminatorCheck = true;
      }
    }

    if (!skipTerminatorCheck && charsInBuf >= termSLength) {
      // Check whether we encountered the terminator. Mind nesting if necessary.
      if (CType::cString(sb, charsInBuf - termSLength).equals(termS)) {
        if (nestableComment) {
          nestingLevel -= 1;
          stop = (nestingLevel == 0);
        } else {
          stop = true;
        }
      }
    }
    c = nextChar(false);
  }

  sb[charsInBuf - termSLength] = NULL_CHAR;
  return termS << CType::cString(sb, 0) << termS;
}

// ADD_ONE_CHAR, growing the buffer if needed; returns the (possibly new) buffer.
std::vector<jchar> &Scanner::addOneChar(int at, jchar ch) {
  scanBufPut(at, ch);
  ps.scanBuf[at + 1] = NULL_CHAR;
  return ps.scanBuf;
}

// ------------------------------------------------------------------
// Look-ahead helpers for denotations.
// ------------------------------------------------------------------

// is_exp_char: whether input shows an exponent character. Works for both regimes.
bool Scanner::isExpChar(jchar ch) {
  bool ret = false;
  saveState(ch);
  if (CType::strchr("eE", ch)) {
    ch = nextChar(true);
    ret = CType::strchr("+-0123456789", ch);
  }
  restoreState();
  return ret;
}

// is_radix_char
bool Scanner::isRadixChar(jchar ch) {
  bool ret = false;
  saveState(ch);
  if (ch == RADIX_CHAR) {
    ch = nextChar(true);
    ret = CType::strchr("0123456789abcdef", ch);
  }
  restoreState();
  return ret;
}

// is_decimal_point
bool Scanner::isDecimalPoint(jchar ch) {
  bool ret = false;
  saveState(ch);
  if (ch == POINT_CHAR) {
    ch = nextChar(true);
    if (CType::strchr("eE", ch)) {
      ch = nextChar(true);
      ret = CType::strchr("+-0123456789", ch);
    } else {
      ret = CType::strchr("0123456789", ch);
    }
  }
  restoreState();
  return ret;
}

// get_format_item: attribute for a format item.
Attribute Scanner::getFormatItem(jchar ch) {
  switch (CType::toLower(ch)) {
    case 'a': return FORMAT_ITEM_A;
    case 'b': return FORMAT_ITEM_B;
    case 'c': return FORMAT_ITEM_C;
    case 'd': return FORMAT_ITEM_D;
    case 'e': return FORMAT_ITEM_E;
    case 'f': return FORMAT_ITEM_F;
    case 'g': return FORMAT_ITEM_G;
    case 'h': return FORMAT_ITEM_H;
    case 'i': return FORMAT_ITEM_I;
    case 'j': return FORMAT_ITEM_J;
    case 'k': return FORMAT_ITEM_K;
    case 'l':
    case '/': return FORMAT_ITEM_L;
    case 'm': return FORMAT_ITEM_M;
    case 'n': return FORMAT_ITEM_N;
    case 'o': return FORMAT_ITEM_O;
    case 'p': return FORMAT_ITEM_P;
    case 'q': return FORMAT_ITEM_Q;
    case 'r': return FORMAT_ITEM_R;
    case 's': return FORMAT_ITEM_S;
    case 't': return FORMAT_ITEM_T;
    case 'u': return FORMAT_ITEM_U;
    case 'v': return FORMAT_ITEM_V;
    case 'w': return FORMAT_ITEM_W;
    case 'x': return FORMAT_ITEM_X;
    case 'y': return FORMAT_ITEM_Y;
    case 'z': return FORMAT_ITEM_Z;
    case '+': return FORMAT_ITEM_PLUS;
    case '-': return FORMAT_ITEM_MINUS;
    case POINT_CHAR: return FORMAT_ITEM_POINT;
    case '%': return FORMAT_ITEM_ESCAPE;
    default: return STOP;
  }
}

// ------------------------------------------------------------------
// Tokens.
// ------------------------------------------------------------------

// (sym++)[0] = c
void Scanner::put(jchar c) {
  scanBufPut(sym++, c);
}

// sym[0] = '\0'
void Scanner::terminate() {
  scanBufPut(sym, NULL_CHAR);
}

// SCAN_DIGITS
jchar Scanner::scanDigits(jchar c) {
  while (CType::isDigit(c)) {
    put(c);
    c = nextChar(true);
  }
  return c;
}

// SCAN_EXPONENT_PART
jchar Scanner::scanExponentPart(jchar c) {
  put(EXPONENT_CHAR);
  c = nextChar(true);
  if (c == '+' || c == '-') {
    put(c);
    c = nextChar(true);
  }
  scanError(!CType::isDigit(c), startL, startC, "invalid exponent digit");
  return scanDigits(c);
}

// get_next_token: get the next token. Its text is left in scan_buf and its
// kind in att[0] (left unchanged at end of file).
//
// Recognised tokens: FORMAT_ITEM_* and STATIC_REPLICATOR in formats,
// BOLD_TAG, IDENTIFIER, IDENTIFIER_WITH_UNDERSCORES, REAL_DENOTATION,
// POINT_SYMBOL, BITS_DENOTATION, INT_DENOTATION, ROW_CHAR_DENOTATION,
// LITERAL, STOP (single and compound punctuation), EQUALS_SYMBOL and
// OPERATOR.
void Scanner::getNextToken(bool inFormat, Attribute *att) {
  jchar c = cur.ch();
  sym = 0;
  terminate();
  c = getGoodChar(c);
  startL = cur.l;
  startC = cur.s;
  if (c == STOP_CHAR) {
    // We are at EOF.
    put(STOP_CHAR);
    terminate();
    return;
  }

  if (inFormat) {
    // In a format.
    String formatItems = "/%\\+-.abcdefghijklmnopqrstuvwxyz";
    if (CType::strchr(formatItems, c)) {
      // General format items.
      put(c);
      terminate();
      att[0] = getFormatItem(c);
      nextChar(false);
      return;
    }
    if (CType::isDigit(c)) {
      // INT denotation for static replicator.
      c = scanDigits(c);
      terminate();
      att[0] = STATIC_REPLICATOR;
      return;
    }
  }

  if (CType::isUpper(c)) {
    // Bold taggles are enabled only in gnu68.
    bool allowOneUnder = !opts.strict;
    if (upper()) {
      // In UPPER stropping a bold tag is an upper case word.
      while (CType::isUpper(c)) {
        put(c);
        c = nextChar(cur, false, allowOneUnder, nullptr);
      }
    } else {
      // In SUPPER stropping a bold tag is a capitalized word that may
      // contain letters and digits.
      while (CType::isAlpha(c) || CType::isDigit(c)) {
        put(c);
        c = nextChar(cur, false, allowOneUnder, nullptr);
      }
    }
    terminate();
    att[0] = BOLD_TAG;
  } else if (CType::isLower(c)) {
    // In both regimes a tag is a lower case word which may contain
    // letters and digits. In SUPPER stropping, however, it is not
    // allowed to have blanks separating the taggles within tags.
    bool foundUnder[] = {false};
    bool allowTypo = !supper();
    // Lower case word - identifier.
    while (CType::isLower(c) || CType::isDigit(c)) {
      put(c);
      c = nextChar(cur, allowTypo, true, foundUnder);
    }
    terminate();
    att[0] = foundUnder[0] ? IDENTIFIER_WITH_UNDERSCORES : IDENTIFIER;
  } else if (c == POINT_CHAR) {
    // Begins with a point symbol - point, L REAL denotation.
    if (isDecimalPoint(c)) {
      put('0');
      put(POINT_CHAR);
      c = nextChar(true);
      c = scanDigits(c);
      if (isExpChar(c)) {
        c = scanExponentPart(c);
      }
      terminate();
      att[0] = REAL_DENOTATION;
    } else {
      c = nextChar(true);
      put(POINT_CHAR);
      terminate();
      att[0] = POINT_SYMBOL;
    }
  } else if (!opts.strict && c == SINGLE_QUOTE_CHAR) {
    c = nextChar(true);
    put(SINGLE_QUOTE_CHAR);
    terminate();
    att[0] = QUOTE_SYMBOL;
  } else if (CType::isDigit(c)) {
    // Something that begins with a digit: L INT denotation, L REAL denotation.
    c = scanDigits(c);
    if (isDecimalPoint(c)) {
      c = nextChar(true);
      if (isExpChar(c)) {
        put(POINT_CHAR);
        put('0');
        c = scanExponentPart(c);
        att[0] = REAL_DENOTATION;
      } else {
        put(POINT_CHAR);
        c = scanDigits(c);
        if (isExpChar(c)) {
          c = scanExponentPart(c);
        }
        att[0] = REAL_DENOTATION;
      }
    } else if (isExpChar(c)) {
      c = scanExponentPart(c);
      att[0] = REAL_DENOTATION;
    } else if (isRadixChar(c)) {
      // Parse the radix, which is expressed in base 10.
      put(c);
      terminate();
      String digits = CType::cString(ps.scanBuf, 0);
      long long radix = 0;
      for (int i = 0; i < digits.length() - 1 && radix >= 0; i++) {
        radix = radix * 10 + (digits.charAt(i) - '0');
        if (radix > 1000000000000LL) {
          radix = -1;  // In C: strtoul overflow, an internal error.
        }
      }
      // Validate radix.
      if (radix != 2 && radix != 4 && radix != 8 && (opts.strict || radix != 10) && radix != 16) {
        scanError(true, startL, cur.s, "invalid radix in %<bits%> denotation");
      }
      // Get the rest of the bits literal. In SUPPER stropping,
      // typographical display features are not allowed in bits
      // denotations with radix 16, to avoid reading "16r0 do" as 16r0d.
      c = nextChar(true);
      while ((radix == 2 && (c == '0' || c == '1')) || (radix == 4 && (c >= '0' && c <= '3')) ||
             (radix == 8 && (c >= '0' && c <= '7')) || (!opts.strict && radix == 10 && CType::isDigit(c)) ||
             (radix == 16 && (CType::isDigit(c) || CType::strchr("abcdef", c)))) {
        put(c);
        c = nextChar(cur, !supper() || radix != 16, false, nullptr);
      }
      att[0] = BITS_DENOTATION;
    } else {
      att[0] = INT_DENOTATION;
    }
    terminate();
  } else if (c == QUOTE_CHAR) {
    scanStringDenotation(inFormat, att);
  } else if (c == '[' && !opts.strict && supper()) {
    // Either a single [ or [[ for a pragmat.
    put(c);
    c = nextChar(false);
    if (c == '[') {
      put(c);
      nextChar(false);
    }
    terminate();
    att[0] = STOP;
  } else if (c == ']' && !opts.strict && supper()) {
    // Either a single ] or ]] for a pragmat.
    put(c);
    c = nextChar(false);
    if (c == ']') {
      put(c);
      nextChar(false);
    }
    terminate();
    att[0] = STOP;
  } else if (CType::strchr("#$(){}[],;@", c)) {
    // Single character symbols.
    put(c);
    nextChar(false);
    terminate();
    att[0] = STOP;
  } else if (c == '|') {
    // Bar.
    put(c);
    c = nextChar(false);
    if (c == ':') {
      put(c);
      nextChar(false);
    }
    terminate();
    att[0] = STOP;
  } else if (c == ':') {
    // Colon, semicolon, IS, ISNT.
    put(c);
    c = nextChar(false);
    if (c == '=') {
      put(c);
      if ((c = nextChar(false)) == ':') {
        put(c);
        c = nextChar(false);
      }
    } else if (c == '/') {
      put(c);
      if ((c = nextChar(false)) == '=') {
        put(c);
        if ((c = nextChar(false)) == ':') {
          put(c);
          c = nextChar(false);
        }
      }
    } else if (c == ':') {
      put(c);
      if ((c = nextChar(false)) == '=') {
        put(c);
      }
    }
    terminate();
    att[0] = STOP;
  } else if (c == '=') {
    // Operator starting with "=".
    int scanned = sym;
    put(c);
    c = nextChar(false);
    if (CType::strchr(NOMADS, c)) {
      put(c);
      c = nextChar(false);
    }
    if (c == '=') {
      put(c);
      if (nextChar(false) == ':') {
        put(':');
        c = nextChar(false);
        // Sic: strlen (sym), not strlen (scanned): this measures
        // stale buffer contents beyond the token.
        if (CType::strlen(ps.scanBuf, sym) < 4 && c == '=') {
          put('=');
          nextChar(false);
        }
      }
    } else if (c == ':') {
      put(c);
      terminate();
      if (nextChar(false) == '=') {
        put('=');
        nextChar(false);
      } else {
        String s = CType::cString(ps.scanBuf, scanned);
        scanError(!(s.equals("=:") || s.equals("==:")), startL, startC, "invalid operator tag");
      }
    }
    terminate();
    att[0] = CType::cString(ps.scanBuf, scanned).equals("=") ? EQUALS_SYMBOL : OPERATOR;
  } else if (CType::strchr(MONADS, c) || CType::strchr(NOMADS, c)) {
    // Operator.
    int scanned = sym;
    put(c);
    c = nextChar(false);
    if (CType::strchr(NOMADS, c)) {
      put(c);
      c = nextChar(false);
    }
    if (c == '=') {
      put(c);
      if (nextChar(false) == ':') {
        put(':');
        c = nextChar(false);
        if (CType::strlen(ps.scanBuf, scanned) < 4 && c == '=') {
          put('=');
          nextChar(false);
        }
      }
    } else if (c == ':') {
      put(c);
      terminate();
      if (nextChar(false) == '=') {
        put('=');
        terminate();
        nextChar(false);
      } else {
        scanError(!CType::cString(ps.scanBuf, scanned + 1).equals("=:"), startL, startC,
                  "invalid operator tag");
      }
    }
    terminate();
    att[0] = OPERATOR;
  } else {
    // Afuuus ... strange characters!
    unworthy(startL, startC, c);
  }
}

// The STRING denotation branch of get_next_token.
void Scanner::scanStringDenotation(bool inFormat, Attribute *att) {
  jchar c;
  bool stop = false;
  while (!stop) {
    c = nextChar(false);
    while (c != QUOTE_CHAR && c != STOP_CHAR) {
      if (c == APOSTROPHE_CHAR) {
        put(c);
        c = nextChar(false);
        switch (c) {
          case APOSTROPHE_CHAR:
          case 'n':
          case 'f':
          case 'r':
          case 't': put(c); break;
          case '(': {
            // Sic: num_code_points is never incremented in the original.
            int numCodePoints = 0;
            put(c);
            // Process code points.
            while (true) {
              // Skip white spaces.
              do {
                c = nextChar(false);
              } while (CType::isSpace(c));
              // See if we are done.
              if (c == ')') {
                scanError(numCodePoints == 0, startL, cur.s,
                          "expected at least one character point in string break");
                put(c);
                break;
              } else if (c == 'u' || c == 'U') {
                put(c);
                // Process a code point.
                jchar u = c;
                int numdigits = (u == 'u' ? 4 : 8);
                int startpos = cur.s;
                int i = 0;
                do {
                  c = nextChar(false);
                  if (!(CType::isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
                    scanError(true, startL, startpos,
                              u == 'u' ? "expected four hex digits in string break character point"
                                       : "expected eight hex digits in string break character point");
                  }
                  put(c);
                  i += 1;
                } while (i < numdigits);
                // Skip white spaces.
                do {
                  c = nextChar(false);
                } while (CType::isSpace(c));
                // Comma or end of list.
                if (c == ')') {
                  put(c);
                  break;
                }
                scanError(c != ',', startL, cur.s, "expected %<,%> or %<)%> in string break");
              } else {
                scanError(true, startL, cur.s, "unterminated list of character codes");
              }
            }
          } break;
          default: scanError(true, startL, cur.s, "invalid string break sequence"); break;
        }
      } else {
        scanError(c == NEWLINE_CHAR || c == NULL_CHAR, startL, startC, "string exceeds end of line");
        put(c);
      }
      c = nextChar(false);
    }
    scanError(cur.l == nullptr, startL, startC, "unterminated string");
    c = nextChar(false);
    if (c == QUOTE_CHAR) {
      put(QUOTE_CHAR);
    } else {
      stop = true;
    }
  }
  terminate();
  att[0] = inFormat ? LITERAL : ROW_CHAR_DENOTATION;
}

// open_nested_clause
bool Scanner::openNestedClause(Attribute att) {
  switch (att) {
    case OPEN_SYMBOL:
    case BEGIN_SYMBOL:
    case PAR_SYMBOL:
    case IF_SYMBOL:
    case CASE_SYMBOL:
    case FOR_SYMBOL:
    case FROM_SYMBOL:
    case BY_SYMBOL:
    case TO_SYMBOL:
    case WHILE_SYMBOL:
    case DO_SYMBOL:
    case SUB_SYMBOL: return true;
    default: return false;
  }
}

// close_nested_clause
bool Scanner::closeNestedClause(Attribute att) {
  switch (att) {
    case CLOSE_SYMBOL:
    case END_SYMBOL:
    case FI_SYMBOL:
    case ESAC_SYMBOL:
    case OD_SYMBOL:
    case BUS_SYMBOL: return true;
    default: return false;
  }
}

// make_lower_case / make_upper_case on the NUL-terminated scan_buf.
void Scanner::changeCase(bool toUpper) {
  std::vector<jchar> &sb = ps.scanBuf;
  for (int i = 0; i < static_cast<int>(sb.size()) && sb[i] != NULL_CHAR; i++) {
    sb[i] = toUpper ? CType::toUpper(sb[i]) : CType::toLower(sb[i]);
  }
}

// tokenise_source: construct a linear list of tokens.
void Scanner::tokeniseSource(int level, bool inFormat) {
  String pragmatLpr = nullptr;
  Attribute pragmatLprt = STOP;
  Line *pragmatLprl = nullptr;
  int pragmatLprc = -1;

  String commentLpr = nullptr;
  Attribute commentLprt = STOP;
  Line *commentLprl = nullptr;
  int commentLprc = -1;

  while (!ps.stopScanner) {
    Attribute attH[] = {STOP};
    getNextToken(inFormat, attH);
    Attribute att = attH[0];
    std::vector<jchar> &sb = ps.scanBuf;

    if (sb[0] == STOP_CHAR) {
      ps.stopScanner = true;
    } else if (CType::strlen(sb, 0) > 0 || att == ROW_CHAR_DENOTATION || att == LITERAL) {
      Keyword *kw;
      String c = nullptr;
      bool makeNode = true;
      String trailing = nullptr;

      if (upper()) {
        // In UPPER stropping all symbols in R9.4.1 are expressed as
        // bold tags like "BEGIN", or symbols like "@".
        if (att != IDENTIFIER && att != IDENTIFIER_WITH_UNDERSCORES) {
          kw = Keywords::findKeyword(a68, CType::cString(sb, 0));
        } else {
          kw = nullptr;
        }
      } else {
        // In SUPPER stropping all symbols in R9.4.1 are expressed as
        // tags like "begin", or symbols like "@".

        // Normalize bold tags to all upper-case letters.
        if (att == BOLD_TAG) {
          changeCase(true);
        }
        // If any of the taggles of the scanned identifier were
        // adjacent to an underscore, that inhibits interpreting it
        // as a keyword.
        if (att != BOLD_TAG && att != IDENTIFIER_WITH_UNDERSCORES) {
          kw = Keywords::findKeyword(a68, CType::cString(sb, 0));
        } else {
          kw = nullptr;
        }
      }

      // Beyond this point it is irrelevant whether an identifier had
      // taggles adjacent to an underscore.
      if (att == IDENTIFIER_WITH_UNDERSCORES) {
        att = IDENTIFIER;
      }

      // a68j: a LITERAL of a format text (-fformats) is no keyword
      // either, or the insertion "to" would be TO_SYMBOL.
      if (kw == nullptr || att == ROW_CHAR_DENOTATION || att == LITERAL) {
        if (att == IDENTIFIER) {
          changeCase(false);
        }
        if (att != ROW_CHAR_DENOTATION && att != LITERAL) {
          int len = CType::strlen(sb, 0);
          while (len >= 1 && sb[len - 1] == '_') {
            trailing = "_";
            sb[len - 1] = NULL_CHAR;
            len--;
          }
        }
        c = Keywords::addToken(a68, CType::cString(sb, 0))->text;
      } else {
        if (kw->attribute == TO_SYMBOL) {
          // Merge GO and TO to GOTO.
          if (root != nullptr && root->is(GO_SYMBOL)) {
            root->attribute = GOTO_SYMBOL;
            root->info->symbol = Keywords::findKeyword(a68, "GOTO")->text;
            makeNode = false;
          } else {
            att = kw->attribute;
            c = kw->text;
          }
        } else {
          if (upper()) {
            if (att == STOP || att == BOLD_TAG) {
              att = kw->attribute;
            }
          } else {
            if (att == STOP || att == IDENTIFIER) {
              att = kw->attribute;
            }
          }
          c = kw->text;
          // a68j: -fformats. The mode FORMAT is the mode Gformat
          // of the module Genie_Formats.
          if (att == FORMAT_SYMBOL) {
            att = BOLD_TAG;
            c = Keywords::addToken(a68, "GFORMAT")->text;
          }
          // Handle pragments.
          if (att == STYLE_II_COMMENT_SYMBOL || att == STYLE_I_COMMENT_SYMBOL || att == BOLD_COMMENT_SYMBOL ||
              att == BOLD_COMMENT_BEGIN_SYMBOL || att == BRIEF_COMMENT_BEGIN_SYMBOL) {
            String nlpr = pragment(kw->attribute);
            if (commentLpr == nullptr || commentLpr.isEmpty()) {
              commentLpr = nlpr;
            } else {
              // Sic: "n\n" in the original.
              commentLpr = commentLpr << String("n\n") << nlpr;
            }
            commentLprt = att;
            commentLprl = startL;
            commentLprc = startC;
            makeNode = false;
          } else if (att == STYLE_I_PRAGMAT_SYMBOL || att == BOLD_PRAGMAT_SYMBOL ||
                     att == STYLE_I_PRAGMAT_BEGIN_SYMBOL) {
            String nlpr = pragment(kw->attribute);
            if (pragmatLpr == nullptr || pragmatLpr.isEmpty()) {
              pragmatLpr = nlpr;
            } else {
              pragmatLpr = pragmatLpr << String(" ") << nlpr;
            }
            pragmatLprt = att;
            pragmatLprl = startL;
            pragmatLprc = startC;
            if (!ps.stopScanner) {
              makeNode = false;
            }
          }
        }
      }

      // Add token to the tree.
      if (makeNode) {
        Node *q = new Node();
        a68.newNodes++;
        q->info = new NodeInfo();
        a68.newNodeInfos++;
        switch (att) {
          case ASSIGN_SYMBOL:
          case END_SYMBOL:
          case ESAC_SYMBOL:
          case OD_SYMBOL:
          case OF_SYMBOL:
          case QUOTE_SYMBOL:
          case FI_SYMBOL:
          case CLOSE_SYMBOL:
          case BUS_SYMBOL:
          case COLON_SYMBOL:
          case COMMA_SYMBOL:
          case SEMI_SYMBOL: q->genie = nullptr; break;
          default: {
            q->genie = new GInfo();
            a68.newGenieInfos++;
          } break;
        }
        q->status = Status::NULL_MASK;
        q->info->line = startL;
        q->info->charInLine = startC;
        q->info->priority = 0;
        q->info->procedureLevel = 0;
        q->attribute = att;
        q->info->symbol = c;
        q->previous = root;
        q->sub = q->next = nullptr;
        q->symbolTable = nullptr;
        q->type = nullptr;
        q->tag = nullptr;
        if (pragmatLpr != nullptr) {
          q->info->pragmat = pragmatLpr;
          q->info->pragmatType = pragmatLprt;
          q->info->pragmatLine = pragmatLprl;
          q->info->pragmatCharInLine = pragmatLprc;
          pragmatLpr = nullptr;
          pragmatLprt = STOP;
        }
        if (commentLpr != nullptr) {
          q->info->comment = commentLpr;
          q->info->commentType = commentLprt;
          q->info->commentLine = commentLprl;
          q->info->commentCharInLine = commentLprc;
          commentLpr = nullptr;
          commentLprt = STOP;
        }
        if (root != nullptr) {
          root->next = q;
        }
        if (a68.job.topNode == nullptr) {
          a68.job.topNode = q;
        }
        root = q;
        if (trailing != nullptr) {
          diag->warning(q, nullptr, "ignoring trailing character %qs in %e", trailing, Fmt::attr(att));
        }
      }

      // Redirection in tokenising formats. The scanner is a
      // recursive-descent type as to know when it scans a format text
      // and when not.
      if (inFormat && att == FORMAT_DELIMITER_SYMBOL) {
        return;
      } else if (!inFormat && att == FORMAT_DELIMITER_SYMBOL) {
        tokeniseSource(level + 1, true);
      } else if (inFormat && openNestedClause(att)) {
        Node *z = root->previous;
        if (z != nullptr && isOneOf(z, FORMAT_ITEM_N, FORMAT_ITEM_G, FORMAT_ITEM_H, FORMAT_ITEM_F)) {
          tokeniseSource(level, false);
        } else if (att == OPEN_SYMBOL) {
          root->attribute = FORMAT_OPEN_SYMBOL;
        } else if (opts.brackets && att == SUB_SYMBOL) {
          root->attribute = FORMAT_OPEN_SYMBOL;
        }
      } else if (!inFormat && level > 0 && openNestedClause(att)) {
        tokeniseSource(level + 1, false);
      } else if (!inFormat && level > 0 && closeNestedClause(att)) {
        return;
      } else if (inFormat && att == CLOSE_SYMBOL) {
        root->attribute = FORMAT_CLOSE_SYMBOL;
      } else if (opts.brackets && inFormat && att == BUS_SYMBOL) {
        root->attribute = FORMAT_CLOSE_SYMBOL;
      }
    }
  }
}

// a68j: -fformats. If the program uses formats (a format text, the mode
// FORMAT, or one of the procedures printf, putf, readf, getf and writef,
// as the rewrite tool decides), each access list that names Genie_Transput but not
// Genie_Formats gets ", Genie_Formats" after Genie_Transput, so that the
// format texts find the module and the back end calls its prelude. The
// new tokens have the position of Genie_Transput. -fgenie needs no such
// change: its access clause names both modules.
static const Set<String> FORMAT_PROCS = {"printf", "putf", "readf", "getf", "writef"};

void Scanner::accessGenieFormats() {
  bool usesFormats = false;
  for (Node *p = a68.job.topNode; p != nullptr && !usesFormats; p = p->next) {
    usesFormats = p->is(FORMAT_DELIMITER_SYMBOL) || (p->is(BOLD_TAG) && p->info->symbol.equals("GFORMAT")) ||
                  (p->is(IDENTIFIER) && FORMAT_PROCS.contains(p->info->symbol));
  }
  if (!usesFormats) {
    return;
  }
  for (Node *p = a68.job.topNode; p != nullptr; p = p->next) {
    if (!p->is(ACCESS_SYMBOL) && !p->is(ALT_ACCESS_SYMBOL)) {
      continue;
    }
    Node *transput = nullptr;
    bool formats = false;
    Node *q = p->next;
    while (q != nullptr) {
      if (q->is(PUBLIC_SYMBOL)) {
        q = q->next;
      }
      if (q == nullptr || !q->is(BOLD_TAG)) {
        break;
      }
      String m = q->info->symbol.replace("_", "");
      if (m.equals("GENIETRANSPUT")) {
        transput = q;
      } else if (m.equals("GENIEFORMATS")) {
        formats = true;
      }
      q = q->next;
      if (q == nullptr || !q->is(COMMA_SYMBOL)) {
        break;
      }
      q = q->next;
    }
    if (transput != nullptr && !formats) {
      Node *comma = insertToken(transput, COMMA_SYMBOL, Keywords::findKeyword(a68, ",")->text);
      // The module indicant in the spelling of Genie_Transput.
      String name = transput->info->symbol.replace("TRANSPUT", "FORMATS");
      insertToken(comma, BOLD_TAG, Keywords::addToken(a68, name)->text);
    }
  }
}

// a68j: a new token after P, at the position of P.
Node *Scanner::insertToken(Node *p, Attribute att, String symbol) {
  Node *q = new Node();
  a68.newNodes++;
  q->info = new NodeInfo();
  a68.newNodeInfos++;
  if (att != COMMA_SYMBOL) {
    q->genie = new GInfo();
    a68.newGenieInfos++;
  }
  q->status = Status::NULL_MASK;
  q->info->line = p->info->line;
  q->info->charInLine = p->info->charInLine;
  q->attribute = att;
  q->info->symbol = symbol;
  q->previous = p;
  q->next = p->next;
  if (p->next != nullptr) {
    p->next->previous = q;
  }
  p->next = q;
  return q;
}

// a68_lexical_analyser: tokenise the source file and build the initial
// syntax tree (a linear list of tokens starting at a68.job.topNode).
Scanner::Scanner::Result Scanner::lexicalAnalyser(String filename) {
  // Read the source file into lines.
  readSourceFile(filename);

  // Start tokenising.
  ps.stopScanner = false;
  Line *l = a68.job.topLine;
  cur.l = l;
  cur.t = l != nullptr ? l->string : String();
  cur.s = 0;
  root = nullptr;
  tokeniseSource(0, false);
  // a68j: -fformats.
  if (opts.formats && !opts.genie) {
    accessGenieFormats();
  }

  // Determine whether the actual file contents resulted in some token.
  bool emptyProgram = true;
  for (Node *p = a68.job.topNode; p != nullptr; p = p->next) {
    String fn = p->info->line->filename;
    if (!fn.equals("prelude") && !fn.equals("postlude")) {
      emptyProgram = false;
      break;
    }
  }

  // If the source is a prelude packet then remove the prelude and
  // postlude nodes from the token stream. These nodes are distinguished
  // by location.
  Node *p = a68.job.topNode;
  for (; p != nullptr; p = p->next) {
    if (!p->info->line->filename.equals("prelude")) {
      break;
    }
  }
  if (p != nullptr && p->is(MODULE_SYMBOL)) {
    p = a68.job.topNode;
    while (p != nullptr) {
      String fn = p->info->line->filename;
      if (fn.equals("prelude") || fn.equals("postlude")) {
        if (p->previous != nullptr) {
          p->previous->next = p->next;
        } else {
          a68.job.topNode = p->next;
        }
        if (p->next != nullptr) {
          p->next->previous = p->previous;
        }
      }
      p = p->next;
    }
  }

  ps.scanBuf.clear();
  ps.maxScanBufLength = 0;
  return Result{emptyProgram};
}

}  // namespace a68c
