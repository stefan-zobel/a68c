// a68c C backend: modes, frames, identifiers and dispatch.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/CGen.h"

#include "front/All.h"
#include "support/Hex.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

CGen::CGen(A68 &a68, String sourceFile) : a68(a68), facts(new Facts(a68, sourceFile)) {}

// The C source of the program or module.
String CGen::compile() {
  Node *top = a68.job.topNode;
  number(top);
  Routine *program = facts->program();
  Node *module = facts->moduleClause();
  clauses->findJumps(top, program);
  stackRows->analyse(top);
  ownStructs->analyse(top);
  stackCells->analyse(top);
  foreignC->findCallbacks(top);
  cur = program;
  indent = 1;
  line("a68_obj *env = 0;");
  makeFrame(program);
  if (module != nullptr) {
    clauses->serial(module, a68.modes.VOID);
    line("return fr;");
    String declarations = body;
    indent = 2;
    body = StringBuilder();
    modules->ludes(facts->revelation(), true);
    String before = body;
    body = StringBuilder();
    Node *postlude = facts->postlude();
    if (postlude != nullptr) {
      clauses->yields.put(postlude, a68.modes.VOID);
      line(function(routineFor(postlude)) << String("(mut, module_frame);"));
    }
    modules->ludes(facts->revelation(), false);
    functions.append(modules->elaboration(Modules::moduleName(top), declarations, before, body));
    for (Tag *t : facts->publicTags()) {
      functions.append(modules->entries(t, module));
    }
  } else {
    unit(top);
    functions.append("void a68_program(a68_mut *mut) {\n").append(body).append("}\n");
  }
  while (!work.isEmpty()) {
    routine(work.removeFirst());
  }
  StringBuilder out = StringBuilder("/* Generated from Algol 68 by a68c. */\n");
  for (String m : modules->used()) {
    out.append("/* Uses the module ").append(m).append(". */\n");
  }
  out.append("\n#include \"a68.h\"\n\n");
  for (const auto &e : files.entries()) {
    out.append("static const char ").append(e.second).append("[] = ").append(quote(e.first)).append(";\n");
  }
  return out.append(types).append('\n').append(prototypes).append('\n').append(functions).toString();
}

void CGen::number(Node *p) {
  for (; p != nullptr; p = p->next) {
    order.put(p, order.size());
    if (p->tag != nullptr && p->attribute != Attribute::DEFINING_IDENTIFIER &&
        p->attribute != Attribute::DEFINING_OPERATOR) {
      firstUse.putIfAbsent(p->tag, order.size());
    }
    number(p->sub);
  }
}

// Whether the identifier defined at DEF can be seen before its declaration is elaborated.
bool CGen::visibleBefore(Node *def) {
  return facts->frameSlot(def->tag) >= 0 ||
         (firstUse.containsKey(def->tag) && firstUse.get(def->tag) < order.get(def));
}

// ------------------------------------------------------------------
// Output.
// ------------------------------------------------------------------

void CGen::line(String s) {
  body.append(String("  ").repeat(indent)).append(s).append('\n');
}

// A line that ends with an opening brace.
void CGen::open(String s) {
  line(s);
  indent++;
}

void CGen::close(String s) {
  indent--;
  line(s);
}

// A line between two parts of a block, such as "} else {".
void CGen::middle(String s) {
  close(s);
  indent++;
}

// The number of the open blocks.
int CGen::depth() {
  return indent;
}

// A new variable for the value EXPR of the type T.
String CGen::temp(JType t, String expr) {
  String v = String("t") << temps++;
  line(declarator(t, v) << String(" = ") << expr << String(";"));
  return v;
}

// The name of a new C variable.
String CGen::name() {
  return String("t") << temps++;
}

// A new variable for an index, EXPR.
String CGen::int64(String expr) {
  String v = name();
  line(String("int64_t ") << v << String(" = ") << expr << String(";"));
  return v;
}

// A new variable that the branches of a clause set to its value of mode M; null for VOID.
String CGen::result(Moid *m, Node *at) {
  JType t = type(m, at);
  return t == JType::VOID ? nullptr : temp(t, "0");
}

