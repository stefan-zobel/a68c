// a68c C backend: rows and strings.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/Rows.h"

#include "front/All.h"
#include "support/Utf8.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

Rows::Rows(CGen *g) : g(g) {}

// ------------------------------------------------------------------
// Modes.
// ------------------------------------------------------------------

// The row mode M without FLEX; null for STRING.
Moid *Rows::rigid(Moid *m) {
  m = JType::base(m);
  if (m == g->a68.modes.STRING) {
    return nullptr;
  }
  return m->attribute == Attribute::FLEX_SYMBOL ? JType::base(m->sub) : m;
}

int Rows::dims(Moid *m) {
  Moid *r = rigid(m);
  return r == nullptr ? 1 : r->dim;
}

Moid *Rows::elementMode(Moid *m) {
  Moid *r = rigid(m);
  return r == nullptr ? g->a68.modes.CHAR : JType::base(r->sub);
}

bool Rows::isFlexible(Moid *m) {
  m = JType::base(m);
  return m == g->a68.modes.STRING || m->attribute == Attribute::FLEX_SYMBOL;
}

// ------------------------------------------------------------------
// Generators.
// ------------------------------------------------------------------

// Elaborate the bounds in DECLARER (null for none) for a value of mode
// M: pairs of C values in the order in which initial takes them.
List<List<String>> Rows::bounds(Node *declarer, Moid *m, Node *at) {
  if (declarer == nullptr || !JType::base(m)->hasRows) {
    return {};
  }
  const List<BoundPair *> *nodes = g->facts->declarerBounds(declarer, m);
  if (nodes == nullptr) {
    throw Unsupported(at, "bounds of this declarer");
  }
  List<List<String>> out;
  Map<BoundPair *, List<String>> known;
  for (BoundPair *b : *nodes) {
    // A declarer that several fields share is elaborated once.
    List<String> pair = known.get(b);
    if (pair == nullptr) {
      String lower = b->lower == nullptr ? String("1") : g->unit(b->lower);
      String upper = b->upper == nullptr ? String("0") : g->unit(b->upper);
      pair = List<String>{lower, upper};
      known.put(b, pair);
    }
    out.add(pair);
  }
  return out;
}

// Check that the row V has the BOUNDS of a declarer.
void Rows::checkBounds(String v, const List<List<String>> &bounds, Node *at) {
  List<String> pairs;
  for (List<String> b : bounds) {
    pairs.add(b[0] << String(", ") << b[1]);
  }
  g->line(String("a68_check_bounds(") << v << String(", (const int64_t[]){") << a68c::join(", ", pairs)
                                      << String("}, ") << g->where(at) << String(");"));
}

static const List<String> EMPTY = {"1", "0"};

// The initial value of a location of mode M whose rows have BOUNDS, or are empty when there are no more.
String Rows::initial(Moid *m, Iterator<List<String>> bounds, Node *at) {
  JType t = g->type(m, at);
  if (t == JType::ROW) {
    List<String> pairs;
    for (int k = 0; k < dims(m); k++) {
      List<String> b = bounds.hasNext() ? bounds.next() : EMPTY;
      pairs.add(b[0] << String(", ") << b[1]);
    }
    String r = g->temp(t, String("a68_make_row(mut, &")
                              << g->elements(m, at) << String(", ") << dims(m)
                              << String(", (const int64_t[]){") << a68c::join(", ", pairs) << String("})"));
    Moid *e = elementMode(m);
    if (CGen::isPart(g->type(e, at))) {
      String i = g->name();
      g->open(String("for (int64_t ") << i << String(" = 0; ") << i << String(" < a68_elems(") << r
                                      << String("); ") << i << String("++) {"));
      String v = initial(e, bounds, at);
      g->line(String("a68_elem_store(mut, ") << r << String(", ") << i << String(", ") << v << String(");"));
      g->close("}");
    }
    return r;
  }
  if (t == JType::UNION && JType::base(m)->hasRows) {
    return g->temp(t, "a68_new(mut, &a68_no_value)");
  }
  if (!JType::base(m)->hasRows && (t == JType::STRUCT || t == JType::UNION)) {
    return g->zero(m, at);
  }
  if (t != JType::STRUCT) {
    return g->skip(m, at);
  }
  String s = g->skip(m, at);
  int i = 0;
  for (Pack *f = JType::base(m)->pack; f != nullptr; f = f->next, i++) {
    if (CGen::isPart(g->type(f->type, at))) {
      String v = initial(f->type, bounds, at);
      g->line(String("a68_store(mut, ")
              << s << String(", &") << s << String("->s[") << i << String("], ") << v << String(");"));
    }
  }
  return s;
}

