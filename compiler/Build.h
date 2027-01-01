// The a68c compiler: from a C file to a program or an object file.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "support/String.h"

namespace a68c {

// Calls the C compiler and the linker.  What they need is in the directory
// lib next to the compiler: the headers, and the file config.txt with a word
// and its value in each line.  The runtime, the garbage collector and the
// bundled modules are there once for each variant of the collector, in a
// directory with the name of the variant.
//
//   compiler PATH    the C compiler that the runtime was built with
//   option OPTION    an option for the C compiler
//   collector NAME   a variant of the collector; the first one is the default
//   library FILE     a library in the directory of the variant, in the order
//                    for the linker
//   link OPTION      an option for the linker, after the libraries
//   without MODULE   a bundled module that the runtime does not support yet
class Build {
 public:
  explicit Build(const String &lib) : lib(lib) {}

  // The C compiler to use instead of the one in config.txt.
  String cc;
  // The variant of the garbage collector, or null for the default.
  String collector;
  // The optimization level.
  String level = "-O2";
  // C files, object files, libraries and options for the linker.
  List<String> inputs;
  // Where the C files find their headers.
  List<String> includePaths;

  // Reads config.txt.  False, after a message, if this compiler cannot make
  // programs.
  bool configure();
  // Makes OUTPUT of the C code CODE, whose file gets the name KEEP, or a
  // temporary one if that is null: an object file if OBJECT, else a program.
  // SOURCE is the name of the Algol 68 file without directories and ending.
  // False, after a message, if it fails.
  bool make(const String &code, const String &source, const String &keep, const String &output, bool object);

  // Whether the file NAME is for the C compiler or the linker.
  static bool isInput(const String &name);

 private:
  String lib;
  List<String> options;
  List<String> collectors;
  List<String> libraries;
  List<String> linkOptions;
  List<String> without;

  bool checkCollector();
  bool compile(const String &c, const String &output, bool object);
};

}  // namespace a68c