void CGen::set(String result, String value) {
  if (result != nullptr) {
    line(result << String(" = ") << value << String(";"));
  }
}

// ------------------------------------------------------------------
// Modes.
// ------------------------------------------------------------------

// The representation of the mode M, if the C back end has it.
JType CGen::type(Moid *m, Node *at) {
  JType t = JType::of(a68, m);
  switch (t) {
    case ROW: {
      if (rows->dims(m) > Rows::MAX_DIMS) {
        throw Unsupported(at, String("row with more than ") << Rows::MAX_DIMS << String(" dimensions"));
      }
      return t;
    } break;
    case OBJECT: {
      if (JType::base(m) == a68.modes.ROWS) {
        return JType::UNION;  // a row of any mode
      }
      throw Unsupported(at, String("mode ") << JType::base(m)->attribute);
    } break;
    default: {
      return t;
    } break;
  }
}

String CGen::ctype(JType t) {
  switch (t) {
    case VOID: return "void";
    case BOOL:
    case INT: return "int32_t";
    case LONG: return "int64_t";
    case FLOAT: return "float";
    case DOUBLE: return "double";
    default: return "a68_obj *";
  }
}

String CGen::declarator(JType t, String name) {
  String c = ctype(t);
  return c.endsWith("*") ? c << name : c << String(" ") << name;
}

// The member of a68_slot for values of the type T.
String CGen::member(JType t) {
  switch (t) {
    case BOOL:
    case INT: return "i";
    case LONG: return "l";
    case FLOAT: return "f";
    case DOUBLE: return "d";
    default: return "p";
  }
}

// The C lvalue of type T at ADDRESS.
String CGen::place(JType t, String address) {
  String c = ctype(t);
  return String("*(") << c << (c.endsWith("*") ? "*" : " *") << String(")") << address;
}

// The descriptor of the structures of mode M.
String CGen::descriptor(Moid *m, Node *at) {
  Moid *s = JType::base(m);
  String known = descriptors.get(s);
  if (known != nullptr) {
    return known;
  }
  // Known from here on: a structure can have rows of its own mode.
  String name = String("struct_") << descriptors.size();
  descriptors.put(s, name);
  types.append("static const a68_desc ").append(name).append(";\n");
  List<int> pointers;
  List<int> chars;
  List<String> parts;
  int n = 0;
  for (Pack *f = s->pack; f != nullptr; f = f->next, n++) {
    JType t = type(f->type, at);
    if (!t.isPrimitive()) {
      pointers.add(n);
    }
    if (isPart(t)) {
      parts.add(part(n, f->type, at));
    }
    if (JType::base(f->type) == a68.modes.CHAR) {
      chars.add(n);
    }
  }
  describe(name, n, pointers, parts, chars);
  return name;
}

// Whether values of the type T belong to the object that holds them.
bool CGen::isPart(JType t) {
  return t == JType::STRUCT || t == JType::ROW || t == JType::UNION;
}

String CGen::part(int slot, Moid *m, Node *at) {
  String rest;
  switch (JType::of(a68, m)) {
    case ROW: rest = String(", A68_ROW, ") << rows->dims(m) << String(", &") << elements(m, at); break;
    case UNION: rest = String(", A68_UNION, 0, &") << united(firstMode(m, at), at); break;
    default: rest = String(", A68_STRUCT, 0, &") << descriptor(m, at); break;
  }
  return String("{") << slot << rest << String("}");
}

// The mode of SKIP of the union M.
Moid *CGen::firstMode(Moid *m, Node *at) {
  Pack *p = JType::base(m)->pack;
  if (p == nullptr) {
    throw Unsupported(at, "SKIP of mode ROWS");
  }
  return p->type;
}

