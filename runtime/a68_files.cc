// a68c runtime of the C back end: the files of the module Files.
//
// Copyright (C) 2026 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later WITH GCC-exception-3.1
//
// This file is part of a68c. It is licensed under the GNU General Public
// License, version 3 or later. Under Section 7 of GPL version 3, you are
// granted additional permissions described in the GCC Runtime Library
// Exception, version 3.1, as published by the Free Software Foundation; see
// the files COPYING and COPYING.RUNTIME.
//
// Additional permission under GNU GPL version 3 section 7: for this file, a
// Compilation Process done with a68c, alone or with other GPL-compatible
// software, is an Eligible Compilation Process in the sense of the GCC
// Runtime Library Exception, version 3.1.

// The module Files (backend/lib/files.a68), as a68j.jlib.Filesystem.
//
// The functions of the system get paths of type Name, in UTF-16 on Windows
// and in bytes elsewhere.  Everything that waits for the system runs while the
// thread is inactive for the collector: it works on copies of the strings and
// does not use the heap.
//
// The queries yield false, 0 or nothing for a file that does not exist.  Every
// other failure is a runtime error at the position of the call.

#include "a68.h"
#include "a68_collections.h"
#include "a68_io.h"
#include "a68_text.h"
#include "a68_threads.h"

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <wchar.h>
#else
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

using namespace a68;

namespace {

// ---------------------------------------------------------------------------
// Memory outside the heap.
// ---------------------------------------------------------------------------

// Characters or bytes that grow at the end.
template <typename T>
class Buffer {
 public:
  Buffer() = default;
  ~Buffer() { std::free(data); }
  Buffer(const Buffer &) = delete;
  Buffer &operator=(const Buffer &) = delete;

  // Make room for N more items; the place for them.
  T *extend(size_t n) {
    if (size + n > room_)
      data = grow<T>(data, room_ = (size + n) * 2);
    return data + size;
  }
  void append(const T *items, size_t n) {
    if (n)
      std::memcpy(extend(n), items, n * sizeof(T));
    size += n;
  }
  void append(T item) { append(&item, 1); }
  // A zero after the end, which is not counted.
  T *terminated() {
    *extend(1) = 0;
    return data;
  }

  T *data = nullptr;
  size_t size = 0;

 private:
  size_t room_ = 0;
};

using Text = Buffer<char>;

void append(Text &to, const char *text) { to.append(text, std::strlen(text)); }

// Call F, which can wait for the system and does not use the heap.
template <typename F>
void outside(a68_mut *mut, F f) {
  if (!a68_threads_run) {
    f();
    return;
  }
  gc_deactivate_for_call(
      mut,
      [](a68_mut *, void *data) -> void * {
        (*static_cast<F *>(data))();
        return nullptr;
      },
      &f);
}

// ---------------------------------------------------------------------------
// The system.
// ---------------------------------------------------------------------------

// An error of the system, 0 for none.  The negative ones are those that a68j
// finds itself.
using Code = long;
constexpr Code kInvalidPath = -1, kIsDirectory = -2, kNotDirectory = -3,
               kTooLarge = -4, kInvalidPrefix = -5;

enum class Write { REPLACE, APPEND };

struct Info {
  bool directory = false, regular = false;
  int64_t size = 0, time = 0;
  uint32_t mode = 0;
};

constexpr uint32_t kTypeMask = 0170000, kFifo = 0010000, kCharDevice = 0020000,
                   kDirectory = 0040000, kBlockDevice = 0060000,
                   kRegular = 0100000;

#ifdef _WIN32

using Char = wchar_t;
constexpr Char kSeparator = L'\\';

bool is_separator(Char c) { return c == L'\\' || c == L'/'; }
size_t length_of(const Char *name) { return wcslen(name); }
Code last_code() { return static_cast<Code>(GetLastError()); }
Code code_if(bool failed) { return failed ? last_code() : 0; }

bool is_missing(Code code) {
  return code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND;
}
bool is_existing(Code code) {
  return code == ERROR_ALREADY_EXISTS || code == ERROR_FILE_EXISTS;
}

// The text for an error that a68j has a text for, otherwise null.
const char *known_reason(Code code) {
  switch (code) {
  case ERROR_FILE_NOT_FOUND:
  case ERROR_PATH_NOT_FOUND:
    return "no such file or directory";
  case ERROR_ACCESS_DENIED:
    return "permission denied";
  case ERROR_ALREADY_EXISTS:
  case ERROR_FILE_EXISTS:
    return "file exists";
  case ERROR_DIR_NOT_EMPTY:
    return "directory not empty";
  case ERROR_DIRECTORY:
    return "not a directory";
  }
  return nullptr;
}

void append_system_reason(Text &to, Code code) {
  wchar_t text[400];
  DWORD n = FormatMessageW(
      FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
      static_cast<DWORD>(code), 0, text, 400, nullptr);
  while (n > 0 && (text[n - 1] <= L' ' || text[n - 1] == L'.'))
    n--;
  text[n] = 0;
  if (n) {
    char *t = narrow(text);
    append(to, t);
    std::free(t);
  } else {
    char number[40];
    std::snprintf(number, sizeof number, "error %ld", code);
    append(to, number);
  }
}

// Whether NAME is a path as Java accepts it.
bool is_valid(const Char *name) {
  size_t n = length_of(name);
  for (size_t i = 0; i < n; i++) {
    Char c = name[i];
    if (c < L' ' || wcschr(L"<>\"|?*", c))
      return false;
    if (c == L':') {
      Char d = name[0];
      if (i != 1 || !((d >= L'A' && d <= L'Z') || (d >= L'a' && d <= L'z')))
        return false;
    }
    if (c == L' ' && (i + 1 == n || is_separator(name[i + 1])))
      return false;
  }
  return true;
}

// A path for the system, which needs a prefix if it is long.
class Long {
 public:
  explicit Long(const Char *path) : name(path) {
    if (length_of(path) < 240)
      return;
    DWORD n = GetFullPathNameW(path, 0, nullptr, nullptr);
    Char *full = grow<Char>(nullptr, n + 10);
    n = GetFullPathNameW(path, n + 1, full, nullptr);
    bool share = n > 1 && full[0] == L'\\' && full[1] == L'\\';
    const Char *prefix = share ? L"\\\\?\\UNC" : L"\\\\?\\";
    size_t k = length_of(prefix), skip = share ? 1 : 0;
    name = heap_ = grow<Char>(nullptr, k + n + 1);
    wmemcpy(heap_, prefix, k);
    wmemcpy(heap_ + k, full + skip, n + 1 - skip);
    std::free(full);
  }
  ~Long() { std::free(heap_); }
  Long(const Long &) = delete;
  Long &operator=(const Long &) = delete;

