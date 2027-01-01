// a68c C backend: units and coercions.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/Units.h"

#include "front/All.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

Units::Units(CGen *g) : g(g) {}

String Units::denotation(Node *p) {
  Value v = g->facts->denotationValue(p);
  if (JType::of(g->a68, p->type) == JType::ROW) {
    return g->rows->string(v.text);
  }
  return v.isNull() ? String() : CGen::constant(v);
}

String Units::identifier(Node *p) {
  Tag *t = p->tag;
  String v = g->facts->isIntrinsic(t) ? g->operators->identifier(p) : g->load(t, p);
  return g->adjust(v, t->type, p->type, p);
}

// ------------------------------------------------------------------
// Calls.
// ------------------------------------------------------------------

String Units::formula(Node *p) {
  Node *lhs = p->sub;
  Node *op = lhs->next;
  if (op == nullptr) {
    return g->adjust(g->unit(lhs), Gen::mode(lhs), p->type, p);
  }
  String v = g->facts->isIntrinsic(op->tag) ? g->operators->dyadic(op, lhs, op->next, p)
                                            : callTag(op, {lhs, op->next}, p);
  return g->adjust(v, op->tag->type->sub, p->type, p);
}

String Units::monadicFormula(Node *p) {
  Node *op = p->sub;
  String v =
      g->facts->isIntrinsic(op->tag) ? g->operators->monadic(op, op->next, p) : callTag(op, {op->next}, p);
  return g->adjust(v, op->tag->type->sub, p->type, p);
}

String Units::call(Node *p) {
  Node *primary = p->sub;
  List<Node *> args;
  Facts::arguments(primary->next, args);
  int params = 0;
  for (Pack *z = JType::base(primary->type)->pack; z != nullptr; z = z->next) {
    params++;
  }
  if (args.size() < params) {
    return g->partialCalls->call(primary, p);
  }
  return g->adjust(callUnit(primary, args, p), JType::base(primary->type)->sub, p->type, p);
}

// The call without arguments of the procedure that the coerced unit yields.
String Units::deproceduring(Node *p) {
  return g->adjust(callUnit(p->sub, {}, p), JType::base(Gen::mode(p->sub))->sub, p->type, p);
}

String Units::callUnit(Node *primary, const List<Node *> &args, Node *at) {
  Node *id = Facts::strip(primary);
  if (id->attribute == Attribute::IDENTIFIER) {
    return g->facts->isIntrinsic(id->tag) ? g->operators->call(id, args, at) : callTag(id, args, at);
  }
  return callValue(g->unit(primary), JType::base(Gen::mode(primary)), args, at);
}

// Call the procedure or operator that ID denotes: directly, if it is one with a routine text.
String Units::callTag(Node *id, const List<Node *> &args, Node *at) {
  Node *hole = g->facts->foreignProc(id->tag);
  if (hole != nullptr) {
    Moid *mode = JType::base(id->tag->type);
    return invoke(g->foreignC->caller(hole) << String("(mut, 0") << arguments(args, mode) << String(")"),
                  mode->sub, at);
  }
  hole = g->facts->javaProc(id->tag);
  if (hole != nullptr) {
    Moid *mode = JType::base(id->tag->type);
    String math = g->runtimeCalls->mathCaller(hole);
    if (math != nullptr) {
      return invoke(math << String("(mut, 0") << arguments(args, mode) << String(")"), mode->sub, at);
    }
    return invoke(g->runtimeCalls->function(hole) << String("(mut") << arguments(args, mode) << String(", ")
                                                  << g->runtimeCalls->position(at) << String(")"),
                  mode->sub, at);
  }
  Node *text = g->facts->staticProc(id->tag);
  Routine *r = text == nullptr ? nullptr : g->facts->routineOf(text);
  if (r == nullptr || !g->encloses(r->parent)) {
    return callValue(g->load(id->tag, id), JType::base(id->tag->type), args, at);
  }
  g->routineFor(text);
  String values = arguments(args, JType::base(id->tag->type));
  if (g->modules->takesPosition(r)) {
    values += String(", ") << g->runtimeCalls->position(at);
  }
  return invoke(CGen::function(r) << String("(mut, ") << g->frame(r->parent) << values << String(")"),
                text->type->sub, at);
}

