// C++ port of the parts of a68j's Gen.java that the analyses of the C back
// end use: the routines of a program and the owners of its identifiers.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdexcept>

#include "front/Types.h"
#include "mid/Value.h"

namespace a68c {

// Thrown for constructs the back end does not support yet.
struct Unsupported : std::runtime_error {
  Unsupported(Node *p, const String &what);
};

// A fatal error of ga68's lowering pass (fatal_error in a68-low*.cc): the
// message is complete, as GCC prints it.
struct Fatal : std::runtime_error {
  Fatal(Node *p, const String &msg);
};

// An error that the compiler finds while it generates code, where the front
// end has accepted the program (such as a denotation of -fgenie that does
// not fit into its representation): the message has the form of the
// messages of the front end, and the compiler stops with status 1.
struct CompileError : std::runtime_error {
  CompileError(Node *p, const String &msg);
};

// A routine text, or the particular program (node == top).
struct Routine {
  const int id;
  Node *const node;
  Routine *const parent;
  const String method;
  // Frame slots of the captured identifiers declared in this routine.
  Map<Tag *, int> frameSlots;
  bool scheduled = false;
  // For a pseudo-routine (a serial clause with labels, see Capture): the
  // mode of its value.
  Moid *want = nullptr;
  // Whether labels are declared in this routine itself (not in a
  // pseudo-routine).
  bool ownsLabels = false;
  // For a unit of a parallel clause with -fpar-threads: a function run in
  // its own thread.
  bool parUnit = false;
  // For a dynamic part of a format text (-fformats, GenFormats): a function
  // without parameters that yields the value of the unit, of the mode want.
  bool valueUnit = false;

  Routine(int id, Node *node, Routine *parent, String method)
      : id(id), node(node), parent(parent), method(method) {}

  // Whether an invocation of this routine makes its own frame. A routine
  // text without captured identifiers and labels does not: it uses the
  // frame it was called with (its environment).
  bool hasFrame() const {
    return node->attribute != Attribute::ROUTINE_TEXT || !frameSlots.isEmpty() || ownsLabels;
  }

  int depthFrom(Routine *inner) {
    int d = 0;
    for (Routine *r = inner; r != this; r = r->parent) {
      if (r == nullptr) {
        throw std::logic_error("routine not enclosing");
      }
      d++;
    }
    return d;
  }
};

// The state of the analyses of a program: its routines and the owners of
// its symbol tables and identifiers.
class Gen {
 public:
  using Routine = a68c::Routine;
  using Unsupported = a68c::Unsupported;
  using Fatal = a68c::Fatal;
  using CompileError = a68c::CompileError;

  A68 &a68;
  const String sourceFile;

  // Capture analysis results.
  // The descriptions of modes in module keys, per depth (Intrinsics::moduleKey).
  Map<Moid *, List<String>> modeKeys;
  Map<Table *, Routine *> tableOwner;
  // Tags that belong to another routine than the owner of their symbol
  // table (see owner): the FOR identifiers. The front end puts a FOR
  // identifier into the range of the DO part (or of the WHILE part), but the
  // routine of the loop clause stores the counter before each pass through
  // the body. Where the body is a pseudo-routine (a serial clause with
  // labels not evaluated at stack depth 0, see Capture), the pseudo-routine
  // owns the table of the DO part, not the counter.
  Map<Tag *, Routine *> tagOwner;
  Map<Node *, Routine *> routineOf;
  Map<Tag *, Node *> staticProcs;
  Map<Tag *, Node *> javaProcs;
  Map<Tag *, Node *> foreignProcs;
  Set<Tag *> valueConsts;
  List<Routine *> work;
  List<Routine *> routines;

  Set<Tag *> direct;
  Set<Tag *> hoistable;
  Node *moduleDef = nullptr;
  // The public tags of a module, in order.
  List<Tag *> pubTags;
  Node *moduleText = nullptr;

  Gen(A68 &a68, String className, String sourceFile) : a68(a68), sourceFile(sourceFile) {}

  // As a68_get_skip_tree: ga68 has no SKIP value for the modes FILE,
  // CHANNEL, BYTES and LONG BYTES (nor for a structure with a field of such
  // a mode, or a union whose first alternative is one), and stops with a
  // fatal error where its lowering needs one. That is the case for an
  // identity declaration, a LOC variable declaration without rows (a HEAP
  // variable or one with rows is a pointer, whose SKIP value is NIL), a SKIP
  // unit, and the result of a closed, conditional, case or conformity
  // clause. The compiler has representations for these modes, so without
  // this check it would accept the programs. The call sites of ga68 that are
  // not mirrored here (such as formal holes) are rare.
  //
  // As a68_lower_unimplemented: a use of a standard identifier or operator
  // that ga68 declares without a lowering routine (Tag::unimplemented) is a
  // fatal error too, with the message of ga68 without its second sentence,
  // a remark of the author.
  //
  // Both are checked in one walk in tree order before the code is
  // generated, a declaration before the units inside it, so that the first
  // error is the one ga68 reports.
  void checkLowering(Node *p);
  void moduleFrame(Routine *program);
  static Node *findModuleText(Node *p);
  static Node *findModuleDef(Node *p);
  Routine *routineFor(Node *routineText);
  Routine *owner(Tag *t);
  // Whether TAG is defined by the standard environment or an imported module.
  bool isIntrinsic(Tag *t);
  static String where(Node *p);
  static Moid *mode(Node *p);
  static Node *son(Node *p, Attribute a);

 private:
  // Whether T is a standard identifier or operator without a lowerer that
  // the compiler does not implement either.
  bool unimplemented(Tag *t);
  void needSkip(Node *p, Moid *m);
  // The mode within M for which a68_get_skip_tree fails, or null.
  Moid *withoutSkip(Moid *m, int depth);
  // Whether T is one of the SEMA operators LEVEL, UP and DOWN (available
  // with -fpar-threads).
  bool isSemaOperator(Tag *t);
  // Whether T is a standard operator on WORD COMPL that the compiler
  // implements, as for LONG COMPL, which has the same representation. The
  // prelude declares these operators without a lowerer; since commit
  // 4b22e5581, ga68 takes them from the module GNU of libga68, which the
  // compiler does not have. That module has no monadic + and no **, UP and
  // ^ on WORD COMPL, so these stay a fatal error, as in ga68.
  bool isWordComplOperator(Tag *t);
};

}  // namespace a68c
