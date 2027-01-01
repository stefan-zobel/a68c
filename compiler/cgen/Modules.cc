// a68c C backend: modules.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/Modules.h"

#include "front/All.h"
#include "support/Sha256.h"
#include "support/Utf8.h"
#include "mid/All.h"
#include "cgen/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;
using enum JType::Kind;

// The modules whose public procedures and operators get the position of
// their call, for the errors that the functions of the runtime report.
static const Set<String> WITH_POSITION = {"LISTS", "HASHMAPS", "FILES", "REGEX", "TIMES"};

Modules::Modules(CGen *g) : g(g) {}

// The names of the modules whose functions the generated code calls, in alphabetical order.
List<String> Modules::used() {
  List<String> names = usedModules.items();
  std::sort(names.begin(), names.end(), [](const String &a, const String &b) { return a.compareTo(b) < 0; });
  return names;
}

bool Modules::takesPosition(String module) {
  return WITH_POSITION.contains(module);
}

// Whether the function of R has parameters for the position of the call.
bool Modules::takesPosition(Routine *r) {
  if (r->node->attribute != Attribute::ROUTINE_TEXT || g->facts->moduleClause() == nullptr) {
    return false;
  }
  if (!takesPosition(moduleName(g->a68.job.topNode))) {
    return false;
  }
  if (r->parent != g->facts->program()) {
    throw Unsupported(r->node, "an inner procedure in this module");
  }
  return true;
}

// ------------------------------------------------------------------
// Programs that use a module.
// ------------------------------------------------------------------

// The C function of the public procedure or operator T, which is declared if it is not yet.
String Modules::function(Tag *t, Node *at) {
  g->runtimeCalls->checkAvailable(t, at);
  usedModules.add(t->moif->name);
  g->external(signature(t, t->moif->name, at));
  return name(t, t->moif->name);
}

// The C function that yields the value of the public tag T, which is declared if it is not yet.
String Modules::value(Tag *t, Node *at) {
  g->runtimeCalls->checkAvailable(t, at);
  usedModules.add(t->moif->name);
  g->external(valueSignature(t, t->moif->name, at));
  return name(t, t->moif->name) << String("_v");
}

String Modules::name(Tag *t, String module) {
  String key = g->facts->moduleKey(t);
  String sha = sha256(Utf8::fromLatin1(key));
  String mangled = Facts::mangle(Facts::name(t));
  StringBuilder plain;
  for (int i = 0; i < mangled.length(); i++) {
    jchar c = mangled.charAt(i);
    plain.append(CType::isAlpha(c) || CType::isDigit(c) ? c : static_cast<jchar>('_'));
  }
  return String("a68m_") << module << String("_") << plain.toString() << String("_")
                         << hex(sha.substring(0, 8));
}

String Modules::signature(Tag *t, String module, Node *at) {
  StringBuilder sb = StringBuilder(CGen::declarator(g->type(JType::base(t->type)->sub, at), name(t, module)))
                         .append("(a68_mut *mut");
  int i = 0;
  for (Pack *z = JType::base(t->type)->pack; z != nullptr; z = z->next) {
    sb.append(", ").append(CGen::declarator(g->type(z->type, at), String("p") << i++));
  }
  return sb.append(takesPosition(module) ? ", const char *file, int line)" : ")").toString();
}

String Modules::valueSignature(Tag *t, String module, Node *at) {
  return CGen::declarator(g->type(t->type, at), name(t, module) << String("_v")) << String("(a68_mut *mut)");
}

// ------------------------------------------------------------------
// The module itself.
// ------------------------------------------------------------------

// The functions that every module has, for one whose declarations are
// elaborated by the text BODY. The prelude, called where the module is
// accessed, elaborates it for the first of the accesses that are active,
// after the text BEFORE, the preludes of the modules that it accesses.
// The postlude, called when an access ends, executes the text AFTER for
// the last of them. The declarations can be used after that too; a module
// that is used without an access is elaborated then.
String Modules::elaboration(String module, String body, String before, String after) {
  return String("static a68_obj *elaborate(a68_mut *mut) {\n")
         << body << String("}\n\n")
         << String("/* The collector finds the frame here and does not move it. */\n")
         << String("static a68_obj *module_frame;\n") << String("static int64_t accesses;\n\n")
         << lude(module, true) << String(" {\n") << String("  a68_enter_module(mut);\n")
         << String("  if (++accesses == 1) {\n") << before << String("    module_frame = elaborate(mut);\n")
         << String("  }\n") << String("  a68_leave_module();\n") << String("}\n\n") << lude(module, false)
         << String(" {\n") << String("  a68_enter_module(mut);\n") << String("  if (--accesses == 0) {\n")
         << after << String("  }\n") << String("  a68_leave_module();\n") << String("}\n\n")
         << String("static a68_obj *module(a68_mut *mut) {\n")
         << String("  if (A68_UNLIKELY(!module_frame))\n") << String("    a68m_") << module
         << String("_prelude(mut);\n") << String("  return module_frame;\n") << String("}\n");
}

