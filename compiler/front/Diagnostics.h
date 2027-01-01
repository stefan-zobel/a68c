// C++ port of a68j's Diagnostics.java and Fmt.java, themselves ports of
// ga68's a68-diagnostics.cc and a68-pretty-print.h.
//
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <initializer_list>
#include <stdexcept>
#include <string>
#include <vector>

#include "front/Types.h"

namespace a68c {

// Format tokens for the %e directive in diagnostics.
//
// In C, a68_error (p, "... %e ...", &tok) receives the address of an
// a68_*_format_token.  Here, pass the object returned by one of the factory
// functions below; its text is inserted.
class Fmt {
 public:
  String str;

  // a68_attr_format_token
  static Fmt attr(Attribute a);
  // a68_construct_format_token (attribute)
  static Fmt construct(Attribute a);
  // a68_construct_format_token (node)
  static Fmt construct(const Node *p);
  // a68_symbol_format_token: the symbol as written in the source if it can
  // be recovered from the line, otherwise the normalised symbol text.
  static Fmt symbol(const Node *p);
  // a68_sort_format_token
  static Fmt sort(Attribute s);
  // a68_line_format_token
  static Fmt line(const Line *l, const Node *n);
  // a68_moid_format_token
  static Fmt moid(A68 &a68, Moid *m);
  // a68_opmoid_format_token
  static Fmt opmoid(A68 &a68, Moid *m);
};

// An argument of a message: a string, a number, a character or a format
// token.
struct Arg {
  std::string text;
  int value = 0;

  Arg(const std::string &s) : text(s) {}
  Arg(const char *s) : text(s) {}
  Arg(const String &s) : text(textOf(s)) {}
  Arg(int v) : text(std::to_string(v)), value(v) {}
  Arg(long long v) : text(std::to_string(v)), value(static_cast<int>(v)) {}
  Arg(jchar c) : text(1, static_cast<char>(c)), value(c) {}
  Arg(char c) : text(1, c), value(static_cast<jchar>(c)) {}
  Arg(const Fmt &f) : text(f.str.str()) {}
};

using Args = std::initializer_list<Arg>;

enum class Severity { ERROR, WARNING, FATAL, SCAN_ERROR, INFORM };

struct Diagnostic {
  Severity severity;
  Location location;
  String message;

  String toString() const;
};

// Thrown by Diagnostics::scanError and Diagnostics::fatal; the equivalent of
// the C exit.
struct ScanError : std::runtime_error {
  Diagnostic diagnostic;
  explicit ScanError(const Diagnostic &d) : std::runtime_error(d.toString().str()), diagnostic(d) {}
};

// Diagnostics collector.
//
// In C, errors and warnings are reported through GCC's diagnostic machinery
// and a scan error terminates the compiler with exit (FATAL_EXIT_CODE).
// Here diagnostics are collected in a list and a scan error or fatal error
// throws ScanError.
//
// Messages use GCC's format directives so that the strings can be copied
// literally from the C sources: %s %qs %d %i %u %c %e %< %> %%.  Quotes are
// rendered as in the C locale ('...').  For %e pass a Fmt token.
class Diagnostics {
 public:
  explicit Diagnostics(A68 &a68) : a68(a68) {}

  const std::vector<Diagnostic> &messages() const { return list; }

  // a68_scan_error: report and abort scanning.  V is an index into U's
  // text, -1 for NO_TEXT.
  template <typename... A>
  [[noreturn]] void scanError(const Line *u, int v, const String &txt, const A &...args) {
    scanErrorAt(u, v, format(txt, {Arg(args)...}));
  }
  // fatal_error (UNKNOWN_LOCATION, ...): report and abort.
  template <typename... A>
  [[noreturn]] void fatal(const String &txt, const A &...args) {
    fatalAt(nullptr, false, format(txt, {Arg(args)...}));
  }
  // a68_fatal: report at node P and abort.
  template <typename... A>
  [[noreturn]] void fatal(const Node *p, const String &txt, const A &...args) {
    fatalAt(p, true, format(txt, {Arg(args)...}));
  }
  // a68_error
  template <typename... A>
  void error(const Node *p, const String &txt, const A &...args) {
    errorAt(p, format(txt, {Arg(args)...}));
  }
  // a68_error_in_pragmat: error at offset OFF within the pragmat attached
  // to P.
  template <typename... A>
  void errorInPragmat(const Node *p, int off, const String &txt, const A &...args) {
    errorInPragmatAt(p, off, format(txt, {Arg(args)...}));
  }
  // a68_warning.  OPT Warn::NONE (or null) means the warning is always
  // enabled (option 0 in C).  Returns whether the warning was emitted.
  template <typename... A>
  bool warning(const Node *p, Warn opt, const String &txt, const A &...args) {
    return warningAt(p, opt, format(txt, {Arg(args)...}));
  }
  template <typename... A>
  bool warning(const Node *p, std::nullptr_t, const String &txt, const A &...args) {
    return warningAt(p, Warn::NONE, format(txt, {Arg(args)...}));
  }
  // a68_inform
  template <typename... A>
  void inform(const Node *p, const String &txt, const A &...args) {
    informAt(p, format(txt, {Arg(args)...}));
  }

  // Render a GCC-style format string (C locale quoting).
  static String format(const String &fmt, Args args = {});

 private:
  A68 &a68;
  std::vector<Diagnostic> list;

  const Diagnostic &record(Severity sev, const Location &loc, const String &msg);
  [[noreturn]] void scanErrorAt(const Line *u, int v, const String &msg);
  [[noreturn]] void fatalAt(const Node *p, bool atNode, const String &msg);
  void errorAt(const Node *p, const String &msg);
  void errorInPragmatAt(const Node *p, int off, const String &msg);
  bool warningAt(const Node *p, Warn opt, const String &msg);
  void informAt(const Node *p, const String &msg);
};

}  // namespace a68c
