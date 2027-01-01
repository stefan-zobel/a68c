// C++ port of the analysis of a68j's GenFormats.java: the text and the
// dynamic parts of a format text (-fformats).
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

namespace GenFormats {

// The text of a format text (in UTF-8) and its dynamic parts: the nodes
// whose functions yield INT and FORMAT, by index - 1. Each node is the
// clause or unit that the function elaborates.
struct Parts {
  String text;
  List<Node *> ints;
  List<Node *> formats;

  bool dynamic() const { return !ints.isEmpty() || !formats.isEmpty(); }
};

// The parts of the format text P; Capture and the code generator use the
// same.
Parts parts(Gen *g, Node *p);

}  // namespace GenFormats

}  // namespace a68c