  const Char *name;

 private:
  Char *heap_ = nullptr;
};

class Handle {
 public:
  explicit Handle(HANDLE h) : handle(h) {}
  ~Handle() {
    if (valid())
      CloseHandle(handle);
  }
  Handle(const Handle &) = delete;
  Handle &operator=(const Handle &) = delete;
  bool valid() const { return handle != INVALID_HANDLE_VALUE; }
  HANDLE handle;
};

constexpr DWORD kShareAll =
    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

HANDLE open_name(const Char *name, DWORD access, DWORD how, DWORD flags) {
  Long path(name);
  return CreateFileW(path.name, access, kShareAll, nullptr, how, flags,
                     nullptr);
}

// The link itself if NOFOLLOW, otherwise what it refers to.
HANDLE open_attributes(const Char *name, bool nofollow) {
  return open_name(name, FILE_READ_ATTRIBUTES, OPEN_EXISTING,
                   FILE_FLAG_BACKUP_SEMANTICS |
                       (nofollow ? FILE_FLAG_OPEN_REPARSE_POINT : 0));
}

Code get_info(const Char *name, Info *info) {
  Handle h(open_attributes(name, false));
  BY_HANDLE_FILE_INFORMATION x;
  if (!h.valid() || !GetFileInformationByHandle(h.handle, &x))
    return last_code();
  info->directory = x.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
  info->regular = !info->directory;
  info->size = static_cast<int64_t>(x.nFileSizeHigh) << 32 | x.nFileSizeLow;
  // From units of 100 ns since 1601.
  int64_t t = static_cast<int64_t>(x.ftLastWriteTime.dwHighDateTime) << 32 |
              x.ftLastWriteTime.dwLowDateTime;
  info->time = t / 10000000 - INT64_C(11644473600);
  // The permissions as the C library of Windows has them.
  if (info->directory) {
    info->mode = kDirectory | 0777;
  } else {
    info->mode = kRegular |
                 (x.dwFileAttributes & FILE_ATTRIBUTE_READONLY ? 0444 : 0666);
    size_t n = length_of(name);
    const Char *const programs[] = {L".exe", L".bat", L".cmd", L".com"};
    for (const Char *end : programs)
      if (n > 4 && _wcsicmp(name + n - 4, end) == 0)
        info->mode |= 0111;
  }
  return 0;
}

struct Entry {  // a file, or a link itself
  bool exists = false, directory = false, link = false;
};

Entry get_entry(const Char *name) {
  Entry e;
  Handle h(open_attributes(name, true));
  FILE_ATTRIBUTE_TAG_INFO x;
  if (!h.valid() ||
      !GetFileInformationByHandleEx(h.handle, FileAttributeTagInfo, &x,
                                    sizeof x))
    return e;
  e.exists = true;
  e.directory = x.FileAttributes & FILE_ATTRIBUTE_DIRECTORY;
  e.link = (x.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
           x.ReparseTag == IO_REPARSE_TAG_SYMLINK;
  return e;
}

bool same_file(const Char *a, const Char *b) {
  Handle x(open_attributes(a, false)), y(open_attributes(b, false));
  BY_HANDLE_FILE_INFORMATION i, j;
  return x.valid() && y.valid() && GetFileInformationByHandle(x.handle, &i) &&
         GetFileInformationByHandle(y.handle, &j) &&
         i.dwVolumeSerialNumber == j.dwVolumeSerialNumber &&
         i.nFileIndexHigh == j.nFileIndexHigh &&
         i.nFileIndexLow == j.nFileIndexLow;
}

Code read_all(const Char *name, Text &to) {
  Handle h(open_name(name, GENERIC_READ, OPEN_EXISTING, 0));
  if (!h.valid())
    return last_code();
  for (;;) {
    DWORD n;
    if (!ReadFile(h.handle, to.extend(65536), 65536, &n, nullptr))
      return last_code() == ERROR_BROKEN_PIPE ? 0 : last_code();
    if (n == 0)
      return 0;
    to.size += n;
    if (to.size > INT32_MAX)
      return kTooLarge;
  }
}

Code write_all(const Char *name, Write how, const char *data, size_t size) {
  Handle h(open_name(name,
                     how == Write::APPEND ? FILE_APPEND_DATA : GENERIC_WRITE,
                     OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL));
  if (!h.valid() || (how == Write::REPLACE &&
                     GetFileType(h.handle) == FILE_TYPE_DISK &&
                     !SetEndOfFile(h.handle)))
    return last_code();
  while (size > 0) {
    DWORD n, part = size > (1u << 30) ? 1u << 30 : static_cast<DWORD>(size);
    if (!WriteFile(h.handle, data, part, &n, nullptr))
      return last_code();
    data += n;
    size -= n;
  }
  return 0;
}

// Call F with the name of every entry of the directory NAME.
template <typename F>
Code each_entry(const Char *name, F f) {
  Info info;
  if (Code code = get_info(name, &info))
    return code;
  if (!info.directory)
    return kNotDirectory;
  Buffer<Char> pattern;
  pattern.append(name, length_of(name));
  if (!is_separator(name[length_of(name) - 1]))
    pattern.append(kSeparator);
  pattern.append(L'*');
  Long path(pattern.terminated());
  WIN32_FIND_DATAW x;
  HANDLE h = FindFirstFileW(path.name, &x);
  if (h == INVALID_HANDLE_VALUE)
    return last_code() == ERROR_FILE_NOT_FOUND ? 0 : last_code();
  do {
    if (wcscmp(x.cFileName, L".") && wcscmp(x.cFileName, L".."))
      f(x.cFileName);
  } while (FindNextFileW(h, &x));
  Code code = last_code();
  FindClose(h);
  return code == ERROR_NO_MORE_FILES ? 0 : code;
}

Code make_one_directory(const Char *name) {
  Long path(name);
  return code_if(!CreateDirectoryW(path.name, nullptr));
}

Code delete_name(const Char *name) {
  Long path(name);
  DWORD a = GetFileAttributesW(path.name);
  if (a == INVALID_FILE_ATTRIBUTES)
    return last_code();
  return code_if(!(a & FILE_ATTRIBUTE_DIRECTORY ? RemoveDirectoryW(path.name)
                                                : DeleteFileW(path.name)));
}

Code move_name(const Char *from, const Char *to) {
  Entry source = get_entry(from), target = get_entry(to);
  if (source.exists && target.exists) {
    if (same_file(from, to) && !source.link && !target.link)
      return 0;
    if (source.directory || target.directory)
      if (Code code = delete_name(to))
        return code;
  }
  Long a(from), b(to);
  return code_if(!MoveFileExW(
      a.name, b.name, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED));
}

Code copy_name(const Char *from, const Char *to) {
  Info info;
  if (Code code = get_info(from, &info))
    return code;
  Entry target = get_entry(to);
  if (target.exists) {
    if (!target.link && same_file(from, to))
      return 0;
    if (target.directory || target.link)
      if (Code code = delete_name(to))
        return code;
  }
  Long a(from), b(to);
  return code_if(!CopyFileW(a.name, b.name, FALSE));
}

void append_name(Text &to, const Char *name) {
  char *t = narrow(name);
  for (char *c = t; *c; c++)
    if (*c == '\\')
      *c = '/';
  append(to, t);
  std::free(t);
}

void current_directory(Text &to) {
  DWORD n = GetCurrentDirectoryW(0, nullptr);
  Char *name = grow<Char>(nullptr, n + 1);
  GetCurrentDirectoryW(n + 1, name);
  append_name(to, name);
  std::free(name);
}

void real_path(const Char *name, Text &to) {
  Handle h(open_attributes(name, false));
  if (!h.valid())
    return;
  DWORD n = GetFinalPathNameByHandleW(h.handle, nullptr, 0, 0);
  if (!n)
    return;
  Char *full = grow<Char>(nullptr, n + 1);
  n = GetFinalPathNameByHandleW(h.handle, full, n + 1, 0);
  const Char *start = full;
  if (wcsncmp(full, L"\\\\?\\UNC\\", 8) == 0) {
    full[6] = L'\\';
    start = full + 6;
  } else if (wcsncmp(full, L"\\\\?\\", 4) == 0) {
    start = full + 4;
  }
  if (n)
    append_name(to, start);
  std::free(full);
}

Code absolute_path(const Char *name, Text &to) {
  DWORD n = GetFullPathNameW(name, 0, nullptr, nullptr);
  if (!n)
    return last_code();
  Char *full = grow<Char>(nullptr, n + 1);
  n = GetFullPathNameW(name, n + 1, full, nullptr);
  if (n > 3 && is_separator(full[n - 1]))
    full[n - 1] = 0;
  append_name(to, full);
  std::free(full);
  return 0;
}

Code make_temp(const char *prefix, Text &result) {
  Char *name = wide(prefix);
  Code code = kInvalidPrefix;
  if (is_valid(name) && !wcspbrk(name, L"\\/:")) {
    Char directory[MAX_PATH + 2];
    DWORD n = GetTempPathW(MAX_PATH + 1, directory);
    static LONG count = 0;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    uint64_t x = static_cast<uint64_t>(now.QuadPart) ^
                 static_cast<uint64_t>(GetCurrentProcessId()) << 32;
    do {
      x = (x + static_cast<uint64_t>(InterlockedIncrement(&count))) *
          UINT64_C(6364136223846793005);
      Buffer<Char> path;
      path.append(directory, n);
      path.append(name, length_of(name));
      Char number[24];
      swprintf(number, 24, L"%llu",
                    static_cast<unsigned long long>(x ^ x >> 29));
      path.append(number, length_of(number));
      code = make_one_directory(path.terminated());
      if (!code)
        code = absolute_path(path.data, result);
    } while (is_existing(code));
  }
  std::free(name);
  return code;
}

#else

using Char = char;
constexpr Char kSeparator = '/';

bool is_separator(Char c) { return c == '/'; }
size_t length_of(const Char *name) { return std::strlen(name); }
Code last_code() { return errno; }
Code code_if(bool failed) { return failed ? last_code() : 0; }
bool is_missing(Code code) { return code == ENOENT; }
bool is_existing(Code code) { return code == EEXIST; }

// The text for an error that a68j has a text for, otherwise null.
const char *known_reason(Code code) {
  switch (code) {
  case ENOENT:
    return "no such file or directory";
  case EACCES:
    return "permission denied";
  case EEXIST:
    return "file exists";
  case ENOTEMPTY:
    return "directory not empty";
  case ENOTDIR:
    return "not a directory";
  case EISDIR:
    return "is a directory";
  }
  return nullptr;
}

void append_system_reason(Text &to, Code code) {
  append(to, std::strerror(static_cast<int>(code)));
}

bool is_valid(const Char *) { return true; }

class Descriptor {
 public:
  Descriptor(const Char *name, int flags, mode_t mode = 0) {
    do
      fd = open(name, flags | O_CLOEXEC, mode);
    while (fd < 0 && errno == EINTR);
  }
  ~Descriptor() {
    if (fd >= 0)
      close(fd);
  }
  Descriptor(const Descriptor &) = delete;
  Descriptor &operator=(const Descriptor &) = delete;
  int fd;
};

Code get_info(const Char *name, Info *info) {
  struct stat s;
  if (stat(name, &s) != 0)
    return last_code();
  info->directory = S_ISDIR(s.st_mode);
  info->regular = S_ISREG(s.st_mode);
  info->size = s.st_size;
  info->time = s.st_mtime;
  info->mode = s.st_mode;
  return 0;
}

struct Entry {  // a file, or a link itself
  bool exists = false, directory = false, link = false;
};

Entry get_entry(const Char *name) {
  struct stat s;
  Entry e;
  if (lstat(name, &s) == 0) {
    e.exists = true;
    e.directory = S_ISDIR(s.st_mode);
    e.link = S_ISLNK(s.st_mode);
  }
  return e;
}

// Read up to SIZE bytes; -1 after an error.
ssize_t read_part(int fd, char *to, size_t size) {
  ssize_t n;
  do
    n = read(fd, to, size);
  while (n < 0 && errno == EINTR);
  return n;
}

Code read_all(const Char *name, Text &to) {
  Descriptor d(name, O_RDONLY);
  if (d.fd < 0)
    return last_code();
  for (;;) {
    ssize_t n = read_part(d.fd, to.extend(65536), 65536);
    if (n <= 0)
      return code_if(n < 0);
    to.size += static_cast<size_t>(n);
    if (to.size > INT32_MAX)
      return kTooLarge;
  }
}

Code write_all(const Char *name, Write how, const char *data, size_t size) {
  Descriptor d(name,
               O_WRONLY | O_CREAT | (how == Write::APPEND ? O_APPEND : O_TRUNC),
               0666);
  return code_if(d.fd < 0 || !a68_write_all(d.fd, data, size));
}

// Call F with the name of every entry of the directory NAME.
template <typename F>
Code each_entry(const Char *name, F f) {
  DIR *d = opendir(name);
  if (!d)
    return last_code();
  for (;;) {
    errno = 0;
    dirent *e = readdir(d);
    if (!e)
      break;
    if (std::strcmp(e->d_name, ".") && std::strcmp(e->d_name, ".."))
      f(e->d_name);
  }
  Code code = last_code();
  closedir(d);
  return code;
}

Code make_one_directory(const Char *name) {
  return code_if(mkdir(name, 0777) != 0);
}

Code delete_name(const Char *name) {
  struct stat s;
  if (lstat(name, &s) != 0)
    return last_code();
  if (!S_ISDIR(s.st_mode))
    return code_if(unlink(name) != 0);
  if (rmdir(name) == 0)
    return 0;
  return errno == EEXIST ? ENOTEMPTY : errno;
}

// Copy the file FROM to the new file TO, with the permissions MODE.
Code copy_contents(const Char *from, const Char *to, mode_t mode) {
  Descriptor in(from, O_RDONLY);
  if (in.fd < 0)
    return last_code();
  if (get_entry(to).exists)
    if (Code code = delete_name(to))
      return code;
  Code code;
  {
    Descriptor out(to, O_WRONLY | O_CREAT | O_EXCL, mode);
    if (out.fd < 0)
      return last_code();
    char *part = grow<char>(nullptr, 65536);
    ssize_t n;
    while ((n = read_part(in.fd, part, 65536)) > 0 &&
           a68_write_all(out.fd, part, static_cast<size_t>(n))) {
    }
    code = code_if(n != 0);
    std::free(part);
  }
  if (code)
    unlink(to);
  return code;
}

// Move a file to another file system.
Code move_by_copy(const Char *from, const Char *to, const struct stat &s) {
  Code code;
  if (S_ISDIR(s.st_mode)) {
    // Only an empty one, as in Java.
    if (rmdir(from) != 0)
      return errno == EEXIST ? ENOTEMPTY : errno;
    code = code_if(mkdir(to, s.st_mode & 07777) != 0);
    if (code)
      mkdir(from, s.st_mode & 07777);
    return code;
  }
  if (S_ISREG(s.st_mode)) {
    code = copy_contents(from, to, s.st_mode & 0777);
    if (!code) {
      timespec times[2];
#ifdef __APPLE__
      times[0] = s.st_atimespec;
      times[1] = s.st_mtimespec;
#else
      times[0] = s.st_atim;
      times[1] = s.st_mtim;
#endif
      utimensat(AT_FDCWD, to, times, 0);
      chmod(to, s.st_mode & 07777);
    }
  } else {
    char target[PATH_MAX + 1];
    ssize_t n = S_ISLNK(s.st_mode) ? readlink(from, target, PATH_MAX) : 0;
    if (n < 0)
      return last_code();
    target[n] = 0;
    if (get_entry(to).exists)
      if (Code c = delete_name(to))
        return c;
    code = code_if((S_ISLNK(s.st_mode) ? symlink(target, to)
                                       : mknod(to, s.st_mode, s.st_rdev)) != 0);
  }
  if (code)
    return code;
  return code_if(unlink(from) != 0);
}

Code move_name(const Char *from, const Char *to) {
  struct stat s, t;
  if (lstat(from, &s) != 0)
    return last_code();
  if (lstat(to, &t) == 0) {
    if (s.st_dev == t.st_dev && s.st_ino == t.st_ino)
      return 0;
    if (S_ISDIR(s.st_mode) || S_ISDIR(t.st_mode))
      if (Code code = delete_name(to))
        return code;
  }
  if (rename(from, to) == 0)
    return 0;
  return errno == EXDEV ? move_by_copy(from, to, s) : errno;
}

Code copy_name(const Char *from, const Char *to) {
  struct stat s, t;
  if (stat(from, &s) != 0)
    return last_code();
  if (lstat(to, &t) == 0 && s.st_dev == t.st_dev && s.st_ino == t.st_ino)
    return 0;
  return copy_contents(from, to, s.st_mode & 0777);
}

void current_directory(Text &to) {
  char *name = getcwd(nullptr, 0);
  append(to, name ? name : "/");
  std::free(name);
}

void real_path(const Char *name, Text &to) {
  if (char *path = realpath(name, nullptr)) {
    append(to, path);
    std::free(path);
  }
}

// Without looking at the files: a link before ".." is not followed.
Code absolute_path(const Char *name, Text &to) {
  Text full;
  if (name[0] != '/') {
    current_directory(full);
    full.append('/');
  }
  append(full, name);
  const char *at = full.terminated();
  while (*at) {
    while (*at == '/')
      at++;
    size_t n = std::strcspn(at, "/");
    if (n == 2 && at[0] == '.' && at[1] == '.') {
      while (to.size > 0 && to.data[--to.size] != '/') {
      }
    } else if (n > 0 && !(n == 1 && at[0] == '.')) {
      to.append('/');
      to.append(at, n);
    }
    at += n;
  }
  if (to.size == 0)
    to.append('/');
  return 0;
}

Code make_temp(const char *prefix, Text &result) {
  if (std::strchr(prefix, '/'))
    return kInvalidPrefix;
  const char *directory = std::getenv("TMPDIR");
  Text name;
  if (Code code = absolute_path(directory && *directory ? directory : "/tmp",
                                name))
    return code;
  name.append('/');
  append(name, prefix);
  append(name, "XXXXXX");
  if (!mkdtemp(name.terminated()))
    return last_code();
  append(result, name.data);
  return 0;
}

#endif

// ---------------------------------------------------------------------------
// Paths and errors.
// ---------------------------------------------------------------------------

// The string S in UTF-8, with "?" for what has no encoding, as in Java.
void append_string(Text &to, a68_obj *s) {
  int64_t n = a68_elems(s), stride = a68_first_dimension(s)->stride;
  char *at = to.extend(static_cast<size_t>(n) * 4 + 1);
  for (int64_t i = 0; i < n; i++) {
    int32_t c = *static_cast<int32_t *>(a68_elem_at(s, i * stride, 4));
    at += encode(is_character(c) ? c : '?', at);
  }
  to.size = static_cast<size_t>(at - to.data);
}

// A path that the program gives.
class Path {
 public:
  explicit Path(a68_obj *s) {
    append_string(text, s);
    text.terminated();
    empty = text.size == 0;
    if (std::strlen(text.data) != text.size)
      return;
    // The empty path is the current directory.  A separator at the end does
    // not matter, except for that of the root.
#ifdef _WIN32
    name = wide(empty ? "." : text.data);
    size_t root = name[0] && name[1] == L':' ? 3 : 1;
#else
    name = grow<char>(nullptr, text.size + 2);
    std::strcpy(name, empty ? "." : text.data);
    size_t root = 1;
#endif
    size_t n = length_of(name);
    while (n > root && is_separator(name[n - 1]))
      name[--n] = 0;
    valid = is_valid(name);
  }
  ~Path() { std::free(name); }
  Path(const Path &) = delete;
  Path &operator=(const Path &) = delete;

  Text text;
  Char *name = nullptr;
  bool empty, valid = false;
};

void append_reason(Text &to, Code code) {
  const char *known = code == kInvalidPath     ? "invalid path"
                      : code == kIsDirectory   ? "is a directory"
                      : code == kNotDirectory  ? "not a directory"
                      : code == kTooLarge      ? "file too large"
                      : code == kInvalidPrefix ? "invalid prefix"
                                               : known_reason(code);
  if (known)
    append(to, known);
  else
    append_system_reason(to, code);
}

struct Position {
  const char *file;
  int line;
};

void append_quoted(Text &to, const Text &path) {
  to.append('"');
  for (size_t i = 0; i < path.size; i++)
    to.append(path.data[i] ? path.data[i] : '?');
  to.append('"');
}

[[noreturn]] void fail(Position at, Text &message, Code code) {
  append(message, ": ");
  append_reason(message, code);
  a68_error(at.file, at.line, message.terminated());
}

// The error CODE of the operation WHAT on PATH, if there is one.
void check(Position at, const char *what, const Path &path, Code code) {
  if (!code)
    return;
  Text message;
  append(message, "cannot ");
  append(message, what);
  append(message, " ");
  append_quoted(message, path.text);
  fail(at, message, code);
}

// The same for an operation WHAT from the path FROM to TO.
void check(Position at, const char *what, const Path &from, const Path &to,
           Code code) {
  if (!code)
    return;
  Text message;
  append(message, "cannot ");
  append(message, what);
  append(message, " ");
  append_quoted(message, from.text);
  append(message, " to ");
  append_quoted(message, to.text);
  fail(at, message, code);
}

// Do F with PATH, which must be valid.
template <typename F>
void perform(a68_mut *mut, Position at, const char *what, const Path &path,
             F f) {
  Code code = kInvalidPath;
  if (path.valid)
    outside(mut, [&] { code = f(); });
  check(at, what, path, code);
}

bool is_directory(const Path &path) {
  Info info;
  return get_info(path.name, &info) == 0 && info.directory;
}

// What is known about the file S; nothing if it does not exist.
Info query(a68_mut *mut, a68_obj *s, bool *exists = nullptr) {
  Path path(s);
  Info info;
  Code code = kInvalidPath;
  if (path.valid)
    outside(mut, [&] { code = get_info(path.name, &info); });
  if (exists)
    *exists = !code;
  return code ? Info() : info;
}

a68_obj *string_of_text(a68_mut *mut, const Text &text) {
  return string_of(mut, text.data ? text.data : "", text.size);
}

// ---------------------------------------------------------------------------
// Directories.
// ---------------------------------------------------------------------------

// Names in UTF-8, each with a zero at the end.
class Names {
 public:
  ~Names() { std::free(starts_); }
  void add(const Text &name) {
    starts_ = count % 64 ? starts_ : grow<size_t>(starts_, count + 64);
    starts_[count++] = text_.size;
    text_.append(name.data, name.size);
    text_.append('\0');
  }
  const char *operator[](size_t i) const { return text_.data + starts_[i]; }

  a68_obj *row(a68_mut *mut, bool dots = false) const {
    size_t first = dots ? 2 : 0;
    a68_obj *row = new_row(mut, String::row_elements(),
                           static_cast<int64_t>(count + first));
    for (size_t i = 0; i < count + first; i++)
      a68_elem_store(mut, row, static_cast<int64_t>(i),
                     string_of(mut, i >= first ? (*this)[i - first]
                                    : i == 0   ? "."
                                               : ".."));
    return row;
  }

  size_t count = 0;

 private:
  Text text_;
  size_t *starts_ = nullptr;
};

// The names in a directory, for the system and for the program.
struct Listing {
  struct Item {
    Char *name;
    char *text;
  };
  ~Listing() {
    for (size_t i = 0; i < count; i++) {
      std::free(items[i].name);
      std::free(items[i].text);
    }
    std::free(items);
  }

  // In the order of the strings of Java, whose characters have 16 bits: those
  // of 4 bytes in UTF-8 come before U+E000 to U+FFFF.
  static int compare(const void *a, const void *b) {
    auto x = reinterpret_cast<const unsigned char *>(
        static_cast<const Item *>(a)->text);
    auto y = reinterpret_cast<const unsigned char *>(
        static_cast<const Item *>(b)->text);
    while (*x && *x == *y)
      x++, y++;
    if (*x >= 0xf0 && (*y == 0xee || *y == 0xef))
      return -1;
    if (*y >= 0xf0 && (*x == 0xee || *x == 0xef))
      return 1;
    return *x - *y;
  }

  Code read(const Char *directory) {
    Code code = each_entry(directory, [&](const Char *name) {
      if (count % 64 == 0)
        items = grow<Item>(items, count + 64);
      size_t n = length_of(name) + 1;
      Char *copy = grow<Char>(nullptr, n);
      std::memcpy(copy, name, n * sizeof(Char));
#ifdef _WIN32
      char *text = narrow(name);
#else
      char *text = grow<char>(nullptr, n);
      std::memcpy(text, name, n);
#endif
      items[count++] = {copy, text};
    });
    if (!code && count)
      std::qsort(items, count, sizeof *items, compare);
    return code;
  }

  Item *items = nullptr;
  size_t count = 0;
};

Code list(const Char *directory, Names &names) {
  Listing listing;
  if (Code code = listing.read(directory))
    return code;
  for (size_t i = 0; i < listing.count; i++) {
    Text text;
    append(text, listing.items[i].text);
    names.add(text);
  }
  return 0;
}

// Everything below DIRECTORY; the paths begin with PREFIX.  Both buffers are
// as before when it returns.
Code walk(Buffer<Char> &directory, Text &prefix, Names &names) {
  Listing listing;
  if (Code code = listing.read(directory.terminated()))
    return code;
  size_t n = directory.size, k = prefix.size;
  for (size_t i = 0; i < listing.count; i++) {
    const Listing::Item &item = listing.items[i];
    append(prefix, item.text);
    names.add(prefix);
    if (!is_separator(directory.data[n - 1]))
      directory.append(kSeparator);
    directory.append(item.name, length_of(item.name));
    Entry e = get_entry(directory.terminated());
    if (e.directory && !e.link) {
      prefix.append('/');
      if (Code code = walk(directory, prefix, names))
        return code;
    }
    directory.size = n;
    prefix.size = k;
  }
  return 0;
}

// Make the directory NAME, which has N characters, and its parents.
Code make_directories(Char *name, size_t n) {
  while (n > 1 && is_separator(name[n - 1]))
    n--;
  Char end = name[n];
  name[n] = 0;
  Info info;
  bool exists = get_info(name, &info) == 0;
  Code code = exists && info.directory ? 0 : make_one_directory(name);
  if (is_missing(code)) {
    size_t parent = n;
    while (parent > 0 && !is_separator(name[parent - 1]))
      parent--;
    if (parent > 1) {
      if (Code c = make_directories(name, parent)) {
        Char separator = name[parent - 1];
        name[parent - 1] = 0;
        if (get_info(name, &info) != 0)
          code = c;
        name[parent - 1] = separator;
      } else {
        code = make_one_directory(name);
      }
    }
  }
  // Another thread or program can have made it.
  if (is_existing(code) && get_info(name, &info) == 0 && info.directory)
    code = 0;
  name[n] = end;
  return code;
}

// ---------------------------------------------------------------------------
// Whole files.
// ---------------------------------------------------------------------------

void read(a68_mut *mut, Position at, a68_obj *s, Text &data) {
  Path path(s);
  perform(mut, at, "read", path, [&] {
    return is_directory(path) ? kIsDirectory : read_all(path.name, data);
  });
}

void write(a68_mut *mut, Position at, const char *what, a68_obj *s,
           const Text &data, Write how) {
  Path path(s);
  perform(mut, at, what, path, [&] {
    return is_directory(path) ? kIsDirectory
                              : write_all(path.name, how, data.data, data.size);
  });
}

}  // namespace

// ---------------------------------------------------------------------------
// The functions for the module.
// ---------------------------------------------------------------------------

extern "C" {

a68_obj *a68_jlib_Filesystem_directory(a68_mut *mut, a68_obj *s,
                                       const char *file, int line) {
  Path path(s);
  Names names;
  Code code = kInvalidPath;
  if (path.valid && !path.empty)
    outside(mut, [&] { code = list(path.name, names); });
  if (code) {
    Text message;
    append(message, "file access error, ");
    if (code == kInvalidPath)
      append(message, "no such file or directory");
    else
      append_reason(message, code);
    a68_error(file, line, message.terminated());
  }
  return names.row(mut, true);
}

int32_t a68_jlib_Filesystem_isDirectory(a68_mut *mut, a68_obj *s, const char *,
                                        int) {
  return query(mut, s).directory;
}

int32_t a68_jlib_Filesystem_isRegular(a68_mut *mut, a68_obj *s, const char *,
                                      int) {
  return query(mut, s).regular;
}

int32_t a68_jlib_Filesystem_isLink(a68_mut *mut, a68_obj *s, const char *,
                                   int) {
  Path path(s);
  bool link = false;
  if (path.valid)
    outside(mut, [&] { link = get_entry(path.name).link; });
  return link;
}

int32_t a68_jlib_Filesystem_isBlockDevice(a68_mut *mut, a68_obj *s,
                                          const char *, int) {
  return (query(mut, s).mode & kTypeMask) == kBlockDevice;
}

int32_t a68_jlib_Filesystem_isCharDevice(a68_mut *mut, a68_obj *s, const char *,
                                         int) {
  return (query(mut, s).mode & kTypeMask) == kCharDevice;
}

int32_t a68_jlib_Filesystem_isFifo(a68_mut *mut, a68_obj *s, const char *,
                                   int) {
  return (query(mut, s).mode & kTypeMask) == kFifo;
}

int32_t a68_jlib_Filesystem_mode(a68_mut *mut, a68_obj *s, const char *, int) {
  return static_cast<int32_t>(query(mut, s).mode);
}

int32_t a68_jlib_Filesystem_exists(a68_mut *mut, a68_obj *s, const char *,
                                   int) {
  bool exists;
  query(mut, s, &exists);
  return exists;
}

int64_t a68_jlib_Filesystem_size(a68_mut *mut, a68_obj *s, const char *file,
                                 int line) {
  Path path(s);
  Info info;
  perform(mut, {file, line}, "get the size of", path,
          [&] { return get_info(path.name, &info); });
  return info.size;
}

int64_t a68_jlib_Filesystem_time(a68_mut *mut, a68_obj *s, const char *file,
                                 int line) {
  Path path(s);
  Info info;
  perform(mut, {file, line}, "get the time of", path,
          [&] { return get_info(path.name, &info); });
  return info.time;
}

a68_obj *a68_jlib_Filesystem_currentDirectory(a68_mut *mut, const char *, int) {
  Text text;
  current_directory(text);
  return string_of_text(mut, text);
}

a68_obj *a68_jlib_Filesystem_realPath(a68_mut *mut, a68_obj *s, const char *,
                                      int) {
  Path path(s);
  Text text;
  if (path.valid && !path.empty)
    outside(mut, [&] { real_path(path.name, text); });
  return string_of_text(mut, text);
}

a68_obj *a68_jlib_Filesystem_absolutePath(a68_mut *mut, a68_obj *s,
                                          const char *file, int line) {
  Path path(s);
  Text text;
  perform(mut, {file, line}, "make absolute", path,
          [&] { return absolute_path(path.name, text); });
  return string_of_text(mut, text);
}

a68_obj *a68_jlib_Filesystem_readFile(a68_mut *mut, a68_obj *s,
                                      const char *file, int line) {
  Text data;
  read(mut, {file, line}, s, data);
  return string_of_text(mut, data);
}

a68_obj *a68_jlib_Filesystem_readLines(a68_mut *mut, a68_obj *s,
                                       const char *file, int line) {
  Text data;
  read(mut, {file, line}, s, data);
  int64_t n;
  int32_t *text = characters_of(data.data ? data.data : "", data.size, &n);
  // Call F with the start and the length of every line.
  auto each_line = [&](auto f) {
    int64_t start = 0;
    for (int64_t i = 0; i < n; i++) {
      if (text[i] != '\n' && text[i] != '\r')
        continue;
      f(start, i - start);
      if (text[i] == '\r' && i + 1 < n && text[i + 1] == '\n')
        i++;
      start = i + 1;
    }
    if (start < n)
      f(start, n - start);
  };
  int64_t lines = 0;
  each_line([&](int64_t, int64_t) { lines++; });
  a68_obj *row = new_row(mut, String::row_elements(), lines);
  int64_t i = 0;
  each_line([&](int64_t start, int64_t length) {
    a68_elem_store(mut, row, i++, a68_string(mut, text + start, length));
  });
  std::free(text);
  return row;
}

void a68_jlib_Filesystem_writeFile(a68_mut *mut, a68_obj *s, a68_obj *t,
                                   const char *file, int line) {
  Text data;
  append_string(data, t);
  write(mut, {file, line}, "write", s, data, Write::REPLACE);
}

void a68_jlib_Filesystem_appendFile(a68_mut *mut, a68_obj *s, a68_obj *t,
                                    const char *file, int line) {
  Text data;
  append_string(data, t);
  write(mut, {file, line}, "append to", s, data, Write::APPEND);
}

void a68_jlib_Filesystem_writeLines(a68_mut *mut, a68_obj *s, a68_obj *lines,
                                    const char *file, int line) {
  Text data;
  int64_t n = a68_elems(lines), stride = a68_first_dimension(lines)->stride;
  for (int64_t i = 0; i < n; i++) {
    append_string(data, pointer(*static_cast<a68_slot *>(
                            a68_elem_at(lines, i * stride, 8))));
    data.append('\n');
  }
  write(mut, {file, line}, "write", s, data, Write::REPLACE);
}

a68_obj *a68_jlib_Filesystem_readBytes(a68_mut *mut, a68_obj *s,
                                       const char *file, int line) {
  Text data;
  read(mut, {file, line}, s, data);
  auto n = static_cast<int64_t>(data.size);
  a68_obj *row = new_row(mut, &a68_ints, n);
  for (int64_t i = 0; i < n; i++)
    *static_cast<int32_t *>(a68_elem_at(row, i, 4)) =
        static_cast<unsigned char>(data.data[i]);
  return row;
}

void a68_jlib_Filesystem_writeBytes(a68_mut *mut, a68_obj *s, a68_obj *bytes,
                                    const char *file, int line) {
  Text data;
  int64_t n = a68_elems(bytes), stride = a68_first_dimension(bytes)->stride;
  data.extend(static_cast<size_t>(n));
  for (int64_t i = 0; i < n; i++) {
    int32_t x = *static_cast<int32_t *>(a68_elem_at(bytes, i * stride, 4));
    if (x < 0 || x > 255) {
      Text message, path;
      append_string(path, s);
      append(message, "cannot write ");
      append_quoted(message, path);
      char text[40];
      std::snprintf(text, sizeof text, ": %d is not a byte",
                    static_cast<int>(x));
      append(message, text);
      a68_error(file, line, message.terminated());
    }
    data.append(static_cast<char>(x));
  }
  write(mut, {file, line}, "write", s, data, Write::REPLACE);
}

a68_obj *a68_jlib_Filesystem_list(a68_mut *mut, a68_obj *s, const char *file,
                                  int line) {
  Path path(s);
  Names names;
  perform(mut, {file, line}, "list", path,
          [&] { return list(path.name, names); });
  return names.row(mut);
}

a68_obj *a68_jlib_Filesystem_walk(a68_mut *mut, a68_obj *s, const char *file,
                                  int line) {
  Path path(s);
  Names names;
  perform(mut, {file, line}, "walk", path, [&] {
    Buffer<Char> directory;
    directory.append(path.name, length_of(path.name));
    Text prefix;
    prefix.append(path.text.data, path.text.size);
    if (path.empty || !is_separator(static_cast<Char>(
                          prefix.data[prefix.size - 1])))
      prefix.append('/');
    return walk(directory, prefix, names);
  });
  return names.row(mut);
}

void a68_jlib_Filesystem_makeDirectory(a68_mut *mut, a68_obj *s,
                                       const char *file, int line) {
  Path path(s);
  perform(mut, {file, line}, "make the directory", path, [&] {
    Buffer<Char> name;
    name.append(path.name, length_of(path.name));
    return make_directories(name.terminated(), name.size);
  });
}

a68_obj *a68_jlib_Filesystem_makeTempDirectory(a68_mut *mut, a68_obj *s,
                                               const char *file, int line) {
  Path prefix(s);
  Text result;
  Code code = kInvalidPrefix;
  if (prefix.valid)
    outside(mut, [&] { code = make_temp(prefix.text.data, result); });
  check({file, line}, "make a temporary directory", prefix, code);
  return string_of_text(mut, result);
}

void a68_jlib_Filesystem_delete(a68_mut *mut, a68_obj *s, const char *file,
                                int line) {
  Path path(s);
  perform(mut, {file, line}, "delete", path,
          [&] { return delete_name(path.name); });
}

void a68_jlib_Filesystem_move(a68_mut *mut, a68_obj *from, a68_obj *to,
                              const char *file, int line) {
  Path a(from), b(to);
  Position at = {file, line};
  check(at, "move", a, a.valid ? 0 : kInvalidPath);
  Code code = kInvalidPath;
  if (b.valid)
    outside(mut, [&] { code = move_name(a.name, b.name); });
  check(at, "move", a, b, code);
}

void a68_jlib_Filesystem_copy(a68_mut *mut, a68_obj *from, a68_obj *to,
                              const char *file, int line) {
  Path a(from), b(to);
  Position at = {file, line};
  perform(mut, at, "copy", a,
          [&]() -> Code { return is_directory(a) ? kIsDirectory : 0; });
  Code code = kInvalidPath;
  if (b.valid)
    outside(mut, [&] { code = copy_name(a.name, b.name); });
  check(at, "copy", a, b, code);
}

}  // extern "C"
