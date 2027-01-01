// a68c C backend: calls that leave arguments out.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/PartialCalls.h"

#include "front/All.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

PartialCalls::PartialCalls(CGen *g) : g(g) {}

// The CALL P of the procedure PRIMARY, with at least one empty argument.
String PartialCalls::call(Node *primary, Node *p) {
  Moid *mode = JType::base(primary->type);
  List<Node *> slots;
  Facts::argumentSlots(primary->next, slots);
  JType result = g->type(mode->sub, p);
  String proc = g->unit(primary);
  StringBuilder types;
  StringBuilder parameters;
  StringBuilder values;
  List<String> given;
  List<int> pointers = {0};
  Pack *z = mode->pack;
  for (int i = 0; i < slots.size(); i++, z = z->next) {
    Node *a = slots.get(i);
    JType t = g->type(z->type, p);
    types.append(", ").append(CGen::ctype(t));
    if (a == nullptr) {
      parameters.append(", ").append(CGen::declarator(t, String("x") << i));
      values.append(", x").append(i);
      continue;
    }
    String v = g->copy(g->adjust(g->unit(a), Gen::mode(a), z->type, a), a, z->type);
    given.add(CGen::member(t) << String(" = ") << v);
    if (!t.isPrimitive()) {
      pointers.add(given.size());
    }
    values.append(", env->s[").append(given.size()).append("].").append(CGen::member(t));
  }
  int n =
      shape(result, types.toString(), parameters.toString(), values.toString(), given.size() + 1, pointers);
  String env = g->temp(JType::PROC, String("a68_new(mut, &partial_env_") << n << String(")"));
  // Nothing is allocated before the slots are filled: no write barrier.
  g->line(env << String("->s[0].p = ") << proc << String(";"));
  for (int i = 0; i < given.size(); i++) {
    g->line(env << String("->s[") << (i + 1) << String("].") << given.get(i) << String(";"));
  }
  return g->temp(JType::PROC, String("a68_proc(mut, (void *)partial_")
                                  << n << String(", ") << env << String(")"));
}

int PartialCalls::shape(JType result, String types, String parameters, String values, int slots,
                        const List<int> &pointers) {
  String text = String("(a68_mut *mut, a68_obj *env")
                << parameters << String(") {\n") << String("  a68_obj *proc = a68_callee(env->s[0].p);\n")
                << String("  ") << (result == JType::VOID ? "" : "return ") << String("((")
                << CGen::ctype(result) << String(" (*)(a68_mut *, a68_obj *") << types
                << String("))proc->s[0].p)") << String("(mut, proc->s[1].p") << values << String(");\n}\n");
  if (shapes.containsKey(CGen::ctype(result) << text)) {
    return shapes.get(CGen::ctype(result) << text);
  }
  int n = shapes.size();
  shapes.put(CGen::ctype(result) << text, n);
  g->describe(String("partial_env_") << n, slots, pointers, {}, {});
  g->define(String("partial_") << n, CGen::declarator(result, String("partial_") << n) << text);
  return n;
}

}  // namespace a68c