// The descriptor of united values that have the mode M, which is no union.
String CGen::united(Moid *m, Node *at) {
  int tag = facts->unionTag(m);
  String known = unitedDescriptors.get(tag);
  if (known == nullptr) {
    known = String("united_") << unitedDescriptors.size();
    unitedDescriptors.put(tag, known);
    types.append("static const a68_desc ").append(known).append(";\n");
    JType t = type(m, at);
    bool pointer = t != JType::VOID && !t.isPrimitive();
    bool character = JType::base(m) == a68.modes.CHAR;
    List<String> parts = isPart(t) ? List<String>{part(0, m, at)} : List<String>{};
    types.append("static const a68_desc ")
        .append(known)
        .append(" = {A68_SIZE(1), 1, ")
        .append(pointer ? 1 : 0)
        .append(", ")
        .append(parts.size())
        .append(", ")
        .append(character ? 1 : 0)
        .append(",\n  ")
        .append(array("uint16_t", pointer ? List<int>{0} : List<int>{}))
        .append(", ")
        .append(array("a68_part", parts))
        .append(", ")
        .append(array("uint16_t", character ? List<int>{0} : List<int>{}))
        .append(", 0, ")
        .append(tag)
        .append("};\n");
  }
  return known;
}

// The descriptor of the elements of the rows of mode M.
String CGen::elements(Moid *m, Node *at) {
  Moid *e = rows->elementMode(m);
  JType t = type(e, at);
  if (!isPart(t)) {
    return t == JType::LONG || t == JType::DOUBLE ? "a68_longs"
           : t.isPrimitive()                      ? "a68_ints"
                                                  : "a68_pointers";
  }
  String known = elementDescriptors.get(e);
  if (known == nullptr) {
    known = String("elements_") << elementDescriptors.size();
    elementDescriptors.put(e, known);
    types.append("static const a68_desc ").append(known).append(";\n");
    String first = part(0, e, at);
    types.append("static const a68_desc ")
        .append(known)
        .append(" = {0, 0, 1, 1, 0,\n  0, ")
        .append(array("a68_part", List<String>{first}))
        .append(", 0, 8};\n");
  }
  return known;
}

// The descriptor NAME of objects with SLOTS slots.
void CGen::describe(String name, int slots, const List<int> &pointers, const List<String> &parts,
                    const List<int> &chars) {
  types.append("static const a68_desc ")
      .append(name)
      .append(" = {A68_SIZE(")
      .append(slots)
      .append("), ")
      .append(slots)
      .append(", ")
      .append(pointers.size())
      .append(", ")
      .append(parts.size())
      .append(", ")
      .append(chars.size())
      .append(",\n  ")
      .append(array("uint16_t", pointers))
      .append(", ")
      .append(array("a68_part", parts))
      .append(", ")
      .append(array("uint16_t", chars))
      .append("};\n");
}

// ------------------------------------------------------------------
// Constants.
// ------------------------------------------------------------------

String CGen::constant(const Value &v) {
  switch (v.kind) {
    case Value::BOOL: return v.b ? "1" : "0";
    case Value::INT:
      return v.i == INT_MIN ? String("INT32_MIN")
             : v.i < 0      ? String("(") << v.i << String(")")
                            : String("") << v.i;
    case Value::LONG:
      return v.l == LLONG_MIN ? String("INT64_MIN") : String("INT64_C(") << v.l << String(")");
    case Value::FLOAT:
      return std::isnan(v.f)   ? String("NAN")
             : std::isinf(v.f) ? String(v.f > 0 ? "INFINITY" : "(-INFINITY)")
                               : String("(") << hexFloat(v.f) << String("f)");
    case Value::DOUBLE:
      return std::isnan(v.d)   ? String("(double)NAN")
             : std::isinf(v.d) ? String(v.d > 0 ? "(double)INFINITY" : "(-(double)INFINITY)")
                               : String("(") << hexDouble(v.d) << String(")");
    default: throw InternalError("constant");
  }
}

String CGen::quote(String text) {
  StringBuilder sb = StringBuilder("\"");
  for (int i = 0; i < text.length(); i++) {
    int c = text.charAt(i);
    if (c < ' ' || c > '~' || c == '"' || c == '\\' || c == '?') {
      sb.append('\\');
      sb.append(static_cast<char>('0' + ((c >> 6) & 7)));
      sb.append(static_cast<char>('0' + ((c >> 3) & 7)));
      sb.append(static_cast<char>('0' + (c & 7)));
    } else {
      sb.append((jchar)c);
    }
  }
  return sb.append('"').toString();
}

