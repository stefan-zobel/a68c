// The a68c compiler: from a C file to a program or an object file.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Build.h"

#include <cstdio>

#include "support/Files.h"
#include "support/Process.h"

namespace a68c {

static bool error(const String &message) {
  std::string line = "a68c: error: " + message.str() + "\n";
  std::fwrite(line.data(), 1, line.size(), stderr);
  return false;
}

bool Build::isInput(const String &name) {
  String s = name.toLowerCase();
  for (const char *ending : {".c", ".o", ".obj", ".a", ".lib", ".so", ".dylib", ".dll"}) {
    if (s.endsWith(ending)) {
      return true;
    }
  }
  return s.contains(".so.");
}

bool Build::configure() {
  String text;
  if (!Files::readAllBytes(lib << "/config.txt", text)) {
    return error("this compiler was built without the runtime and can only write C code (-o file.c)");
  }
  String compiler;
  for (int at = 0; at < text.length();) {
    int end = text.indexOf('\n', at);
    String line = text.substring(at, end < 0 ? text.length() : end).trim();
    at = end < 0 ? text.length() : end + 1;
    int space = line.indexOf(' ');
    if (space < 0) {
      continue;
    }
    String word = line.substring(0, space);
    String value = line.substring(space + 1);
    if (word.equals("compiler")) {
      compiler = value;
    } else if (word.equals("option")) {
      options.add(value);
    } else if (word.equals("library")) {
      libraries.add(lib << "/" << value);
    } else if (word.equals("link")) {
      linkOptions.add(value);
    } else if (word.equals("without")) {
      without.add(value);
    }
  }
  if (cc == nullptr) {
    cc = compiler;
  }
  return true;
}

bool Build::compile(const String &c, const String &output, bool object) {
  List<String> command = {cc, level};
  command.addAll(options);
  command.add(String("-I") << lib << "/include");
  if (object) {
    command.add("-c");
    command.add(c);
  } else {
    for (const String &path : includePaths) {
      command.add(String("-I") << path);
    }
    command.add(c);
    command.addAll(inputs);
    command.addAll(libraries);
    command.addAll(linkOptions);
  }
  command.add("-o");
  command.add(output);
  Process::prepareFor(cc);
  int status = Process::run(command);
  if (status == -1) {
    return error(String("cannot run the C compiler '") << cc << "'; the option --cc selects another one");
  }
  return status == 0 || error(String("the C compiler could not make '") << output << "'");
}

bool Build::make(const String &code, const String &source, const String &keep, const String &output,
                 bool object) {
  for (const String &name : without) {
    if (code.contains(String("/* Uses the module ") << name << ". */")) {
      return error(String("the module '") << name << "' is not supported yet");
    }
  }
  String directory;
  String c = keep;
  if (keep == nullptr) {
    directory = Files::createTemporaryDirectory();
    if (directory == nullptr) {
      return error("cannot create a temporary directory");
    }
    c = directory << "/" << source << ".c";
  }
  bool ok = Files::write(c, code) ? compile(c, output, object) : error(String("cannot write ") << c);
  if (directory != nullptr) {
    Files::remove(c);
    Files::removeDirectory(directory);
  }
  return ok;
}

}  // namespace a68c
