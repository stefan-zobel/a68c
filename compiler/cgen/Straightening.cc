// a68c C backend: structures and rows of rows as items of the transput.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/Straightening.h"

#include "front/All.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

Straightening::Straightening(CGen *g) : g(g) {}

// Whether the item U can be one whose parts are items. It may be a clause,
// as in print ((b | point | 0)); then the program finds out when it
// runs.
bool Straightening::expect(Node *u) {
  List<Node *> found = g->facts->spreads(u);
  expected.addAll(found);
  return !found.isEmpty();
}

// The item V, for which expect holds, for a new row of items.
String Straightening::own(String v) {
  return g->temp(JType::UNION, String("a68_own_item(mut, ") << v << String(")"));
}

// The row, of mode M, of the ITEMS and the parts of those that are straightened.
String Straightening::join(const List<String> &items, Moid *m, Node *at) {
  return g->temp(JType::ROW, String("a68_join_items(mut, &")
                                 << g->elements(m, at) << String(", ") << items.size()
                                 << String(", (a68_obj *[]){") << a68c::join(", ", items) << String("})"));
}

// The parts of the item P, a UNITING for which Facts::isSpread holds.
String Straightening::item(Node *p) {
  if (!expected.contains(p)) {
    throw Unsupported(p, "straightening of a value that is no item");
  }
  Moid *union_ = JType::base(p->type);
  Moid *m = JType::base(p->sub->type);
  String v = g->unit(p->sub);
  String f = functions.at(union_).get(m);
  if (f == nullptr) {
    f = String("straighten_") << count++;
    functions.get(union_).put(m, f);
    StringBuilder b;
    if (m->attribute == Attribute::REF_SYMBOL) {
      name(b, "v", JType::base(m->sub), union_, p, "  ");
    } else {
      value(b, "v", m, union_, p, "  ");
    }
    g->define(f, String("int64_t ")
                     << f
                     << String("(a68_mut *mut, a68_obj *items, a68_obj *v, const char *file, int line) {\n")
                     << String("  int64_t n = 0;\n") << b << String("  return n;\n}\n"));
  }
  String n = g->int64(f << String("(mut, 0, ") << v << String(", ") << g->where(p) << String(")"));
  String r = g->temp(JType::ROW, String("a68_make_row(mut, &a68_pointers, 1, (const int64_t[]){1, ")
                                     << n << String("})"));
  g->line(f << String("(mut, ") << r << String(", ") << v << String(", ") << g->where(p) << String(");"));
  String item = g->temp(JType::UNION, "a68_new(mut, &a68_parts)");
  // Nothing was allocated since the object: no write barrier.
  g->line(item << String("->s[0].p = ") << r << String(";"));
  return item;
}

// Add the parts of the value V of mode M.
void Straightening::value(StringBuilder &b, String v, Moid *m, Moid *union_, Node *at, String in) {
  m = JType::base(m);
  JType t = g->type(m, at);
  if (g->facts->isMember(m, union_)) {
    String copy;
    switch (t) {
      case STRUCT: copy = String("a68_copy_struct(mut, ") << v << String(")"); break;
      case ROW:
        copy = String("a68_copy_row(mut, ") << v << String(", &") << g->elements(m, at) << String(")");
        break;
      case UNION: copy = String("a68_copy_union(mut, ") << v << String(")"); break;
      default: copy = v; break;
    }
    leaf(b, m, copy, at, in);
  } else if (m->attribute == Attribute::REF_SYMBOL) {
    name(b, v, JType::base(m->sub), union_, at, in);
  } else if (m->attribute == Attribute::STRUCT_SYMBOL) {
    int i = 0;
    for (Pack *f = m->pack; f != nullptr; f = f->next, i++) {
      JType ft = g->type(f->type, at);
      String x = v << String("->s[") << i << String("].") << CGen::member(ft);
      value(b, ft == JType::STRUCT ? String("((a68_obj *)") << x << String(")") : x, f->type, union_, at, in);
    }
  } else {
    Moid *e = g->rows->elementMode(m);
    JType et = g->type(e, at);
    String i = loop(b, v, in);
    String x = g->name();
    b.append(in)
        .append("  ")
        .append(CGen::declarator(et, x))
        .append(" = ")
        .append(Rows::elementPlace(v, i, et))
        .append(";\n");
    value(b, x, e, union_, at, in << String("  "));
    b.append(in).append("}\n");
  }
}

// Add the names of the parts of what the name V refers to, a value of mode M.
void Straightening::name(StringBuilder &b, String v, Moid *m, Moid *union_, Node *at, String in) {
  Moid *member = g->facts->nameMember(m, union_);
  if (member != nullptr) {
    leaf(b, member, v, at, in);
    return;
  }
  // The expression V can make a new name: it is evaluated once.
  String x = g->name();
  if (m->attribute == Attribute::STRUCT_SYMBOL) {
    b.append(in).append("a68_obj *").append(x).append(" = a68_check(").append(v).append(", file, line);\n");
    int i = 0;
    for (Pack *f = m->pack; f != nullptr; f = f->next, i++) {
      name(b,
           g->type(f->type, at) == JType::STRUCT
               ? x << String("->s[") << i << String("].p")
               : String("a68_field(mut, ") << x << String(", ") << i << String(")"),
           JType::base(f->type), union_, at, in);
    }
    return;
  }
  b.append(in)
      .append("a68_obj *")
      .append(x)
      .append(" = *(a68_obj **)a68_at(")
      .append(v)
      .append(", file, line);\n");
  Moid *e = g->rows->elementMode(m);
  String i = loop(b, x, in);
  name(b,
       g->type(e, at) == JType::STRUCT
           ? Rows::elementPlace(x, i, JType::STRUCT)
           : String("a68_elem_ref(mut, ") << x << String(", ") << i << String(")"),
       e, union_, at, in << String("  "));
  b.append(in).append("}\n");
}

// Begin a loop over the elements of the row V; yields the index of the element.
String Straightening::loop(StringBuilder &b, String v, String in) {
  String k = g->name();
  String i = g->name();
  b.append(in)
      .append("for (int64_t ")
      .append(k)
      .append(" = 0; ")
      .append(k)
      .append(" < a68_elems(")
      .append(v)
      .append("); ")
      .append(k)
      .append("++) {\n");
  b.append(in)
      .append("  int64_t ")
      .append(i)
      .append(" = a68_nth_index(")
      .append(v)
      .append(", ")
      .append(k)
      .append(");\n");
  return i;
}

// Add the item V of mode M, a member of the union; it is only evaluated when there is a row of items.
void Straightening::leaf(StringBuilder &b, Moid *m, String v, Node *at, String in) {
  JType t = g->type(m, at);
  b.append(in).append("if (items) {\n");
  String u = g->name();
  if (t == JType::UNION) {
    b.append(in).append("  a68_obj *").append(u).append(" = ").append(v).append(";\n");
  } else {
    String x = g->name();
    b.append(in).append("  ").append(CGen::declarator(t, x)).append(" = ").append(v).append(";\n");
    b.append(in)
        .append("  a68_obj *")
        .append(u)
        .append(" = a68_new(mut, &")
        .append(g->united(m, at))
        .append(");\n");
    // Nothing was allocated since the object: no write barrier.
    b.append(in)
        .append("  ")
        .append(u)
        .append("->s[0].")
        .append(CGen::member(t))
        .append(" = ")
        .append(x)
        .append(";\n");
  }
  b.append(in).append("  a68_elem_store(mut, items, n, ").append(u).append(");\n");
  b.append(in).append("}\n").append(in).append("n++;\n");
}

}  // namespace a68c