String Units::callValue(String proc, Moid *mode, const List<Node *> &args, Node *at) {
  String values = arguments(args, mode);
  StringBuilder type = StringBuilder(CGen::ctype(g->type(mode->sub, at))).append(" (*)(a68_mut *, a68_obj *");
  for (Pack *z = mode->pack; z != nullptr; z = z->next) {
    type.append(", ").append(CGen::ctype(g->type(z->type, at)));
  }
  return invoke(String("((") << type << String("))a68_callee(") << proc << String(")->s[0].p)(mut, ") << proc
                             << String("->s[1].p") << values << String(")"),
                mode->sub, at);
}

// Call the procedure or operator ID of a module.
String Units::callModule(Node *id, const List<Node *> &args, Node *at) {
  Moid *mode = JType::base(id->tag->type);
  String function = g->modules->function(id->tag, at);
  String values = arguments(args, mode);
  if (Modules::takesPosition(id->tag->moif->name)) {
    values += String(", ") << g->where(at);
  }
  return invoke(function << String("(mut") << values << String(")"), mode->sub, at);
}

// The values of ARGS, each after a comma.
String Units::arguments(const List<Node *> &args, Moid *proc) {
  StringBuilder sb;
  Pack *z = proc->pack;
  for (Node *a : args) {
    sb.append(", ").append(g->copy(g->adjust(g->unit(a), Gen::mode(a), z->type, a), a, z->type));
    z = z->next;
  }
  return sb.toString();
}

String Units::invoke(String call, Moid *result, Node *at) {
  JType t = g->type(result, at);
  if (t == JType::VOID) {
    g->line(call << String(";"));
    return nullptr;
  }
  return g->temp(t, call);
}

// ------------------------------------------------------------------
// Names.
// ------------------------------------------------------------------

Units::Holder Units::holder(Node *p) {
  Node *s = Facts::strip(p);
  return s->attribute != Attribute::IDENTIFIER ? Holder::NAME : holder(s->tag);
}

Units::Holder Units::holder(Tag *t) {
  return g->ownLocations.contains(t) ? Holder::LOCATION
         : g->ownCells.contains(t)   ? Holder::CELL
         : g->stackCells->isPlace(t) ? Holder::PLACE
         : g->facts->isDirectRow(t)  ? Holder::ROW
                                     : Holder::NAME;
}

bool Units::isOwnLocation(Node *p) {
  return holder(p) == Holder::LOCATION;
}

// The place that NAME, of a mode REF M with values of the type T, refers to, as a C lvalue.
String Units::slot(String name, Holder holder, JType t, Node *at) {
  switch (holder) {
    case Holder::LOCATION:
    case Holder::CELL: return name << String("->s[0].") << CGen::member(t);
    case Holder::NAME:
    case Holder::PLACE:
      return CGen::place(t, String("a68_at(") << name << String(", ") << g->where(at) << String(")"));
    case Holder::ROW: return checked(name, at);
  }
  throw InternalError("holder");
}

// Store the value of the unit SOURCE in the location NAME for values of mode M.
void Units::assignUnit(String name, Holder holder, Node *source, Moid *m, Node *at) {
  Moid *sm = Gen::mode(source);
  String v = g->unit(source);
  if (g->type(sm, at) == JType::ROW || g->type(sm, at) == JType::UNION) {
    if (g->type(sm, at) == JType::ROW && !g->rows->isFlexible(m)) {
      g->rows->assign(value(name, holder, m, at), v, source, m, at);
      return;
    }
    v = g->own(v, source, sm);
  }
  assign(name, holder, v, sm, at);
}

