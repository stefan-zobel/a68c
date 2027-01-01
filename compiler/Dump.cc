// The dumps of the a68c compiler: the tokens and the syntax tree of a
// program, for comparisons.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Dump.h"

#include <cstdio>

#include "front/All.h"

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
    out += (p->info->line->filename << ":" << p->info->line->number << ":" << (p->info->charInLine + 1) << " "
                                    << name(p->attribute) << " ")
               .str();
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

static void printDiagnostics(A68 &a68) {
  for (const Diagnostic &d : a68.diagnostics->messages()) {
    errorLine(d.toString());
  }
}

static void indent(std::string &f, int depth) {
  for (int i = 0; i < depth; i++) {
    f += "  ";
  }
}

// The syntax tree below P.
static void dump(std::string &f, Node *p, int depth) {
  for (; p != nullptr; p = p->next) {
    indent(f, depth);
    f += name(p->attribute);
    if (p->info != nullptr) {
      f += ' ';
      f += p->info->symbol == nullptr ? std::string("(null)") : escape(p->info->symbol);
      if (p->info->line != nullptr && p->info->charInLine >= 0) {
        f += (String(" ") << p->info->line->filename << ":" << p->info->line->number << ":"
                          << (p->info->charInLine + 1))
                 .str();
      }
      if (p->info->priority != 0) {
        f += " prio=" + std::to_string(p->info->priority);
      }
    }
    if (p->annotation != Attribute::STOP) {
      f += std::string(" annotation=") + name(p->annotation);
    }
    f += '\n';
    dump(f, p->sub, depth + 1);
  }
}

static void moidRef(std::string &f, const char *what, Moid *m) {
  if (m != nullptr) {
    f += std::string(" ") + what + "=#" + std::to_string(m->number);
  }
}

static const char *b(bool x) {
  return x ? "1" : "0";
}

// The tree below P after the semantic analysis.
static void dumpSemanticTree(std::string &f, Node *p, int depth, List<Tag *> &tags) {
  for (; p != nullptr; p = p->next) {
    indent(f, depth);
    f += name(p->attribute);
    if (p->info != nullptr) {
      f += ' ';
      f += p->info->symbol == nullptr ? std::string("(null)") : escape(p->info->symbol);
      if (p->info->line != nullptr && p->info->charInLine >= 0) {
        f += (String(" ") << p->info->line->filename << ":" << p->info->line->number << ":"
                          << (p->info->charInLine + 1))
                 .str();
      }
      if (p->info->priority != 0) {
        f += " prio=" + std::to_string(p->info->priority);
      }
      f += " plev=" + std::to_string(p->info->procedureLevel);
    }
    if (p->annotation != Attribute::STOP) {
      f += std::string(" annotation=") + name(p->annotation);
    }
    moidRef(f, "moid", p->type);
    if (p->tag != nullptr) {
      f += " tax=#" + std::to_string(p->tag->number);
      if (!tags.contains(p->tag)) {
        tags.add(p->tag);
      }
    }
    if (p->symbolTable != nullptr) {
      f += " table=" + std::to_string(p->symbolTable->num) + "/" + std::to_string(p->symbolTable->level);
    }
    if (p->nonLocal != nullptr) {
      f += " nonlocal=" + std::to_string(p->nonLocal->num);
    }
    if (p->status != 0) {
      f += " status=0x" + Integer::toHexString(p->status).str();
    }
    if (p->dynamicStackAllocs) {
      f += " dsa";
    }
    if (p->publicized) {
      f += " public";
    }
    f += '\n';
    dumpSemanticTree(f, p->sub, depth + 1, tags);
  }
}