// The arguments "file, line" for a runtime error at P.
String CGen::where(Node *p) {
  String file = "a68c";
  int number = 0;
  if (p != nullptr && p->info != nullptr && p->info->line != nullptr) {
    file = p->info->line->filename;
    number = p->info->line->number;
  }
  if (!files.containsKey(file)) {
    files.put(file, String("file_") << files.size());
  }
  return files.get(file) << String(", ") << number;
}

// ------------------------------------------------------------------
// Routines and frames.
// ------------------------------------------------------------------

String CGen::function(Routine *r) {
  return r->method;
}

// The C function of the routine text (or clause with labels) TEXT, which is generated if it is not yet.
Routine *CGen::routineFor(Node *text) {
  Routine *r = facts->routineOf(text);
  if (scheduled.add(r)) {
    prototypes.append(signature(r)).append(";\n");
    work.add(r);
  }
  return r;
}

String CGen::signature(Routine *r) {
  StringBuilder sb = StringBuilder("static ")
                         .append(declarator(type(valueMode(r), r->node), function(r)))
                         .append("(a68_mut *mut, a68_obj *env");
  for (Tag *t : parameters(r)) {
    sb.append(", ").append(declarator(type(t->type, r->node), variable(t)));
  }
  return sb.append(modules->takesPosition(r) ? ", const char *file, int line)" : ")").toString();
}

List<Tag *> CGen::parameters(Routine *r) {
  return r->node->attribute == Attribute::ROUTINE_TEXT ? Facts::parameters(r->node) : List<Tag *>{};
}

// The mode of the value that R yields.
Moid *CGen::valueMode(Routine *r) {
  return Facts::isFormatPart(r)                          ? r->want
         : Facts::isParallelUnit(r)                      ? a68.modes.VOID
         : r->node->attribute == Attribute::ROUTINE_TEXT ? r->node->type->sub
                                                         : clauses->yields.get(r->node);
}

// Declare the external function with the signature TEXT, if it is not yet declared.
void CGen::external(String text) {
  if (helpers.add(text)) {
    prototypes.append(text).append(";\n");
  }
}

// The static function NAME with the text TEXT, if it is not yet defined.
void CGen::define(String name, String text) {
  if (helpers.add(name)) {
    prototypes.append("static ").append(text);
  }
}

void CGen::routine(Routine *r) {
  cur = r;
  body = StringBuilder();
  indent = 1;
  temps = 0;
  clauses->start();
  if (facts->hasFrame(r)) {
    makeFrame(r);
  } else {
    line("a68_obj *fr = env;");
  }
  for (Tag *t : parameters(r)) {
    int slot = facts->frameSlot(t);
    if (slot >= 0) {
      // Nothing was allocated since the frame: no write barrier.
      line(String("fr->s[") << (slot + 1) << String("].") << member(type(t->type, r->node)) << String(" = ")
                            << variable(t) << String(";"));
    }
  }
  if (a68.options().parThreads && r->node->attribute == Attribute::ROUTINE_TEXT) {
    // A deep recursion without loops must not hold up a collection.
    line("a68_safepoint(mut);");
  }
  String v;
  if (Facts::isParallelUnit(r)) {
    unit(r->node);
    v = nullptr;
  } else if (Facts::isFormatPart(r)) {
    v = formatTexts->part(r);
  } else if (r->node->attribute == Attribute::ROUTINE_TEXT) {
    Node *last = r->node->sub;
    while (last->next != nullptr) {
      last = last->next;
    }
    v = adjust(unit(last), last->type, valueMode(r), last);
  } else {
    v = clauses->serial(r->node, valueMode(r));
  }
  line(v == nullptr ? "return;" : String("return ") << v << String(";"));
  functions.append('\n').append(signature(r)).append(" {\n").append(body).append("}\n");
}

