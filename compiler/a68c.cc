// The a68c compiler: the command line.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>
#include <string>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "Dump.h"
#include "support/Stack.h"

using namespace a68c;

// The work of the compiler for the arguments ARGS; the exit status.
static int run(List<String> args) {
  if (!args.isEmpty() && args.get(0).equals("--dump-tokens")) {
    args.removeAt(0);
    return tokenDump(args);
  }
  if (!args.isEmpty() && (args.get(0).equals("--dump-syntax") || args.get(0).equals("--dump-semantic"))) {
    bool semantic = args.get(0).equals("--dump-semantic");
    args.removeAt(0);
    return syntaxDump(args, semantic);
  }
  std::fputs("usage: a68c [options] file.a68 -o file.c\n", stderr);
  return 2;
}

int main(int argc, char **argv) {
#ifdef _WIN32
  // The outputs are bytes: no line ends with a carriage return.
  _setmode(_fileno(stdout), _O_BINARY);
  _setmode(_fileno(stderr), _O_BINARY);
#endif
  List<String> args;
  for (int i = 1; i < argc; i++) {
    args.add(String(std::string(argv[i])));
  }
  // The front end recurses deeply.
  return runWithStack(size_t(512) << 20, [&] { return run(args); });
}
