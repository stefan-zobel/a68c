// The a68c compiler: from an Algol 68 program to a C file.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Compile.h"

#include <cstdio>

#include "cgen/All.h"
#include "front/All.h"
#include "genie/Rewrite.h"
#include "mid/All.h"
#include "support/Files.h"

namespace a68c {

// The text S with a newline on the standard error output.
static void errorLine(const String &s) {
  std::fwrite(s.bytes(), 1, s.length(), stderr);
  std::fputc('\n', stderr);
}

static void diagnostics(A68 &a68) {
  for (const Diagnostic &d : a68.diagnostics->messages()) {
    errorLine(d.toString());
  }
}

// Use the MAP from modules to file names, which comes from WHERE.
static bool moduleMap(A68 &a68, String map, String where) {
  Ref<String> message = box<String>(nullptr);
  if (Imports::processModuleMap(a68, map, message)) {
    return true;
  }
  errorLine(String("a68c: error: ") << where << ": " << message.get());
  return false;
}

// The directory with the export data of the standard prelude and of the
// modules that come with the compiler: the environment variable A68C_LIB,
// or the directory lib next to the program.
static String bundledLibDir() {
  String lib = Files::environment("A68C_LIB");
  if (lib != nullptr) {
    return lib;
  }
  String dir = Files::programDirectory();
  return dir == nullptr ? String(".") : dir << "/lib";
}

// The name of FILE without its directories and without the ending .a68.
static String baseName(String file) {
  int slash = file.lastIndexOf('/');
  if (Files::separatorChar == '\\') {
    slash = std::max(slash, file.lastIndexOf('\\'));
  }
  String name = file.substring(slash + 1);
  return name.endsWith(".a68") ? name.substring(0, name.length() - 4) : name;
}

int compile(const List<String> &args) {
  A68 a68;
  String file;
  String output;
  String exports;
  bool supper = false;
  // Only the export data of a module is written (-fexports-only, which the
  // compiler in Java does not have): for the modules that come with the
  // compiler, also those that the runtime has no functions for yet.
  bool exportsOnly = false;
  for (int i = 0; i < args.size(); i++) {
    String arg = args.get(i);
    if (arg.equals("-fstropping=upper")) {
      a68.options().stropping = Stropping::UPPER;
    } else if (arg.equals("-fstropping=supper")) {
      a68.options().stropping = Stropping::SUPPER;
      supper = true;
    } else if (arg.equals("-std=algol68")) {
      a68.options().strict = true;
    } else if (arg.equals("-std=gnu68")) {
      a68.options().strict = false;
    } else if (arg.equals("-fbrackets")) {
      a68.options().brackets = true;
    } else if (arg.equals("-fformats")) {
      a68.options().formats = true;
    } else if (arg.equals("-fgenie")) {
      a68.options().genie = true;
    } else if (arg.equals("-fpar-threads")) {
      a68.options().parThreads = true;
    } else if (arg.equals("-fno-par-threads")) {
      a68.options().parThreads = false;
    } else if (arg.equals("-fassert")) {
      a68.options().assertions = true;
    } else if (arg.equals("-fbuilding-libga68")) {
      a68.options().buildingLibga68 = true;
    } else if (arg.equals("-fexports-only")) {
      exportsOnly = true;
    } else if (arg.equals("-fno-assert")) {
      a68.options().assertions = false;
    } else if (arg.equals("-o") && i + 1 < args.size()) {
      output = args.get(++i);
    } else if (arg.equals("-d") && i + 1 < args.size()) {
      exports = args.get(++i);
    } else if (arg.startsWith("-I") && arg.length() > 2) {
      a68.includePaths.add(arg.substring(2));
    } else if (arg.startsWith("-fmodules-map=")) {
      if (!moduleMap(a68, arg.substring(String("-fmodules-map=").length()), "-fmodules-map")) {
        return 1;
      }
    } else if (arg.startsWith("-fmodules-map-file=")) {
      String map = arg.substring(String("-fmodules-map-file=").length());
      String text;
      if (!Files::readAllBytes(map, text)) {
        errorLine(String("a68c: error: cannot read ") << map);
        return 1;
      }
      if (!moduleMap(a68, text, map)) {
        return 1;
      }
    } else if (arg.startsWith("-")) {
      errorLine(String("a68c: error: unrecognized command-line option '") << arg << "'");
      return 1;
    } else {
      file = arg;
    }
  }
  if (a68.options().genie) {
    if (supper) {
      errorLine("a68c: error: '-fgenie' is incompatible with '-fstropping=supper'");
      return 1;
    }
    a68.options().stropping = Stropping::UPPER;
    a68.options().formats = true;
    a68.sourceFilter = genieRewrite();
    if (a68.sourceFilter == nullptr) {
      errorLine(
          "a68c: error: '-fgenie' is not available: the compiler was built without the format rewrite tool");
      return 1;
    }
  }
  if (exportsOnly ? file == nullptr || exports == nullptr : file == nullptr || output == nullptr) {
    errorLine("usage: a68c [options] file.a68 -o file.c");
    return 2;
  }
  try {
    a68.importPaths.addAll(a68.includePaths);
    a68.importPaths.add(bundledLibDir());
    ParserDriver::parse(a68, file);
    diagnostics(a68);
    if (a68.job.errorCount != 0) {
      return 1;
    }
    String data = exports == nullptr ? String() : Exports::doExports(a68, a68.job.topNode);
    if (!exportsOnly) {
      String code = CGen(a68, file).compile();
      if (!Files::write(output, code)) {
        errorLine(String("a68c: fatal error: cannot write ") << output);
        return 1;
      }
    }
    if (data != nullptr) {
      String name = exports << "/" << baseName(file) << ".m68";
      if (!Files::write(name, data)) {
        errorLine(String("a68c: fatal error: cannot write ") << name);
        return 1;
      }
    }
    return 0;
  } catch (const ScanError &) {
    diagnostics(a68);
    return 1;
  } catch (const CompileError &e) {
    errorLine(e.what());
    return 1;
  } catch (const Fatal &e) {
    errorLine(e.what());
    errorLine("compilation terminated.");
    return 1;
  } catch (const Unsupported &e) {
    errorLine(e.what());
    return 3;
  } catch (const UnsupportedOperation &e) {
    errorLine(e.what());
    return 3;
  }
}

}  // namespace a68c