String Modules::lude(String module, bool prelude) {
  return String("void a68m_") << module << (prelude ? "_prelude" : "_postlude") << String("(a68_mut *mut)");
}

// Call the preludes or the postludes of the modules named in P and its
// siblings, as GenClauses#revelationLudes: those of access clauses in the
// controlled clause too.
void Modules::ludes(Node *p, bool prelude) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute != Attribute::MODULE_INDICANT) {
      ludes(p->sub, prelude);
      continue;
    }
    String module = g->facts->moduleOf(p);
    if (module != nullptr) {
      usedModules.add(module);
      g->external(lude(module, prelude));
      g->line(String("a68m_") << module << (prelude ? "_prelude" : "_postlude") << String("(mut);"));
    }
  }
}

// The functions for the public tag T of the module that is being compiled.
String Modules::entries(Tag *t, Node *at) {
  String module = moduleName(g->a68.job.topNode);
  JType type = g->type(t->type, at);
  Node *text = g->facts->staticProc(t);
  Routine *r = text == nullptr ? nullptr : g->routineFor(text);
  StringBuilder sb = StringBuilder("\n").append(valueSignature(t, module, at)).append(" {\n  ");
  bool position = r != nullptr && takesPosition(r);
  Node *hole = g->facts->javaProc(t);
  String math = hole == nullptr ? nullptr : g->runtimeCalls->mathCaller(hole);
  String runtime = hole == nullptr || math != nullptr ? nullptr : g->runtimeCalls->function(hole);
  if (math != nullptr) {
    sb.append("return a68_proc(mut, (void *)").append(math).append(", 0);\n}\n");
  } else if (runtime != nullptr) {
    sb.append("return a68_proc(mut, (void *)").append(name(t, module)).append("_f, 0);\n}\n");
  } else if (r != nullptr) {
    sb.append("return a68_proc(mut, (void *)")
        .append(CGen::function(r))
        .append(position ? "_v" : "")
        .append(", module(mut));\n}\n");
  } else {
    sb.append("return module(mut)->s[")
        .append(g->facts->frameSlot(t) + 1)
        .append("].")
        .append(CGen::member(type))
        .append(";\n}\n");
  }
  if (type != JType::PROC) {
    return sb.toString();
  }
  JType result = g->type(JType::base(t->type)->sub, at);
  StringBuilder values;
  StringBuilder parameters;
  StringBuilder types = StringBuilder(CGen::ctype(result)).append(" (*)(a68_mut *, a68_obj *");
  int i = 0;
  for (Pack *z = JType::base(t->type)->pack; z != nullptr; z = z->next) {
    parameters.append(", ").append(CGen::declarator(g->type(z->type, at), String("p") << i));
    values.append(", p").append(i++);
    types.append(", ").append(CGen::ctype(g->type(z->type, at)));
  }
  if (position) {
    // As a value it cannot know the position of its calls.
    String f = CGen::function(r);
    sb.insert(0, String("\nstatic ") << CGen::declarator(result, f << String("_v"))
                                     << String("(a68_mut *mut, a68_obj *env") << parameters
                                     << String(") {\n  ") << (result == JType::VOID ? "" : "return ") << f
                                     << String("(mut, env") << values << String(", ") << g->where(text)
                                     << String(");\n}\n"));
    values.append(", file, line");
  }
  if (runtime != nullptr) {
    sb.insert(0, String("\nstatic ") << CGen::declarator(result, name(t, module) << String("_f"))
                                     << String("(a68_mut *mut, a68_obj *env") << parameters
                                     << String(") {\n  ") << (result == JType::VOID ? "" : "return ")
                                     << runtime << String("(mut") << values << String(", ") << g->where(hole)
                                     << String(");\n}\n"));
  }
  sb.append('\n').append(signature(t, module, at)).append(" {\n");
  String call;
  if (math != nullptr) {
    call = math << String("(mut, 0") << values << String(")");
  } else if (runtime != nullptr) {
    call =
        runtime << String("(mut") << values
                << (takesPosition(module) ? ", file, line)" : String(", ") << g->where(hole) << String(")"));
  } else if (r != nullptr) {
    call = CGen::function(r) << String("(mut, module(mut)") << values << String(")");
  } else {
    sb.append("  a68_obj *proc = a68_callee(").append(name(t, module)).append("_v(mut));\n");
    call = String("((") << types << String("))proc->s[0].p)(mut, proc->s[1].p") << values << String(")");
  }
  return sb.append(result == JType::VOID ? "  " : "  return ").append(call).append(";\n}\n").toString();
}

// The name of the module that is defined below P.
String Modules::moduleName(Node *p) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute == Attribute::DEFINING_MODULE_INDICANT) {
      return p->symbol().toUpperCase();
    }
    String n = p->attribute == Attribute::DEF_PART ? nullptr : moduleName(p->sub);
    if (n != nullptr) {
      return n;
    }
  }
  return nullptr;
}

}  // namespace a68c
