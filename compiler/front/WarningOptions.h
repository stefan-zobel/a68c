// The -W options of ga68 on the command line.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// Sets the optional warnings (Options::warnings) from the -W options
// of ga68 as GCC's option handling does (gcc/algol68/lang.opt, common.opt):
//
//
// - -Wscope, -Wvoiding, -Wextensions,
// -Wunused and -Wuninitialized switch one warning on;
// -Wno-<i>name</i> switches it off.
// - -Whidden-declarations=none|prelude|all sets the level of
// the hidden-declarations warning; -Whidden-declarations is
// =prelude, -Wno-hidden-declarations is =none.
// - -Wall switches on -Whidden-declarations=prelude;
// -Wextra switches on -Wextensions, -Wvoiding and
// -Wuninitialized. A warning given by name keeps its setting,
// whatever the order of the options.
// - -Wframe-scope, a warning of a68j that ga68 does not have, is
// on by default; -Wno-frame-scope switches it off. -Wall
// and -Wextra do not change it.
//
//
// Within each kind of option the last one wins. Without options all
// warnings of ga68 are off, as in ga68.
namespace WarningOptions {

// Null if ARG (beginning with -W) is a valid -W option, otherwise the
// message of the error (without the program name).
String check(String arg);
// Applies the -W options ARGS, in the order given, to OPTIONS. Returns
// null, or the message of the error for the first option that is not
// valid (without the program name).
String apply(Options &options, const List<String> &args);

}  // namespace WarningOptions

}  // namespace a68c