// Store VALUE of mode M in the location NAME. A row, which nothing else
// may hold, replaces the old one.
void Units::assign(String name, Holder holder, String value, Moid *m, Node *at) {
  JType t = g->type(m, at);
  bool own = holder == Holder::LOCATION;
  if (holder == Holder::ROW) {
    g->line(checked(name, at) << String(";"));
    g->line(name << String(" = ") << value << String(";"));
  } else if (t == JType::STRUCT) {
    g->line(String("a68_assign_struct(mut, ")
            << (own ? name : checked(name, at)) << String(", ") << value << String(");"));
  } else if (t.isPrimitive()) {
    g->line(slot(name, holder, t, at) << String(" = ") << value << String(";"));
  } else if (holder == Holder::CELL) {
    g->line(slot(name, holder, t, at) << String(" = ") << value << String(";"));
  } else if (holder == Holder::PLACE) {
    g->line(String("a68_store_place(mut, ")
            << name << String(", ") << value << String(", ") << g->where(at) << String(");"));
  } else {
    String base =
        own ? name
            : g->temp(JType::REF, String("a68_base(") << name << String(", ") << g->where(at) << String(")"));
    g->line(String("a68_store(mut, ")
            << base << String(", ")
            << (own ? String("&") << name << String("->s[0]")
                    : String("(a68_slot *)a68_at(") << name << String(", ") << g->where(at) << String(")"))
            << String(", ") << value << String(");"));
  }
}

String Units::checked(String name, Node *at) {
  return String("a68_check(") << name << String(", ") << g->where(at) << String(")");
}

// The value that NAME refers to, of mode M.
String Units::value(String name, Holder holder, Moid *m, Node *at) {
  JType t = g->type(m, at);
  if (t == JType::STRUCT) {
    return holder == Holder::LOCATION ? name : g->temp(t, checked(name, at));
  }
  return g->temp(t, slot(name, holder, t, at));
}

// destination := source; the value is the destination, if it is WANTED.
String Units::assignation(Node *p, bool wanted) {
  Node *destination = p->sub;
  Node *source = destination->next->next;
  Node *s = Facts::strip(destination);
  if (g->runtimeCalls->isOpaque(Gen::mode(source))) {
    g->runtimeCalls->opaque(p);
    return "0";
  }
  if (s->attribute == Attribute::GENERATOR) {
    String name = generated(s, source, p);
    if (name != nullptr) {
      return name;
    }
  }
  if (!wanted && s->attribute == Attribute::SELECTION &&
      JType::of(g->a68, Gen::mode(s->sub->next)) == JType::REF) {
    // x OF p := e: no name of the field is made.
    int i = Facts::fieldIndex(s);
    if (i >= 0) {
      String struct_ = structure(s);
      String field = struct_ << String("->s[") << i << String("]");
      Moid *m = Gen::mode(source);
      JType t = g->type(m, p);
      String v = g->unit(source);
      if (t == JType::ROW || t == JType::UNION) {
        Moid *fm = fieldMode(s, i);
        if (t == JType::ROW && !g->rows->isFlexible(fm)) {
          g->rows->assign(g->temp(t, field << String(".p")), v, source, fm, p);
          return nullptr;
        }
        v = g->own(v, source, m);
      }
      if (t == JType::STRUCT) {
        g->line(String("a68_assign_struct(mut, ") << field << String(".p, ") << v << String(");"));
      } else if (t.isPrimitive()) {
        g->line(field << String(".") << CGen::member(t) << String(" = ") << v << String(";"));
      } else {
        g->line(String("a68_store(mut, ")
                << struct_ << String(", &") << field << String(", ") << v << String(");"));
      }
      return nullptr;
    }
  }
  if (!wanted && g->rows->isElementOfName(s)) {
    g->rows->assignElement(s, source, p);
    return nullptr;
  }
  String name = g->unit(destination);
  assignUnit(name, holder(destination), source, JType::base(Gen::mode(destination))->sub, p);
  return name;
}