// The row of the variable T with values of mode M, the bounds B and ROOM
// for its elements on the stack (see StackRows). If its first
// value SOURCE is a display, the values of the units become the
// elements; returns whether the variable has its first value.
bool Rows::onStack(Tag *t, Moid *m, const List<String> &b, int room, Node *source, Node *at) {
  Moid *e = elementMode(m);
  JType et = g->type(e, at);
  List<String> values = nullptr;
  if (source != nullptr && Facts::isFresh(source) && isDisplay(source)) {
    values = {};
    List<Node *> units;
    Facts::arguments(collateral(source)->sub, units);
    for (Node *u : units) {
      values.add(g->adjust(g->unit(u), Gen::mode(u), e, u));
    }
    g->line(String("a68_check_count(") << b[0] << String(", ") << b[1] << String(", ") << values.size()
                                       << String(", ") << g->where(at) << String(");"));
  }
  int size = g->stackRows->size(m);
  String place = g->name();
  g->line(String("_Alignas(16) char ")
          << place << String("[A68_ROW_PLACE(") << room << String(", ") << size << String(")];"));
  g->store(t,
           String("a68_row_at(mut, ")
               << place << String(", ") << room << String(", &") << g->elements(m, at) << String(", ") << size
               << String(", ") << b[0] << String(", ") << b[1] << String(")"),
           at);
  if (g->stackRows->isFixed(t, b)) {
    fixed.put(t, new Fixed{g->name(), b[0], b[1]});
    g->line(String("char *const ") << fixed.get(t)->first << String(" = A68_ROW_FIRST(") << place
                                   << String(");"));
  }
  if (values == nullptr) {
    return source == nullptr && (at->next == nullptr || at->next->attribute != Attribute::ASSIGN_SYMBOL);
  }
  for (int i = 0; i < values.size(); i++) {
    g->line(elementPlace(g->variable(t), valueOf(i), et) << String(" = ") << values.get(i) << String(";"));
  }
  return true;
}

// The COLLATERAL_CLAUSE that the unit P is, or null.
Node *Rows::collateral(Node *p) {
  while (p->attribute != Attribute::COLLATERAL_CLAUSE) {
    if (p->sub == nullptr || p->sub->next != nullptr) {
      return nullptr;
    }
    p = p->sub;
  }
  return p;
}

bool Rows::isDisplay(Node *p) {
  Node *c = collateral(p);
  if (c == nullptr || JType::of(g->a68, c->type) != JType::ROW || dims(c->type) != 1) {
    return false;
  }
  List<Node *> units;
  Facts::arguments(c->sub, units);
  return !units.isEmpty();
}

// ------------------------------------------------------------------
// Displays.
// ------------------------------------------------------------------

String Rows::string(const List<int> &text) {
  if (text.isEmpty()) {
    return g->temp(JType::ROW, "a68_string(mut, 0, 0)");
  }
  StringBuilder sb;
  for (int i = 0; i < text.size(); i++) {
    sb.append(i == 0 ? "" : ", ").append(text.get(i));
  }
  return g->temp(JType::ROW, String("a68_string(mut, (const int32_t[]){")
                                 << sb.toString() << String("}, ") << text.size() << String(")"));
}

String Rows::string(String text) {
  return string(Utf8::decode(text));
}

// The row of the values of UNITS.
String Rows::display(Node *p, const List<Node *> &units) {
  Moid *m = p->type;
  if (units.isEmpty()) {
    return g->skip(m, p);
  }
  if (dims(m) > 1) {
    // Rows with one dimension less, whose elements are copied.
    List<String> rows;
    for (Node *u : units) {
      rows.add(g->unit(u));
    }
    return g->temp(JType::ROW, String("a68_row_of_rows(mut, &")
                                   << g->elements(m, p) << String(", ") << rows.size()
                                   << String(", (a68_obj *[]){") << a68c::join(", ", rows) << String("}, ")
                                   << g->where(p) << String(")"));
  }
  Moid *e = elementMode(m);
  List<String> values;
  bool straightened = false;
  for (Node *u : units) {
    if (g->straightening->expect(u)) {
      straightened = true;
      values.add(g->straightening->own(g->unit(u)));
    } else {
      values.add(g->own(g->adjust(g->unit(u), Gen::mode(u), e, u), u, e));
    }
  }
  return straightened ? g->straightening->join(values, m, p) : vector(m, values, p);
}

