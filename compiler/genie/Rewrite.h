// The rewrite of programs for Algol 68 Genie (-fgenie).
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Types.h"

namespace a68c {

// The rewrite of each source file of a program for Algol 68 Genie, which
// leaves the format texts to the front end, or null if the compiler was
// built without the format rewrite tool.
//
// The tool is the Algol 68 program tools/formats/rewrite.a68 with the
// prologue tools/formats/rewrite-fgenie.a68.  The build compiles it with a
// first compiler that has no -fgenie and links it into this one; its
// procedure genie rewrite (text, upper stropping, for genie, keep format
// texts) is called here, without a process of its own.  It yields the
// rewritten text, or REPR 0, the line, ":" and the message of an error.
//
// The tool keeps the lines of the text.  A CR before LF is dropped first:
// the scanner drops it anyway, and the tool would put it into the string
// that replaces a format text spread over several lines.  A run-time error
// in the tool itself, which would be a defect of the tool, ends the
// compiler with exit status 134, as it ends any program.
SourceFilter *genieRewrite();

}  // namespace a68c