void CGen::makeFrame(Routine *r) {
  List<int> pointers = {0};
  for (const auto &e : r->frameSlots.entries()) {
    if (!JType::of(a68, e.first->type).isPrimitive()) {
      pointers.add(e.second + 1);
    }
  }
  std::sort(pointers.begin(), pointers.end());
  String name = String("frame_") << function(r);
  describe(name, r->frameSlots.size() + 1, pointers, List<String>{}, List<int>{});
  line(String("a68_obj *fr = a68_new(mut, &") << name << String(");"));
  line("fr->s[0].p = env;");
}

// The frame of the routine OWNER, which encloses the current one.
String CGen::frame(Routine *owner) {
  String f = "fr";
  for (Routine *x = cur; x != owner; x = x->parent) {
    if (x == nullptr) {
      throw InternalError("routine not enclosing");
    }
    if (facts->hasFrame(x)) {
      f = String("((a68_obj *)") << f << String("->s[0].p)");
    }
  }
  return f;
}

bool CGen::encloses(Routine *r) {
  for (Routine *x = cur; x != nullptr; x = x->parent) {
    if (x == r) {
      return true;
    }
  }
  return false;
}

// ------------------------------------------------------------------
// Identifiers.
// ------------------------------------------------------------------

String CGen::variable(Tag *t) {
  if (!variables.containsKey(t)) {
    variables.put(t, String("v") << variables.size());
  }
  return variables.get(t);
}

// The type of the C variable (or slot) of T: a direct variable holds the value itself.
JType CGen::holder(Tag *t, Node *at) {
  return type(facts->isDirect(t) ? JType::base(t->type)->sub : t->type, at);
}

// The value of T; that of the variable itself if it is direct.
String CGen::load(Tag *t, Node *at) {
  Node *text = facts->staticProc(t);
  if (text != nullptr) {
    Routine *r = routineFor(text);
    return temp(JType::PROC, String("a68_proc(mut, (void *)")
                                 << function(r) << String(", ") << frame(r->parent) << String(")"));
  }
  JType jt = holder(t, at);
  int slot = facts->frameSlot(t);
  if (slot >= 0) {
    return temp(jt, frame(facts->owner(t)) << String("->s[") << (slot + 1) << String("].") << member(jt));
  }
  if (!variables.containsKey(t)) {
    throw Unsupported(at, "use of identifier before its declaration was compiled");
  }
  return facts->isDirect(t) ? temp(jt, variable(t)) : variable(t);
}

// Whether the current function holds T in a C variable.
bool CGen::isLocal(Tag *t) {
  return facts->owner(t) == cur && facts->frameSlot(t) < 0 && variables.containsKey(t);
}

// At the start of the range of T: its C variable with an initial value.
void CGen::declare(Tag *t, String value, Node *at) {
  if (facts->frameSlot(t) >= 0) {
    store(t, value, at);
  } else {
    JType jt = holder(t, at);
    String name = variable(t);
    // A variable keeps its value when a jump comes from another function.
    line((!clauses->catches(cur) ? declarator(jt, name)
          : jt.isPrimitive()     ? String("volatile ") << declarator(jt, name)
                                 : ctype(jt) << String("volatile ") << name)
         << String(" = ") << value << String(";"));
  }
}

void CGen::store(Tag *t, String value, Node *at) {
  int slot = facts->frameSlot(t);
  if (slot < 0) {
    line(variable(t) << String(" = ") << value << String(";"));
    return;
  }
  String f = frame(facts->owner(t));
  String s = f << String("->s[") << (slot + 1) << String("]");
  JType jt = holder(t, at);
  if (jt.isPrimitive()) {
    line(s << String(".") << member(jt) << String(" = ") << value << String(";"));
  } else {
    line(String("a68_store(mut, ") << f << String(", &") << s << String(", ") << value << String(");"));
  }
}

// ------------------------------------------------------------------
// Values.
// ------------------------------------------------------------------

// VALUE of mode FROM where a value of mode TO is needed.
String CGen::adjust(String value, Moid *from, Moid *to, Node *at) {
  JType f = JType::of(a68, from);
  JType t = JType::of(a68, to);
  if (t == JType::VOID) {
    return nullptr;
  }
  if (f != t) {
    throw Unsupported(at, String("conversion ") << f << String(" -> ") << t);
  }
  return value;
}

