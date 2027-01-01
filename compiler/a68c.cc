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

using namespace a68c;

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
  if (!args.isEmpty() && args.get(0).equals("--dump-tokens")) {
    args.removeAt(0);
    return tokenDump(args);
  }
  std::fputs("usage: a68c [options] file.a68 -o file.c\n", stderr);
  return 2;
}