// The tree, the modes and the tags after the semantic analysis.
static void dumpSemantic(A68 &a68, std::string &f) {
  List<Tag *> tags;
  dumpSemanticTree(f, a68.job.topNode, 0, tags);
  f += "MODES\n";
  for (Moid *m = a68.job.topMoid; m != nullptr; m = m->next) {
    f += "#" + std::to_string(m->number) + " " + name(m->attribute) + " dim=" + std::to_string(m->dim);
    moidRef(f, "sub", m->sub);
    moidRef(f, "eq", m->equivalentMode);
    moidRef(f, "slice", m->slice);
    moidRef(f, "deflexed", m->deflexedMode);
    moidRef(f, "name", m->name);
    moidRef(f, "multiple", m->multipleMode);
    moidRef(f, "rowed", m->rowed);
    moidRef(f, "trim", m->trim);
    f += std::string(" flags=") + b(m->hasRows) + b(m->hasRefs) + b(m->use) + b(m->portable) + b(m->derivate);
    f += " pack=(";
    for (Pack *z = m->pack; z != nullptr; z = z->next) {
      f += std::string(z == m->pack ? "" : " ") + "#" +
           std::to_string(z->type != nullptr ? z->type->number : -1);
      // Only field names.
      if (z->text != nullptr && m->attribute == Attribute::STRUCT_SYMBOL) {
        f += ":" + escape(z->text);
      }
    }
    f += ") ";
    f += escape(MoidsToString::moidToString(a68, m, 1000, nullptr));
    f += '\n';
  }
  f += "TAGS\n";
  for (Tag *t : tags) {
    f += "#" + std::to_string(t->number);
    moidRef(f, "moid", t->type);
    f += " prio=" + std::to_string(t->priority) + " heap=" + name(t->heap) +
         " scope=" + std::to_string(t->scope) + " youngest=" + std::to_string(t->youngestEnviron) +
         " status=0x" + Integer::toHexString(t->status).str();
    f += std::string(" flags=") + b(t->scopeAssigned) + b(t->use) + b(t->inProc) + b(t->nestProc) +
         b(t->locAssigned) + b(t->portable) + b(t->variable) + b(t->ascribedRoutineText) + b(t->isRecursive) +
         b(t->publicized);
    if (t->node != nullptr) {
      f += " node=" + std::to_string(t->node->number);
    }
    if (t->unit != nullptr) {
      f += " unit=" + std::to_string(t->unit->number);
    }
    if (t->symbolTable != nullptr) {
      f += " table=" + std::to_string(t->symbolTable->num);
    }
    if (t->value != nullptr) {
      f += " value=" + escape(t->value);
    }
    if (t->externSymbol != nullptr) {
      f += " extern=" + escape(t->externSymbol);
    }
    f += '\n';
  }
}

int syntaxDump(const List<String> &args, bool semantic) {
  A68 a68;
  String file;
  List<String> libDirs;
  List<String> warningOptions;
  for (const String &arg : args) {
    if (arg.startsWith("-W")) {
      warningOptions.add(arg);
    } else if (arg.equals("-fstropping=upper")) {
      a68.options().stropping = Stropping::UPPER;
    } else if (arg.equals("-fstropping=supper")) {
      a68.options().stropping = Stropping::SUPPER;
    } else if (arg.equals("-std=algol68")) {
      a68.options().strict = true;
    } else if (arg.equals("-std=gnu68")) {
      a68.options().strict = false;
    } else if (arg.equals("-fbrackets")) {
      a68.options().brackets = true;
    } else if (arg.equals("-fbuilding-libga68")) {
      a68.options().buildingLibga68 = true;
    } else if (arg.startsWith("-I")) {
      a68.includePaths.add(arg.substring(2));
    } else if (arg.startsWith("-L")) {
      libDirs.add(arg.substring(2));
    } else {
      file = arg;
    }
  }
  String warningError = WarningOptions::apply(a68.options(), warningOptions);
  if (warningError != nullptr) {
    errorLine(String("a68j: error: ") << warningError);
    return 1;
  }
  // The gcc spec passes %{I*} %{L*} to a681: all -I directories, then all -L.
  a68.importPaths.addAll(a68.includePaths);
  a68.importPaths.addAll(libDirs);
  if (file == nullptr) {
    errorLine("usage: a68c --dump-syntax [options] file.a68");
    return 2;
  }
  if (!a68.options().strict && a68.options().brackets) {
    errorLine("a68j: fatal error: '-fbrackets' can only be used with UPPER stroping");
    return 1;
  }
  bool reached;
  try {
    if (semantic) {
      ParserDriver::parse(a68, file);
      reached = a68.job.errorCount == 0;
    } else {
      reached = ParserDriver::parseSyntax(a68, file);
    }
  } catch (const ScanError &) {
    printDiagnostics(a68);
    return 1;
  } catch (const UnsupportedOperation &e) {
    printDiagnostics(a68);
    errorLine(String("a68j: ") << e.what());
    return 3;
  }
  printDiagnostics(a68);
  if (reached) {
    std::string out;
    if (semantic) {
      dumpSemantic(a68, out);
    } else {
      dump(out, a68.job.topNode, 0);
    }
    std::fwrite(out.data(), 1, out.size(), stdout);
    std::fflush(stdout);
  }
  return reached && a68.job.errorCount == 0 ? 0 : 1;
}

}  // namespace a68c