// The value SKIP of mode M.
String CGen::skip(Moid *m, Node *at) {
  JType t = type(m, at);
  if (JType::base(m) == a68.modes.CHAR) {
    return "32";
  }
  switch (t) {
    case VOID: return nullptr;
    case STRUCT: return temp(t, String("a68_skip_struct(mut, &") << descriptor(m, at) << String(")"));
    case UNION:
      return JType::base(m) == a68.modes.ROWS
                 ? temp(t, "a68_new(mut, &a68_no_value)")
                 : temp(t, String("a68_skip_struct(mut, &") << united(firstMode(m, at), at) << String(")"));
    case ROW:
      return temp(t, String("a68_empty_row(mut, &")
                         << elements(m, at) << String(", ") << rows->dims(m) << String(")"));
    default: return "0";
  }
}

// The value of the unit P for an identity or a parameter: a structure or
// a row is copied, unless it is new or can never change.
String CGen::copy(String value, Node *p, Moid *m) {
  return facts->needsNoCopy(p) || newValues->isNew(p) ? value : copyValue(value, m, p);
}

// The value of the unit P for a new holder that can change it.
String CGen::own(String value, Node *p, Moid *m) {
  return newValues->isNew(p) ? value : copyValue(value, m, p);
}

String CGen::copyValue(String value, Moid *m, Node *at) {
  switch (JType::of(a68, m)) {
    case STRUCT: return temp(JType::STRUCT, String("a68_copy_struct(mut, ") << value << String(")"));
    case ROW:
      return temp(JType::ROW, String("a68_copy_row(mut, ")
                                  << value << String(", &") << elements(m, at) << String(")"));
    case UNION: return temp(JType::UNION, String("a68_copy_union(mut, ") << value << String(")"));
    default: return value;
  }
}

// The name that a generator for mode M makes, with the BOUNDS of the
// declarer (Rows::bounds). The first value is that of
// Rows::initial.
String CGen::generate(Moid *m, const List<List<String>> &bounds, Node *at) {
  JType t = type(m, at);
  if (JType::base(m)->hasRows) {
    String v = rows->initial(m, bounds.iterator(), at);
    return t == JType::STRUCT ? v : temp(JType::REF, String("a68_location(mut, ") << v << String(")"));
  }
  if (t == JType::STRUCT) {
    return zero(m, at);
  }
  if (t == JType::UNION) {
    return temp(JType::REF, String("a68_location(mut, ") << zero(m, at) << String(")"));
  }
  String v =
      temp(JType::REF, String("a68_new(mut, &")
                           << (t.isPrimitive() ? "a68_plain_cell" : "a68_pointer_cell") << String(")"));
  if (JType::base(m) == a68.modes.CHAR) {
    line(v << String("->s[0].i = 32;"));
  }
  return v;
}

// The same as skipLocation, on the stack; in the block of the variable.
String CGen::stackLocation(Moid *m) {
  String cell = name();
  line(String("a68_cell ") << cell << String(" = A68_STACK_CELL(")
                           << (JType::base(m) == a68.modes.CHAR ? "32" : "0") << String(");"));
  return String("(a68_obj *)&") << cell;
}

// The name of a variable of mode M without rows that holds SKIP.
String CGen::skipLocation(Moid *m, Node *at) {
  switch (type(m, at)) {
    case STRUCT: return skip(m, at);
    case UNION: return temp(JType::REF, String("a68_location(mut, ") << skip(m, at) << String(")"));
    default: return generate(m, {}, at);
  }
}

// A structure or united value of mode M without rows as a generator makes it: filled with zeroes.
String CGen::zero(Moid *m, Node *at) {
  JType t = type(m, at);
  return temp(t, "a68_zero_struct(mut, &"
                     << (t == JType::STRUCT ? descriptor(m, at) : united(firstMode(m, at), at))
                     << String(")"));
}

// ------------------------------------------------------------------
// Dispatch.
// ------------------------------------------------------------------

