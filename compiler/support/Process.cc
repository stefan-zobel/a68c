// Running other programs for the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "support/Process.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <spawn.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <crt_externs.h>
#else
extern "C" char **environ;
#endif
#endif

namespace a68c {
namespace Process {

#ifdef _WIN32

static std::wstring wide(const String &s) {
  std::wstring w;
  for (int i = 0; i < s.length(); i++) {
    w += static_cast<wchar_t>(s.charAt(i));
  }
  return w;
}

// Adds ARG to the command LINE in such a way that the program gets it back as
// one argument: backslashes are only special before a quote.
static void addArgument(std::wstring &line, const std::wstring &arg) {
  if (!line.empty()) {
    line += L' ';
  }
  if (!arg.empty() && arg.find_first_of(L" \t\"") == std::wstring::npos) {
    line += arg;
    return;
  }
  line += L'"';
  size_t backslashes = 0;
  for (wchar_t c : arg) {
    if (c == L'\\') {
      backslashes++;
      continue;
    }
    line.append(c == L'"' ? 2 * backslashes + 1 : backslashes, L'\\');
    backslashes = 0;
    line += c;
  }
  line.append(2 * backslashes, L'\\');
  line += L'"';
}

int run(const List<String> &command) {
  std::wstring line;
  for (int i = 0; i < command.size(); i++) {
    addArgument(line, wide(command.get(i)));
  }
  STARTUPINFOW startup = {};
  startup.cb = sizeof startup;
  PROCESS_INFORMATION process = {};
  if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup,
                      &process)) {
    return -1;
  }
  CloseHandle(process.hThread);
  DWORD status = 1;
  WaitForSingleObject(process.hProcess, INFINITE);
  GetExitCodeProcess(process.hProcess, &status);
  CloseHandle(process.hProcess);
  return status > 0x7fffffff ? -1 : static_cast<int>(status);
}

// GCC needs the libraries in its own directory, which need not be in the
// search path.
void prepareFor(const String &cc) {
  int slash = std::max(cc.lastIndexOf('/'), cc.lastIndexOf('\\'));
  if (slash < 0) {
    return;
  }
  std::wstring path = wide(cc.substring(0, slash)).append(L";");
  DWORD size = GetEnvironmentVariableW(L"PATH", nullptr, 0);
  if (size > 0) {
    std::wstring old(size, L'\0');
    old.resize(GetEnvironmentVariableW(L"PATH", old.data(), size));
    path += old;
  }
  SetEnvironmentVariableW(L"PATH", path.c_str());
}

#else

int run(const List<String> &command) {
  std::vector<std::string> words;
  for (int i = 0; i < command.size(); i++) {
    words.push_back(command.get(i).str());
  }
  std::vector<char *> argv;
  for (std::string &w : words) {
    argv.push_back(w.data());
  }
  argv.push_back(nullptr);
#ifdef __APPLE__
  char **environment = *_NSGetEnviron();
#else
  char **environment = environ;
#endif
  pid_t pid;
  if (posix_spawnp(&pid, argv[0], nullptr, nullptr, argv.data(), environment) != 0) {
    return -1;
  }
  int status;
  while (waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR) {
      return -1;
    }
  }
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

void prepareFor([[maybe_unused]] const String &cc) {
#ifdef __APPLE__
  // CMake may name the compiler itself, which does not look for the headers
  // of the system as the command cc does.
  if (std::getenv("SDKROOT") != nullptr) {
    return;
  }
  FILE *f = popen("xcrun --show-sdk-path 2>/dev/null", "r");
  if (f == nullptr) {
    return;
  }
  std::string sdk;
  for (int c; (c = std::fgetc(f)) != EOF && c != '\n';) {
    sdk += static_cast<char>(c);
  }
  if (pclose(f) == 0 && !sdk.empty()) {
    setenv("SDKROOT", sdk.c_str(), 1);
  }
#endif
}

#endif

}  // namespace Process
}  // namespace a68c