// The name that the GENERATOR makes, with the value of SOURCE in it: the
// value, which is copied unless it is new, becomes the location, so that
// no first value is made. Null if the generator has to make its value.
String Units::generated(Node *generator, Node *source, Node *at) {
  Moid *m = generator->type->sub;
  Moid *sm = Gen::mode(source);
  JType t = g->type(m, at);
  if (t != g->type(sm, at) || (t != JType::STRUCT && t != JType::UNION && t != JType::ROW)) {
    return nullptr;
  }
  bool fixed = t == JType::ROW && !g->rows->isFlexible(m);
  if (fixed && !g->newValues->isNew(source)) {
    return nullptr;
  }
  List<List<String>> bounds = g->rows->bounds(generator->sub->next, m, generator);
  String v = g->own(g->unit(source), source, sm);
  if (t == JType::STRUCT) {
    return g->temp(JType::REF, v);
  }
  if (fixed) {
    g->rows->checkBounds(v, bounds, at);
  }
  return g->temp(JType::REF, String("a68_location(mut, ") << v << String(")"));
}

// Whether P selects a field, which is not a row of fields, through the name of a structure.
bool Units::isFieldOfName(Node *p) {
  return p->attribute == Attribute::SELECTION && JType::of(g->a68, Gen::mode(p->sub->next)) == JType::REF &&
         Facts::fieldIndex(p) >= 0;
}

// The value, of mode M, of the field that P selects (isFieldOfName), without making its name.
String Units::field(Node *p, Moid *m) {
  JType t = g->type(m, p);
  return g->temp(t,
                 structure(p) << String("->s[") << Facts::fieldIndex(p) << String("].") << CGen::member(t));
}

// The structure from which the SELECTION P selects a field through a name.
String Units::structure(Node *p) {
  Node *secondary = p->sub->next;
  String name = g->unit(secondary);
  return isOwnLocation(secondary) ? name : g->temp(JType::STRUCT, checked(name, p));
}

Moid *Units::fieldMode(Node *selection, int i) {
  Moid *m = JType::base(Gen::mode(selection->sub->next));
  if (m->attribute == Attribute::REF_SYMBOL) {
    m = JType::base(m->sub);
  }
  Pack *f = m->pack;
  for (; i > 0; i--) {
    f = f->next;
  }
  return f->type;
}

String Units::selection(Node *p) {
  int i = Facts::fieldIndex(p);
  if (i < 0) {
    return g->rows->selection(p);
  }
  Node *secondary = p->sub->next;
  JType t = g->type(fieldMode(p, i), p);
  if (JType::of(g->a68, Gen::mode(secondary)) != JType::REF) {
    return g->temp(t, g->unit(secondary) << String("->s[") << i << String("].") << CGen::member(t));
  }
  String struct_ = structure(p);
  return g->temp(JType::REF, t == JType::STRUCT
                                 ? struct_ << String("->s[") << i << String("].p")
                                 : String("a68_field(mut, ") << struct_ << String(", ") << i << String(")"));
}

String Units::identityRelation(Node *p) {
  Node *rel = p->sub->next;
  String a = g->unit(p->sub);
  String b = g->unit(rel->next);
  return g->temp(JType::BOOL, (rel->attribute == Attribute::ISNT_SYMBOL ? "!" : "")
                                  << String("a68_is_same(") << a << String(", ") << b << String(")"));
}

String Units::logicFunction(Node *p) {
  Node *lhs = p->sub;
  String r = g->temp(JType::BOOL, g->unit(lhs));
  g->open(String("if (") << (p->attribute == Attribute::AND_FUNCTION ? "" : "!") << r << String(") {"));
  g->set(r, g->unit(lhs->next->next));
  g->close("}");
  return r;
}

// ------------------------------------------------------------------
// Coercions.
// ------------------------------------------------------------------

String Units::dereferencing(Node *p) {
  Tag *x = g->facts->directVariable(p->sub);
  if (x != nullptr) {
    return g->load(x, p);
  }
  Node *s = Facts::strip(p->sub);
  if (s->attribute == Attribute::FORMULA && g->facts->assigningOperator(s) != nullptr &&
      (x = g->facts->directVariable(s->sub)) != nullptr) {
    g->operators->assignDirect(s, x);
    return g->load(x, s);
  }
  if (s->attribute == Attribute::FORMULA && g->facts->isElementAssigning(s)) {
    return g->operators->assignElement(s);
  }
  if (isFieldOfName(s)) {
    return field(s, p->type);
  }
  if (g->operators->isFieldAssigning(s)) {
    return g->operators->assignField(s);
  }
  if (g->rows->isElementOfName(s)) {
    return g->rows->element(s, p->type);
  }
  if (g->runtimeCalls->isOpaque(p->type)) {
    g->unit(p->sub);
    g->runtimeCalls->opaque(p);
    return "0";
  }
  return value(g->unit(p->sub), holder(p->sub), p->type, p);
}

