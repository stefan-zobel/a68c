// C++ port of a68j's Diagnostics.java, Fmt.java and Location.java,
// themselves ports of ga68's a68-diagnostics.cc and a68-pretty-print.h.
//
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/Diagnostics.h"

#include "front/MoidsToString.h"
#include "front/Parser.h"

namespace a68c {

A68::A68() : diagnostics(new Diagnostics(*this)) {
  // a68-lang.cc: the TRANSPUT module lives in libga68.
  moduleFiles.put("TRANSPUT", "ga68");
}

A68::~A68() = default;

Location Location::of(const Line *l, int pos) {
  if (l == nullptr) {
    return UNKNOWN();
  }
  if (l->maps == nullptr) {
    return Location{l->filename, l->number, std::max(pos, 0) + 1, false};
  }
  long long loc = l->maps->positionForLocAndOffset(l->location, std::max(pos, 0) + 1LL);
  LineMaps::Expanded e = l->maps->expand(loc);
  if (!e.valid) {
    return UNKNOWN();
  }
  return Location{String(e.file), static_cast<int>(e.line), static_cast<int>(e.column), false};
}

Location Location::of(const Node *p) {
  if (p == nullptr || p->info == nullptr || p->info->line == nullptr) {
    return UNKNOWN();
  }
  return of(p->info->line, p->info->charInLine);
}

String Diagnostic::toString() const {
  const char *kind;
  switch (severity) {
    case Severity::WARNING: kind = "warning"; break;
    case Severity::INFORM: kind = "note"; break;
    case Severity::FATAL: kind = "fatal error"; break;
    default: kind = "error"; break;
  }
  String where = location.unknown ? String("a68j") : location.toString();
  return where << ": " << kind << ": " << message;
}

const Diagnostic &Diagnostics::record(Severity sev, const Location &loc, const String &msg) {
  if (sev == Severity::WARNING) {
    a68.job.warningCount++;
  } else if (sev != Severity::INFORM) {
    a68.job.errorCount++;
  }
  list.push_back(Diagnostic{sev, loc, msg});
  return list.back();
}

void Diagnostics::scanErrorAt(const Line *u, int v, const String &msg) {
  Location loc = u == nullptr ? Location::UNKNOWN() : Location::of(u, v < 0 ? 0 : v);
  throw ScanError(record(Severity::SCAN_ERROR, loc, msg));
}

void Diagnostics::fatalAt(const Node *p, bool atNode, const String &msg) {
  throw ScanError(record(Severity::FATAL, atNode ? Location::of(p) : Location::UNKNOWN(), msg));
}

void Diagnostics::errorAt(const Node *p, const String &msg) {
  record(Severity::ERROR, Location::of(p), msg);
}

void Diagnostics::errorInPragmatAt(const Node *p, int off, const String &msg) {
  Location loc = Location::of(p->info->pragmatLine, p->info->pragmatCharInLine + off);
  record(Severity::ERROR, loc, msg);
  inform(p, "pragmat applies to this construct");
}

bool Diagnostics::warningAt(const Node *p, Warn opt, const String &text) {
  if (opt != Warn::NONE && !a68.options().warns(opt)) {
    a68.job.warningCount++;  // diagnostic() counts before GCC filters
    return false;
  }
  // GCC does not report warnings located in system headers; the prelude and
  // postlude are entered as system headers (append_environ).
  if (p != nullptr && p->info != nullptr && p->info->line != nullptr && p->info->line->maps != nullptr &&
      p->info->line->maps->inSystemHeader(p->info->line->location)) {
    a68.job.warningCount++;  // diagnostic() counts before GCC filters
    return false;
  }
  // GCC appends the option that controls the warning
  // (-fdiagnostics-show-option).
  String msg = opt != Warn::NONE ? text << " [" << option(opt) << "]" : text;
  record(Severity::WARNING, Location::of(p), msg);
  return true;
}

void Diagnostics::informAt(const Node *p, const String &msg) {
  record(Severity::INFORM, Location::of(p), msg);
}

String Diagnostics::format(const String &fmtIn, Args args) {
  std::string sb;
  const Arg *arg = args.begin();
  std::string fmt = fmtIn.str();
  for (size_t i = 0; i < fmt.size(); i++) {
    char c = fmt[i];
    if (c != '%') {
      sb += c;
      continue;
    }
    i++;
    if (i >= fmt.size()) {
      throw std::invalid_argument("bad format: " + fmt);
    }
    char d = fmt[i];
    bool quoted = false;
    if (d == 'q') {
      quoted = true;
      d = fmt[++i];
    }
    // Length modifiers such as %ld, %lu.
    while (d == 'l' || d == 'h' || d == 'z') {
      d = fmt[++i];
    }
    std::string piece;
    switch (d) {
      case '%': piece = "%"; break;
      case '<':
      case '>': piece = "'"; break;
      case 's':
      case 'e':
      case 'd':
      case 'i':
      case 'u': piece = (arg++)->text; break;
      case 'c': piece = std::string(1, static_cast<char>((arg++)->value)); break;
      default: throw std::invalid_argument(std::string("unsupported directive %") + d + " in: " + fmt);
    }
    if (quoted) {
      sb += '\'';
      sb += piece;
      sb += '\'';
    } else {
      sb += piece;
    }
  }
  return String(sb);
}

Fmt Fmt::attr(Attribute a) {
  return Fmt{String(description(a))};
}

Fmt Fmt::construct(Attribute a) {
  return Fmt{String(description(a))};
}

Fmt Fmt::construct(const Node *p) {
  return construct(p->attribute);
}

Fmt Fmt::symbol(const Node *p) {
  String txt = p->info == nullptr ? String() : p->info->symbol;
  if (txt == nullptr) {
    return Fmt{"symbol"};
  }
  const Line *line = p->info->line;
  int pos = p->info->charInLine;
  if (line == nullptr || pos < 0) {
    return Fmt{txt};
  }
  int size = txt.length();
  if (txt.isEmpty() || txt.charAt(0) != line->at(pos) || line->lengthFrom(pos) < size) {
    return Fmt{txt};
  }
  std::string m;
  int t = 0;
  int sym = pos;
  int n = 0;
  while (n < size) {
    jchar sc = line->at(sym);
    // Sic: in C, m_str[n] is written only if printable, but n advances only
    // when the character matches; the net effect is collecting the matching
    // printable characters.
    if (CType::toLower(txt.charAt(t)) == CType::toLower(sc)) {
      if (CType::isPrint(sc)) {
        m += static_cast<char>(sc);
      } else {
        m += '\0';
      }
      t++;
      n++;
    }
    sym++;
  }
  return Fmt{String(m)};
}

Fmt Fmt::sort(Attribute s) {
  switch (s) {
    case Attribute::NO_SORT: return Fmt{"this"};
    case Attribute::SOFT: return Fmt{"a soft"};
    case Attribute::WEAK: return Fmt{"a weak"};
    case Attribute::MEEK: return Fmt{"a meek"};
    case Attribute::FIRM: return Fmt{"a firm"};
    case Attribute::STRONG: return Fmt{"a strong"};
    default: throw std::logic_error("unreachable");
  }
}

Fmt Fmt::line(const Line *l, const Node *n) {
  if (l->filename.equals("prelude") || l->filename.equals("postlude")) {
    return Fmt{"in standard environment"};
  } else if (n != nullptr && n->info != nullptr && n->info->line != nullptr &&
             l->number == n->info->line->number) {
    return Fmt{"in this line"};
  } else {
    return Fmt{String("in line ") << l->number};
  }
}

Fmt Fmt::moid(A68 &a68, Moid *m) {
  return Fmt{MoidsToString::moidToString(a68, m, Parser::MOID_ERROR_WIDTH, nullptr)};
}

Fmt Fmt::opmoid(A68 &a68, Moid *m) {
  if (m == nullptr || m == a68.modes.ERROR) {
    m = a68.modes.UNDEFINED;
  }
  String str;
  if (m == a68.modes.VOID) {
    str = a68.options().stropping == Stropping::UPPER ? "UNION (VOID, ..)" : "union (void, ..)";
  } else if (m->attribute == Attribute::SERIES_MODE) {
    if (m->pack != nullptr && m->pack->next == nullptr) {
      str = MoidsToString::moidToString(a68, m->pack->type, Parser::MOID_ERROR_WIDTH, nullptr);
    } else {
      str = MoidsToString::moidToString(a68, m, Parser::MOID_ERROR_WIDTH, nullptr);
    }
  } else {
    str = MoidsToString::moidToString(a68, m, Parser::MOID_ERROR_WIDTH, nullptr);
  }
  return Fmt{str};
}

}  // namespace a68c