// A new row [1 : n] of mode M with the n VALUES, which nothing else holds.
String Rows::vector(Moid *m, const List<String> &values, Node *at) {
  JType t = g->type(elementMode(m), at);
  String r = g->temp(JType::ROW, String("a68_make_row(mut, &")
                                     << g->elements(m, at) << String(", 1, (const int64_t[]){1, ")
                                     << values.size() << String("})"));
  for (int i = 0; i < values.size(); i++) {
    g->line(t.isPrimitive() ? elementPlace(r, valueOf(i), t) << String(" = ") << values.get(i) << String(";")
                            : String("a68_elem_store(mut, ")
                                  << r << String(", ") << i << String(", ") << values.get(i) << String(");"));
  }
  return r;
}

// ------------------------------------------------------------------
// Slices.
// ------------------------------------------------------------------

// On entry of the loop clause LOOP: keep the place and the bounds of the
// rows that it subscripts and cannot change in C variables, which the C
// compiler need not load again in each round. Returns the rows for
// forget.
List<Tag *> Rows::keep(Node *loop) {
  List<Tag *> rows;
  for (Tag *t : g->facts->unchangedRows(loop)) {
    if (kept.containsKey(t) || fixed.containsKey(t) || !g->isLocal(t)) {
      continue;
    }
    String v = g->name();
    Moid *m = JType::base(t->type);
    g->line(String("const a68_kept_row ") << v << String(" = a68_keep(") << g->load(t, loop) << String(");"));
    g->type(elementMode(t->variable ? JType::base(m->sub) : m), loop);
    kept.put(t, v);
    rows.add(t);
  }
  return rows;
}

// At the end of the loop clause.
void Rows::forget(const List<Tag *> &rows) {
  rows.forEach([&](auto x) { return kept.remove(x); });
}

// The bound LWB or UPB, or the number of elements for ELEMS, of the row
// that is the operand ARG, or null if the compiler does not know it.
String Rows::knownBound(String operator_, Node *arg) {
  Node *s = arg;
  while (s->attribute != Attribute::UNITING && s->sub != nullptr && s->sub->next == nullptr) {
    s = s->sub;
  }
  if (s->attribute != Attribute::UNITING || Facts::strip(s->sub)->attribute != Attribute::DEREFERENCING) {
    return nullptr;
  }
  Fixed *f = fixed.get(Facts::strip(Facts::strip(s->sub)->sub)->tag);
  if (f == nullptr) {
    return nullptr;
  }
  if (operator_.equals("LWB")) {
    return f->lwb;
  } else if (operator_.equals("UPB")) {
    return f->upb;
  } else if (operator_.equals("ELEMS")) {
    return valueOf(std::max(0LL, Long::parseLong(f->upb) - Long::parseLong(f->lwb) + 1));
  } else {
    return nullptr;
  }
}

// The place of the element, of type T, that the SLICE P selects from a
// row that is fixed or that a loop keeps, or null for any other row. The
// subscript is evaluated and checked here.
String Rows::keptPlace(Node *p, JType t) {
  Node *primary = Facts::strip(p->sub);
  bool identifier = primary->attribute == Attribute::IDENTIFIER;
  Fixed *f = identifier ? fixed.get(primary->tag) : nullptr;
  String row = identifier ? kept.get(primary->tag) : nullptr;
  if (f == nullptr && row == nullptr) {
    return nullptr;
  }
  List<Node *> subs;
  Facts::subscripts(p->sub->next, subs);
  String sub = g->unit(subs.get(0));
  String place = g->name();
  String c = CGen::ctype(t);
  if (f != nullptr) {
    g->line(c << String(" *") << place << String(" = (") << c << String(" *)a68_fixed_elem(") << f->first
              << String(", ") << f->lwb << String(", ") << f->upb << String(", ") << sub
              << String(", sizeof(") << c << String("), ") << g->where(p) << String(");"));
    return String("*") << place;
  }
  g->line(c << String(" *") << place << String(" = (") << c << String(" *)a68_kept_elem(") << row
            << String(", ") << g->load(primary->tag, p) << String(", ") << sub << String(", sizeof(") << c
            << String("), ") << g->where(p) << String(");"));
  return String("*") << place;
}

String Rows::elementPlace(String row, String index, JType t) {
  int size = t == JType::LONG || t == JType::DOUBLE || !t.isPrimitive() ? 8 : 4;
  return CGen::place(t, String("a68_elem_at(")
                            << row << String(", ") << index << String(", ") << size << String(")"));
}

bool Rows::isName(Node *p) {
  return JType::of(g->a68, Gen::mode(p)) == JType::REF;
}

