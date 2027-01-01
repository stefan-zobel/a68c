// Access to files for the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "support/Files.h"

#include <cstdio>
#include <cstdlib>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <climits>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace a68c {
namespace Files {

#ifdef _WIN32

const jchar separatorChar = '\\';

static std::wstring wide(const String &name) {
  std::wstring w;
  for (int i = 0; i < name.length(); i++) {
    w += static_cast<wchar_t>(name.charAt(i));
  }
  return w;
}

static String narrow(const std::wstring &w) {
  std::string s;
  for (wchar_t c : w) {
    s += c < 256 ? static_cast<char>(c) : '?';
  }
  return String(s);
}

bool isValidName(const String &name) {
  for (int i = 0; i < name.length(); i++) {
    jchar c = name.charAt(i);
    if (c < 0x20 || c == '<' || c == '>' || c == '"' || c == '|' || c == '?' || c == '*') {
      return false;
    }
    if (c == ':' && !(i == 1 && CType::isAlpha(name.charAt(0)))) {
      return false;
    }
  }
  return true;
}

static DWORD attributes(const String &name) {
  return isValidName(name) ? GetFileAttributesW(wide(name).c_str()) : INVALID_FILE_ATTRIBUTES;
}

bool exists(const String &name) {
  return attributes(name) != INVALID_FILE_ATTRIBUTES;
}

bool isDirectory(const String &name) {
  DWORD a = attributes(name);
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool isReadable(const String &name) {
  DWORD a = attributes(name);
  if (a == INVALID_FILE_ATTRIBUTES) {
    return false;
  }
  if ((a & FILE_ATTRIBUTE_DIRECTORY) != 0) {
    return true;
  }
  HANDLE h =
      CreateFileW(wide(name).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return false;
  }
  CloseHandle(h);
  return true;
}

bool isAbsolute(const String &name) {
  if (!isValidName(name)) {
    return false;
  }
  auto sep = [&](int i) { return name.charAt(i) == '\\' || name.charAt(i) == '/'; };
  if (name.length() >= 3 && CType::isAlpha(name.charAt(0)) && name.charAt(1) == ':' && sep(2)) {
    return true;
  }
  return name.length() >= 2 && sep(0) && sep(1);
}

static FILE *open(const String &name, const wchar_t *mode) {
  return isValidName(name) ? _wfopen(wide(name).c_str(), mode) : nullptr;
}

String realPath(const String &name) {
  if (!isValidName(name)) {
    return nullptr;
  }
  HANDLE h = CreateFileW(wide(name).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return nullptr;
  }
  std::wstring buf(32768, L'\0');
  DWORD n = GetFinalPathNameByHandleW(h, buf.data(), static_cast<DWORD>(buf.size()), FILE_NAME_NORMALIZED);
  CloseHandle(h);
  if (n == 0 || n >= buf.size()) {
    return nullptr;
  }
  buf.resize(n);
  // The prefix of an extended path: \\?\D:\dir or \\?\UNC\server\share.
  if (buf.rfind(L"\\\\?\\UNC\\", 0) == 0) {
    buf = L"\\\\" + buf.substr(8);
  } else if (buf.rfind(L"\\\\?\\", 0) == 0) {
    buf = buf.substr(4);
  }
  return narrow(buf);
}

String createTemporaryDirectory() {
  std::wstring parent(MAX_PATH + 1, L'\0');
  parent.resize(GetTempPathW(MAX_PATH + 1, parent.data()));
  String start = narrow(parent) << "a68c-" << static_cast<int>(GetCurrentProcessId()) << "-";
  for (int i = 0; i < 1000; i++) {
    String name = start << i;
    if (CreateDirectoryW(wide(name).c_str(), nullptr)) {
      return name;
    }
  }
  return nullptr;
}

void remove(const String &name) {
  DeleteFileW(wide(name).c_str());
}

void removeDirectory(const String &name) {
  RemoveDirectoryW(wide(name).c_str());
}

String homeDirectory() {
  const char *home = std::getenv("HOME");
  if (home == nullptr) {
    home = std::getenv("USERPROFILE");
  }
  return home == nullptr ? String("") : String(std::string(home));
}

String programDirectory() {
  std::wstring buf(32768, L'\0');
  DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
  if (n == 0 || n >= buf.size()) {
    return nullptr;
  }
  buf.resize(n);
  size_t slash = buf.find_last_of(L"\\/");
  return slash == std::wstring::npos ? String(".") : narrow(buf.substr(0, slash));
}

#else

const jchar separatorChar = '/';

bool isValidName(const String &name) {
  return name.indexOf(static_cast<jchar>(0)) < 0;
}

bool exists(const String &name) {
  struct stat st;
  return isValidName(name) && stat(name.str().c_str(), &st) == 0;
}

bool isDirectory(const String &name) {
  struct stat st;
  return isValidName(name) && stat(name.str().c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool isReadable(const String &name) {
  return isValidName(name) && access(name.str().c_str(), R_OK) == 0;
}

bool isAbsolute(const String &name) {
  return isValidName(name) && name.startsWith("/");
}

static FILE *open(const String &name, const char *mode) {
  return isValidName(name) ? std::fopen(name.str().c_str(), mode) : nullptr;
}

String realPath(const String &name) {
  if (!isValidName(name)) {
    return nullptr;
  }
  char *p = realpath(name.str().c_str(), nullptr);
  if (p == nullptr) {
    return nullptr;
  }
  String r = String(std::string(p));
  std::free(p);
  return r;
}

String createTemporaryDirectory() {
  const char *parent = std::getenv("TMPDIR");
  std::string name = std::string(parent == nullptr || *parent == 0 ? "/tmp" : parent) + "/a68c-XXXXXX";
  return mkdtemp(name.data()) == nullptr ? String() : String(name);
}

void remove(const String &name) {
  unlink(name.str().c_str());
}

void removeDirectory(const String &name) {
  rmdir(name.str().c_str());
}

String homeDirectory() {
  const char *home = std::getenv("HOME");
  if (home == nullptr) {
    struct passwd *pw = getpwuid(getuid());
    home = pw == nullptr ? "" : pw->pw_dir;
  }
  return String(std::string(home));
}

#endif

#ifndef _WIN32
String programDirectory() {
#ifdef __APPLE__
  char path[PATH_MAX];
  uint32_t size = sizeof path;
  if (_NSGetExecutablePath(path, &size) != 0) {
    return nullptr;
  }
  String real = realPath(String(std::string(path)));
#else
  String real = realPath("/proc/self/exe");
#endif
  if (real == nullptr) {
    return nullptr;
  }
  int slash = real.lastIndexOf('/');
  return slash < 0 ? String(".") : real.substring(0, slash);
}
#endif

String environment(const char *name) {
  const char *v = std::getenv(name);
  return v == nullptr ? String() : String(std::string(v));
}

bool readAllBytes(const String &name, String &text) {
  if (isDirectory(name)) {
    return false;
  }
#ifdef _WIN32
  FILE *f = open(name, L"rb");
#else
  FILE *f = open(name, "rb");
#endif
  if (f == nullptr) {
    return false;
  }
  std::string s;
  char buf[65536];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
    s.append(buf, n);
  }
  bool ok = !std::ferror(f);
  std::fclose(f);
  if (ok) {
    text = String(s);
  }
  return ok;
}

bool write(const String &name, const String &text) {
#ifdef _WIN32
  FILE *f = open(name, L"wb");
#else
  FILE *f = open(name, "wb");
#endif
  if (f == nullptr) {
    return false;
  }
  bool ok = std::fwrite(text.bytes(), 1, text.length(), f) == static_cast<size_t>(text.length());
  return std::fclose(f) == 0 && ok;
}

}  // namespace Files
}  // namespace a68c
