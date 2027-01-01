// The dumps of the a68c compiler: the tokens and the syntax tree of a
// program, for comparisons.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Dump.h"

#include <cstdio>

#include "front/Diagnostics.h"
#include "front/Keywords.h"
#include "front/Scanner.h"

namespace a68c {

// The text S with a newline on the standard error output.
static void errorLine(const String &s) {
  std::fwrite(s.bytes(), 1, s.length(), stderr);
  std::fputc('\n', stderr);
}

// S in quotes, with escapes for the characters that are not printable.
static std::string escape(const String &s) {
  std::string sb = "\"";
  for (int i = 0; i < s.length(); i++) {
    jchar c = s.charAt(i);
    if (c == '\n') {
      sb += "\\n";
    } else if (c == '\t') {
      sb += "\\t";
    } else if (c == '\\') {
      sb += "\\\\";
    } else if (c == '"') {
      sb += "\\\"";
    } else if (c < 32 || c >= 127) {
      char buf[8];
      std::snprintf(buf, sizeof buf, "\\x%02x", c);
      sb += buf;
    } else {
      sb += static_cast<char>(c);
    }
  }
  return sb + '"';
}

int tokenDump(const List<String> &args) {
  A68 a68;
  String file;
  for (const String &arg : args) {
    if (arg.equals("-fstropping=upper")) {
      a68.options().stropping = Stropping::UPPER;
    } else if (arg.equals("-fstropping=supper")) {
      a68.options().stropping = Stropping::SUPPER;
    } else if (arg.equals("-std=algol68")) {
      a68.options().strict = true;
    } else if (arg.equals("-std=gnu68")) {
      a68.options().strict = false;
    } else if (arg.equals("-fbrackets")) {
      a68.options().brackets = true;
    } else if (arg.startsWith("-I")) {
      a68.includePaths.add(arg.substring(2));
    } else {
      file = arg;
    }
  }
  if (file == nullptr) {
    errorLine("usage: a68c --dump-tokens [-fstropping=upper|supper] [-std=algol68] [-Idir] file.a68");
    return 2;
  }
  // a68_post_options
  if (!a68.options().strict && a68.options().brackets) {
    errorLine("a68j: fatal error: '-fbrackets' can only be used with UPPER stroping");
    return 1;
  }
  Keywords::setUpTables(a68);
  try {
    Scanner(a68).lexicalAnalyser(file);
  } catch (const ScanError &e) {
    errorLine(e.diagnostic.toString());
    return 1;
  }
  std::string out;
  for (Node *p = a68.job.topNode; p != nullptr; p = p->next) {
    out += (p->info->line->filename + ":" + p->info->line->number + ":" + (p->info->charInLine + 1) + " "
            + name(p->attribute) + " ").str();
    if (p->info->symbol == nullptr) {
      out += "(null)";
    } else {
      out += escape(p->info->symbol);
    }
    if (p->info->pragmat != nullptr) {
      out += std::string(" pragmat=") + name(p->info->pragmatType) + ":" + escape(p->info->pragmat);
    }
    if (p->info->comment != nullptr) {
      out += std::string(" comment=") + name(p->info->commentType) + ":" + escape(p->info->comment);
    }
    out += '\n';
  }
  std::fwrite(out.data(), 1, out.size(), stdout);
  std::fflush(stdout);
  for (const Diagnostic &d : a68.diagnostics->messages()) {
    errorLine(d.toString());
  }
  return 0;
}

}  // namespace a68c