String CGen::unit(Node *p) {
  switch (p->attribute) {
    case PACKET:
    case PARTICULAR_PROGRAM: {
      Node *s = p->sub;
      while (s->attribute != Attribute::ENCLOSED_CLAUSE) {
        s = s->attribute == Attribute::PARTICULAR_PROGRAM ? s->sub : s->next;
        if (s == nullptr) {
          throw Unsupported(p, "module packet");
        }
      }
      unit(s);
      return nullptr;
    } break;
    case ENCLOSED_CLAUSE:
    case UNIT:
    case TERTIARY:
    case SECONDARY:
    case PRIMARY: {
      String v = unit(p->sub);
      return p->type == nullptr ? v : adjust(v, Gen::mode(p->sub), p->type, p);
    } break;
    case CLOSED_CLAUSE: return clauses->closed(p);
    case SERIAL_CLAUSE: return clauses->serial(p, p->type);
    case CONDITIONAL_CLAUSE: return clauses->conditional(p);
    case CASE_CLAUSE: return clauses->integerCase(p);
    case CONFORMITY_CLAUSE: return clauses->conformity(p);
    case LOOP_CLAUSE: return clauses->loop(p);
    case COLLATERAL_CLAUSE: return clauses->collateral(p);
    case PARALLEL_CLAUSE: return clauses->parallel(p);
    case ACCESS_CLAUSE: return clauses->access(p);
    case JUMP: return clauses->jump(p);
    case LABELED_UNIT: {
      Node *u = p->sub->next;
      return adjust(unit(u), Gen::mode(u), p->type, p);
    } break;
    case ASSERTION: return clauses->assertion(p);
    case DENOTATION:
    case INT_DENOTATION:
    case REAL_DENOTATION:
    case BITS_DENOTATION:
    case ROW_CHAR_DENOTATION:
    case TRUE_SYMBOL:
    case FALSE_SYMBOL:
    case LONGETY:
    case SHORTETY:
    case EMPTY_SYMBOL: return units->denotation(p);
    case SKIP: return skip(p->type, p);
    case NIHIL: return JType::of(a68, p->type) == JType::VOID ? nullptr : "0";
    case IDENTIFIER: return units->identifier(p);
    case FORMULA: return units->formula(p);
    case MONADIC_FORMULA: return units->monadicFormula(p);
    case ASSIGNATION: return units->assignation(p, true);
    case IDENTITY_RELATION: return units->identityRelation(p);
    case AND_FUNCTION:
    case OR_FUNCTION: return units->logicFunction(p);
    case SELECTION: return units->selection(p);
    case CAST: {
      Node *e = p->sub->next;
      return adjust(unit(e), e->type, p->type, p);
    } break;
    case CALL: return units->call(p);
    case GENERATOR: return generate(p->type->sub, rows->bounds(p->sub->next, p->type->sub, p), p);
    case SLICE: return rows->slice(p);
    case ROWING: return rows->rowing(p);
    case ROUTINE_TEXT: {
      Routine *r = routineFor(p);
      return temp(JType::PROC, String("a68_proc(mut, (void *)") << function(r) << String(", fr)"));
    } break;
    case FORMAT_TEXT: return formatTexts->formatText(p);
    case FORMAL_HOLE: {
      if (MoidsCheck::isJavaHole(p)) {
        throw Unsupported(p, "nest Runtime");
      }
      return foreignC->hole(p);
    } break;
    case DEREFERENCING: return units->dereferencing(p);
    case PROCEDURING: return clauses->proceduring(p);
    case DEPROCEDURING: return units->deproceduring(p);
    case UNITING: return units->uniting(p);
    case WIDENING: return units->widening(p);
    case VOIDING: return units->voiding(p);
    case DECLARATION_LIST:
    case IDENTITY_DECLARATION:
    case VARIABLE_DECLARATION:
    case PROCEDURE_DECLARATION:
    case PROCEDURE_VARIABLE_DECLARATION:
    case OPERATOR_DECLARATION:
    case BRIEF_OPERATOR_DECLARATION:
    case MODE_DECLARATION:
    case PRIORITY_DECLARATION: {
      decls->declaration(p);
      return nullptr;
    } break;
    default: throw Unsupported(p, String(a68c::name(p->attribute)));
  }
}

}  // namespace a68c