// Whether P selects an element through the name of a row, so that it yields
// the name of the element. An element of a row that is a value can be a
// name as well, but that one is stored in the row.
bool Rows::isElementOfName(Node *p) {
  return p->attribute == Attribute::SLICE && isName(p->sub) && g->facts->isElement(p);
}

// The mode of the row that PRIMARY yields or refers to.
Moid *Rows::rowMode(Node *primary) {
  Moid *m = JType::base(Gen::mode(primary));
  return m->attribute == Attribute::REF_SYMBOL ? JType::base(m->sub) : m;
}

// P without wrappers and parentheses around a unit of the same mode, as in (x OF p)[i].
Node *Rows::inner(Node *p) {
  Node *s = Facts::strip(p);
  while (s->attribute == Attribute::ENCLOSED_CLAUSE || s->attribute == Attribute::CLOSED_CLAUSE) {
    Node *unit = s->sub;
    if (s->attribute == Attribute::CLOSED_CLAUSE) {
      List<Node *> phrases;
      Facts::phrases(Gen::son(s, Attribute::SERIAL_CLAUSE), phrases);
      unit = phrases.get(0);
      if (phrases.size() != 1 || unit->attribute != Attribute::UNIT) {
        return s;
      }
    }
    if (JType::base(Gen::mode(unit)) != JType::base(Gen::mode(p))) {
      return s;
    }
    s = Facts::strip(unit);
  }
  return s;
}

// The row that PRIMARY yields or refers to.
String Rows::row(Node *primary, Node *at) {
  if (isName(primary)) {
    // A field or an element that is a row needs no name of its own.
    Node *s = inner(primary);
    if (g->units->isFieldOfName(s)) {
      return g->units->field(s, rowMode(primary));
    }
    if (isElementOfName(s)) {
      return element(s, rowMode(primary));
    }
  }
  String v = g->unit(primary);
  g->type(rowMode(primary), at);
  return isName(primary) ? g->units->value(v, primary, rowMode(primary), at) : v;
}

// The index of the element that the SLICE P selects from ROW.
String Rows::index(Node *p, String row) {
  List<Node *> subs;
  Facts::subscripts(p->sub->next, subs);
  List<String> parts;
  for (int k = 0; k < subs.size(); k++) {
    String sub = g->unit(subs.get(k));
    parts.add(g->int64(String("a68_index(") << row << String(", ") << k << String(", ") << sub << String(", ")
                                            << g->where(p) << String(")")));
  }
  return parts.size() == 1 ? parts.get(0) : g->int64(a68c::join(" + ", parts));
}

// The value of the element, of mode M, that the SLICE P selects.
String Rows::element(Node *p, Moid *m) {
  JType t = g->type(m, p);
  String place = keptPlace(p, t);
  if (place != nullptr) {
    return g->temp(t, place);
  }
  String r = row(p->sub, p);
  return g->temp(t, elementPlace(r, index(p, r), t));
}

// The place of the element, of type T, that the SLICE P selects; the row and the index are evaluated here.
String Rows::place(Node *p, JType t) {
  String place = keptPlace(p, t);
  if (place != nullptr) {
    return place;
  }
  String r = row(p->sub, p);
  return elementPlace(r, index(p, r), t);
}

// a[i] := e without making the name of the element.
void Rows::assignElement(Node *p, Node *source, Node *at) {
  Moid *e = elementMode(rowMode(p->sub));
  JType t = g->type(e, at);
  String place = keptPlace(p, t);
  if (place != nullptr) {
    g->line(place << String(" = ") << g->unit(source) << String(";"));
    return;
  }
  String r = row(p->sub, p);
  String i = index(p, r);
  String v = g->unit(source);
  switch (t) {
    case STRUCT:
      g->line(String("a68_assign_struct(mut, ")
              << elementPlace(r, i, t) << String(", ") << v << String(");"));
      break;
    case ROW: {
      if (isFlexible(e)) {
        v = g->own(v, source, Gen::mode(source));
        g->line(String("a68_elem_store(mut, ")
                << r << String(", ") << i << String(", ") << v << String(");"));
      } else {
        assign(g->temp(t, elementPlace(r, i, t)), v, source, e, at);
      }
    } break;
    case BOOL:
    case INT:
    case LONG:
    case FLOAT:
    case DOUBLE: g->line(elementPlace(r, i, t) << String(" = ") << v << String(";")); break;
    default:
      g->line(String("a68_elem_store(mut, ") << r << String(", ") << i << String(", ")
                                             << g->own(v, source, Gen::mode(source)) << String(");"));
      break;
  }
}

