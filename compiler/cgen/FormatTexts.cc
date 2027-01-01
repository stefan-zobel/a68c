// a68c C backend: format texts (-fformats).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/FormatTexts.h"

#include "front/All.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

FormatTexts::FormatTexts(CGen *g) : g(g) {}

// The FORMAT_TEXT P.
String FormatTexts::formatText(Node *p) {
  Facts::FormatParts *parts = g->facts->formatParts(p);
  Tag *gfmt = Facts::formatProcedure(p, parts);
  if (gfmt == nullptr) {
    throw Unsupported(p, "format text without access to Genie_Formats");
  }
  StringBuilder args = StringBuilder("(mut, ").append(g->rows->string(parts->text()));
  if (parts->isDynamic()) {
    args.append(", ").append(procedure(parts->ints(), g->a68.modes.INT, p));
    args.append(", ").append(procedure(parts->formats(), g->a68.modes.FORMAT, p));
  }
  return g->temp(g->type(g->a68.modes.FORMAT, p), g->modules->function(gfmt, p) << args << String(")"));
}

// The procedure that yields the value, of mode M, of the part with a given index from 1.
String FormatTexts::procedure(const List<Node *> &parts, Moid *m, Node *at) {
  if (parts.isEmpty()) {
    return "0";  // never called
  }
  StringBuilder cases;
  Routine *in = nullptr;
  for (int i = 0; i < parts.size(); i++) {
    Routine *r = g->routineFor(parts.get(i));
    in = r->parent;
    cases.append("  case ")
        .append(i + 1)
        .append(": return ")
        .append(CGen::function(r))
        .append("(mut, env);\n");
  }
  String name = String("format_parts_") << count++;
  g->define(name, CGen::declarator(g->type(m, at), name)
                      << String("(a68_mut *mut, a68_obj *env, int32_t i) {\n") << String("  switch (i) {\n")
                      << cases << String("  }\n  return 0;\n}\n"));
  return g->temp(JType::PROC, String("a68_proc(mut, (void *)")
                                  << name << String(", ") << g->frame(in) << String(")"));
}

// The value of the function R of a dynamic part. A parameter of g that is
// a clause yielding a row, as in g(c | 6 | 7), is its only element.
String FormatTexts::part(Routine *r) {
  Moid *m = Gen::mode(r->node);
  String v = g->unit(r->node);
  if (r->want == g->a68.modes.INT && m->attribute == Attribute::ROW_SYMBOL) {
    return g->temp(JType::INT, String("a68_single_int(")
                                   << v << String(", ") << g->where(r->node) << String(")"));
  }
  return g->adjust(v, m, r->want, r->node);
}

}  // namespace a68c
