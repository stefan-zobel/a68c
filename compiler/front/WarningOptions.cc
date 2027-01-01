// The -W options of ga68 on the command line.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/WarningOptions.h"

#include "front/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

namespace WarningOptions {

static void set(Options &options, Warn w, bool on);

// Null if ARG (beginning with -W) is a valid -W option, otherwise the
// message of the error (without the program name).
String check(String arg) {
  Options scratch;
  return WarningOptions::apply(scratch, List<String>{arg});
}

// Applies the -W options ARGS, in the order given, to OPTIONS. Returns
// null, or the message of the error for the first option that is not
// valid (without the program name).
String apply(Options &options, const List<String> &args) {
  Map<Warn, bool> named;
  // The level of -Whidden-declarations, or -1 if the option is not given.
  int hidden = -1;
  bool all = false;
  bool extra = false;
  for (String arg : args) {
    if (arg.equals("-W")) {
      // The old name of -Wextra (common.opt).
      extra = true;
      continue;
    }
    String name = arg.substring(2);
    if (name.startsWith("hidden-declarations=")) {
      String level = name.substring(String("hidden-declarations=").length());
      if (level.equals("none")) {
        hidden = 0;
      } else if (level.equals("prelude")) {
        hidden = 1;
      } else if (level.equals("all")) {
        hidden = 2;
      } else {
        // The message of ga68, with its spelling of the option.
        return String("argument '") << level << String("' to '-Whidden-declaration' not recognized");
      }
      continue;
    }
    bool on = !name.startsWith("no-");
    if (!on) {
      name = name.substring(3);
    }
    if (name.equals("all")) {
      all = on;
    } else if (name.equals("extra")) {
      extra = on;
    } else if (name.equals("scope")) {
      named.put(Warn::SCOPE, on);
    } else if (name.equals("voiding")) {
      named.put(Warn::VOIDING, on);
    } else if (name.equals("extensions")) {
      named.put(Warn::EXTENSIONS, on);
    } else if (name.equals("unused")) {
      named.put(Warn::UNUSED, on);
    } else if (name.equals("uninitialized")) {
      named.put(Warn::UNINITIALIZED, on);
    } else if (name.equals("frame-scope")) {
      named.put(Warn::FRAME_SCOPE, on);
    } else if (name.equals("hidden-declarations")) {
      hidden = on ? 1 : 0;
    } else {
      return String("unrecognized command-line option '") << arg << String("'");
    }
  }
  set(options, Warn::SCOPE, named.getOrDefault(Warn::SCOPE, false));
  set(options, Warn::UNUSED, named.getOrDefault(Warn::UNUSED, false));
  set(options, Warn::EXTENSIONS, named.getOrDefault(Warn::EXTENSIONS, extra));
  set(options, Warn::VOIDING, named.getOrDefault(Warn::VOIDING, extra));
  set(options, Warn::UNINITIALIZED, named.getOrDefault(Warn::UNINITIALIZED, extra));
  set(options, Warn::FRAME_SCOPE, named.getOrDefault(Warn::FRAME_SCOPE, true));
  int level = hidden >= 0 ? hidden : all ? 1 : 0;
  options.hiddenDeclarations = level;
  set(options, Warn::HIDDEN_DECLARATIONS, level > 0);
  return nullptr;
}

static void set(Options &options, Warn w, bool on) {
  options.enable(w, on);
}

}  // namespace WarningOptions
}  // namespace a68c