// Store the elements of the row FROM, the value of SOURCE, in those of TO; both of mode M.
void Rows::assign(String to, String from, Node *source, Moid *m, Node *at) {
  g->line((g->newValues->isNew(source) ? "a68_assign_row" : "a68_assign_shared_row")
          << String("(mut, ") << to << String(", ") << from << String(", &") << g->elements(m, at)
          << String(", ") << g->where(at) << String(");"));
}

String Rows::slice(Node *p) {
  Node *primary = p->sub;
  if (!g->facts->isElement(p)) {
    return trimmed(p);
  }
  if (!isName(primary)) {
    return element(p, p->type);
  }
  Moid *e = elementMode(rowMode(primary));
  if (g->type(e, p) == JType::STRUCT) {
    return element(p, e);
  }
  String r = row(primary, p);
  return g->temp(JType::REF, String("a68_elem_ref(mut, ") << r << String(", ") << index(p, r) << String(")"));
}

String Rows::trimmed(Node *p) {
  String r = row(p->sub, p);
  List<Node *> items;
  Facts::indexerItems(p->sub->next, items);
  String t = g->name();
  g->line(String("a68_trim ") << t << String(";"));
  g->line(String("a68_trim_start(&") << t << String(", ") << r << String(");"));
  for (Node *q : items) {
    if (q->attribute == Attribute::UNIT) {
      String sub = g->unit(q);
      g->line(String("a68_trim_sub(&")
              << t << String(", ") << sub << String(", ") << g->where(q) << String(");"));
    } else {
      trimmer(t, q);
    }
  }
  String v = g->temp(JType::ROW, String("a68_trim_end(mut, &") << t << String(")"));
  return isName(p->sub) ? g->temp(JType::REF, String("a68_location(mut, ") << v << String(")")) : v;
}

// [lower] : [upper] [AT at], or an empty trimmer.
void Rows::trimmer(String t, Node *p) {
  String lower = "0";
  String upper = "0";
  String at = "0";
  List<String> flags;
  bool colon = false;
  for (Node *q = p->sub; q != nullptr; q = q->next) {
    switch (q->attribute) {
      case COLON_SYMBOL: colon = true; break;
      case AT_SYMBOL: {
        q = q->next;
        at = g->unit(q);
        flags.add("A68_AT");
      } break;
      case UNIT: {
        if (colon) {
          upper = g->unit(q);
          flags.add("A68_UPPER");
        } else {
          lower = g->unit(q);
          flags.add("A68_LOWER");
        }
      } break;
      default: break;
    }
  }
  if (p->sub != nullptr) {
    flags.add("A68_REVISED");
  }
  g->line(String("a68_trim_bounds(&")
          << t << String(", ") << (flags.isEmpty() ? "0" : a68c::join(" | ", flags)) << String(", ") << lower
          << String(", ") << upper << String(", ") << at << String(", ") << g->where(p) << String(");"));
}

// ------------------------------------------------------------------
// Selections and coercions.
// ------------------------------------------------------------------

// The row of the fields that the SELECTION P selects from a row of structures.
String Rows::selection(Node *p) {
  Node *secondary = p->sub->next;
  String field = Gen::son(p->sub, Attribute::FIELD_IDENTIFIER)->info->symbol;
  int i = 0;
  for (Pack *f = elementMode(rowMode(secondary))->pack; !field.equals(f->text); f = f->next) {
    i++;
  }
  String v = g->temp(JType::ROW, String("a68_select_row(mut, ")
                                     << row(secondary, p) << String(", ") << i << String(")"));
  return isName(secondary) ? g->temp(JType::REF, String("a68_location(mut, ") << v << String(")")) : v;
}

String Rows::rowing(Node *p) {
  Node *s = p->sub;
  bool name = JType::of(g->a68, p->type) == JType::REF;
  Moid *target = name ? JType::base(p->type)->sub : p->type;
  g->type(target, p);
  if (!name && g->straightening->expect(s)) {
    return g->straightening->join({g->straightening->own(g->unit(s))}, target, p);
  }
  String v = g->unit(s);
  if (dims(target) > 1) {
    return g->temp(name ? JType::REF : JType::ROW,
                   String("a68_add_dim") << (name ? "_name" : "") << String("(mut, ") << v << String(")"));
  }
  if (name) {
    bool struct_ = g->type(elementMode(target), p) == JType::STRUCT;
    return g->temp(JType::REF, String("a68_row_name(mut, ")
                                   << v << String(", ") << (struct_ ? 1 : 0) << String(")"));
  }
  Moid *e = elementMode(target);
  return vector(target, {g->own(g->adjust(v, s->type, e, s), s, e)}, p);
}

}  // namespace a68c