// The value of the location NAME, for the assigning operators.
String Units::value(String name, Node *unit, Moid *m, Node *at) {
  return value(name, holder(unit), m, at);
}

String Units::voiding(Node *p) {
  Node *s = Facts::strip(p->sub);
  Tag *x = s->sub == nullptr ? nullptr : g->facts->directVariable(s->sub);
  if (s->attribute == Attribute::ASSIGNATION) {
    if (x != nullptr) {
      g->store(x, g->unit(s->sub->next->next), s);
    } else {
      assignation(s, false);
    }
  } else if (s->attribute == Attribute::FORMULA && x != nullptr &&
             g->facts->assigningOperator(s) != nullptr) {
    g->operators->assignDirect(s, x);
  } else if (s->attribute == Attribute::FORMULA && g->facts->isElementAssigning(s)) {
    g->operators->assignElement(s);
  } else if (g->operators->isFieldAssigning(s)) {
    g->operators->assignField(s);
  } else {
    g->unit(p->sub);
  }
  return nullptr;
}

String Units::uniting(Node *p) {
  if (g->facts->isSpread(p)) {
    return g->straightening->item(p);
  }
  Moid *m = p->sub->type;
  String v = g->unit(p->sub);
  JType t = g->type(m, p);
  if (t == JType::UNION) {
    return v;
  }
  String u = g->temp(JType::UNION, String("a68_new(mut, &") << g->united(m, p) << String(")"));
  if (t != JType::VOID) {
    // Nothing was allocated since the object: no write barrier.
    g->line(u << String("->s[0].") << CGen::member(t) << String(" = ") << v << String(";"));
  }
  return u;
}

String Units::widening(Node *p) {
  Value exact = g->facts->widenedDenotation(p);
  if (!exact.isNull()) {
    return CGen::constant(exact);
  }
  JType f = g->type(p->sub->type, p);
  JType t = g->type(p->type, p);
  if (f.isPrimitive() && t == JType::ROW) {
    String code = g->facts->code(p->sub->type);
    int width;
    if (code.equals("ssbi")) {
      width = 8;
    } else if (code.equals("sbi")) {
      width = 16;
    } else if (code.equals("bi")) {
      width = 32;
    } else if (code.equals("lbi") || code.equals("llbi")) {
      width = 64;
    } else {
      throw Unsupported(p, String("widening ") << code << String(" -> row"));
    }
    return g->temp(t, String("a68_bits_row(mut, (uint64_t)")
                          << g->unit(p->sub) << String(", ") << width << String(")"));
  }
  if ((f == JType::FLOAT && t == JType::STRUCT) || (f == JType::DOUBLE && t == JType::STRUCT)) {
    // A complex number.
    return g->temp(t, String("a68_new_cx_")
                          << CGen::member(f) << String("(mut, &") << g->descriptor(p->type, p)
                          << String(", a68_cx_make(") << g->unit(p->sub) << String(", 0))"));
  }
  if (f == JType::STRUCT && t == JType::STRUCT) {
    // -fgenie: COMPL to LONG COMPL; LONG COMPL and LONG LONG COMPL are the same.
    String z = g->unit(p->sub);
    return g->facts->code(p->sub->type).equals("cx")
               ? g->temp(t, String("a68_new_cx_d(mut, &")
                                << g->descriptor(p->type, p) << String(", a68_cx_f(") << z << String("))"))
               : z;
  }
  if (!f.isPrimitive() || !t.isPrimitive()) {
    throw Unsupported(p, String("widening ") << f << String(" -> ") << t);
  }
  String v = g->unit(p->sub);
  if (f == t) {
    return v;
  }
  return g->temp(t, g->facts->isBits(p->sub->type) ? String("(uint32_t)") << v
                                                   : String("(") << CGen::ctype(t) << String(")") << v);
}

}  // namespace a68c
