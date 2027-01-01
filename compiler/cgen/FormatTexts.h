// a68c C backend: format texts (-fformats).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"
#include "mid/Facts.h"
#include "cgen/Forward.h"

namespace a68c {

// Format texts, with -fformats. As in the JVM back end, a format text becomes
// a call of gfmt or gfmtd of the module Genie_Formats, which
// parses the text when the program runs.
//
// Each dynamic part, such as k in $n(k)d$, is a function of its own
// without parameters. The two procedures that gfmtd takes yield the
// dynamic part with a given index; their environment is the frame of the
// routine that the format text is in. So a dynamic part is elaborated each
// time the format uses it.
class FormatTexts {
 public:
  CGen *g = nullptr;
  int count = 0;
  FormatTexts(CGen *g);
  // The FORMAT_TEXT P.
  String formatText(Node *p);
  // The procedure that yields the value, of mode M, of the part with a given index from 1.
  String procedure(const List<Node *> &parts, Moid *m, Node *at);
  // The value of the function R of a dynamic part. A parameter of g that is
  // a clause yielding a row, as in g(c | 6 | 7), is its only element.
  String part(Routine *r);
};

}  // namespace a68c
