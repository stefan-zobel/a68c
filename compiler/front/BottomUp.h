// C++ port of a68j's BottomUp.java, itself a port of ga68's
// a68-parser-bottom-up.cc: hand-coded bottom-up parser for Algol 68.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include <functional>

namespace a68c {

// Hand-coded bottom-up parser for Algol 68 (a68-parser-bottom-up.cc).
//
// This is a Mailloux-type parser, in the sense that it scans a "phrase" for
// definitions needed for parsing, and therefore allows for tags to be used
// before they are defined, which gives some freedom in top-down programming.
//
//
//    B. J. Mailloux. On the implementation of Algol 68.
//    Thesis, Universiteit van Amsterdam (Mathematisch Centrum) [1968].
//
//
// Technically, Mailloux's approach renders the two-level grammar LALR.
// This is the bottom-up parser that resolves the structure of the program.
//
// <h2>Thou who adventure here, please read this</h2>
//
// <h3>On parse trees, phrases and branches</h3>
//
// The Algol 68 parser operates on parse trees in which sibling nodes are
// linked together in "phrases" via NEXT and PREVIOUS pointers, and sub-trees
// or "branches" start at SUB pointers. For example, in the parse tree
//
//
//     a
//     |
//     b - c - d - e
//         |
//         f - g - h - i
//                     |
//                     j
//
//
// 'a' is the root of the tree.
// 'a', 'b - c - d - e', 'f - g - h -i' and 'j' are phrases.
// 'a', 'c' and 'i' introduce branches to sub trees via their SUB pointer.
//
// <h3>From the scanner to the bottom-up parser</h3>
//
// The lexical analyzer transforms the textual input programs into a single
// phrase with all the tokens. For example, the program text
//
//
//    begin if A then B fi;
//          C
//    end;
//    D
//
//
// will be turned by the lexical analyzer into the following parse tree,
// which in fact is a list conforming a single phrase:
//
//
//   begin - if - A - then - B - fi - semi - C - end - semi - D
//
//
// This parse tree is then handed over to the top-down parser, which provides
// some initial structure and turns the single phrase into an actual tree:
//
//
//   begin - semi - D
//     |
//   begin - if - then - fi - end - semi - C - end
//            |    |
//            |   then - B
//           if - A
//
//
// Note how branches have been created for the closed clause and for the
// different parts of the conditional clause. The same would have happened for
// loop parts and case parts as well, but it is important to note that the role
// of the top-down parser doesn't handle the conditional, loop or case clauses
// themselves: it just branches the parts of these clauses that introduce
// ranges. Taking care of structuring the clauses is precisely the main role of
// the bottom-up parser.
//
// <h3>The bottom-up parser</h3>
//
// The bottom-up parser is given a parse tree like the one above, partially
// structured in phrases by the top-down parser. The bottom-up parser then
// proceeds from the root-node using two basic operations:
//
//
// - reduce a phrase, implemented by 'reduce'.
// - reduce a sub-phrase starting at a branch, implemented by
// 'reduce_branch'.
//
//
// <h2>Porting notes</h2>
//
// - The C setjmp/longjmp on A68_PARSER (bottom_up_crash_exit)
// is replaced by CrashExit, thrown at the longjmp and caught in
// bottomUpParser.
// - The variadic attribute list of reduce becomes Java varargs: the
// result attribute is a separate parameter, the matched attributes are
// Attributes or Parser::not for C's negated -ATTR; the
// terminating STOP is omitted. NO_NOTE and NO_TICK are null.
// - bool siga variables whose address is passed to reduce
// are boolean[1].
//
namespace BottomUp {

// longjmp (A68_PARSER (bottom_up_crash_exit), 1).
struct CrashExit : std::exception {
  CrashExit() {}
};

// A "noting" function passed to reduce: C's void (*a) (NODE_T *).
using Note = std::function<void(A68 &a68, Node *p)>;

// Maximum number of errors the bottom-up parser will try to recover from
// and save diagnostics for.
inline const int MAX_ERRORS = 5;
// a68.h: MAX_PRIORITY.
inline const int MAX_PRIORITY = 9;
// reduce_particular_program: reduce a particular program.
void reduceParticularProgram(A68 &a68, Node *p);
// reduce_prelude_packet: reduce a prelude packet.
void reducePreludePacket(A68 &a68, Node *p);
// a68_bottom_up_parser: driver for the bottom-up parser.
void bottomUpParser(A68 &a68, Node *p);
// a68_bottom_up_error_check: driver for a posteriori error checking.
void bottomUpErrorCheck(A68 &a68, Node *p);
// a68_rearrange_goto_less_jumps: transfer IDENTIFIER to JUMP where appropriate.
void rearrangeGotoLessJumps(A68 &a68, Node *p);

}  // namespace BottomUp

}  // namespace a68c
