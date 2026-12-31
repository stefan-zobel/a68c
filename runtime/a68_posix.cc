// a68c runtime of the C back end: the module POSIX.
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

// The procedures behave as those of the JVM back end (a68j.rt.Posix).  File
// descriptors 0, 1 and 2 are the standard streams; opened files get
// descriptors from 3 up, which are not those of the system.
//
// The variable errno of a program is not the one of C: fopen, fcreate,
// fclose, fputs, puts and lseek copy the error of the last system call that
// failed, fsize sets it only when it fails, and the other procedures leave it
// alone.  The error numbers and messages are those of Linux on every
// system.

#include "a68.h"
#include "a68_io.h"
#include "a68_threads.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <shellapi.h>
#ifdef _MSC_VER
#pragma comment(lib, "shell32")
#endif
#else
#include <unistd.h>
#endif

namespace {

struct Error {
  int number;  // on Linux
  int system;
  const char *text;
};

constexpr int kEIO = 5, kEBADF = 9, kEFAULT = 14, kEINVAL = 22, kESPIPE = 29,
              kEILSEQ = 84;

const Error errors[] = {
    {0, 0, "Success"},
    {1, EPERM, "Operation not permitted"},
    {2, ENOENT, "No such file or directory"},
    {kEIO, EIO, "Input/output error"},
    {kEBADF, EBADF, "Bad file descriptor"},
    {13, EACCES, "Permission denied"},
    {kEFAULT, EFAULT, "Bad address"},
    {17, EEXIST, "File exists"},
    {20, ENOTDIR, "Not a directory"},
    {21, EISDIR, "Is a directory"},
    {kEINVAL, EINVAL, "Invalid argument"},
    {24, EMFILE, "Too many open files"},
    {27, EFBIG, "File too large"},
    {28, ENOSPC, "No space left on device"},
    {kESPIPE, ESPIPE, "Illegal seek"},
    {30, EROFS, "Read-only file system"},
    {32, EPIPE, "Broken pipe"},
    {36, ENAMETOOLONG, "File name too long"},
    {40, ELOOP, "Too many levels of symbolic links"},
    {kEILSEQ, EILSEQ, "Invalid or incomplete multibyte or wide character"},
};

int program_errno = 0;  // as the program sees it
int last_error = 0;     // of the last system call that failed

// Note the error in the C variable errno.
void note_error() {
  last_error = kEIO;
  for (const Error &e : errors)
    if (e.system == errno)
      last_error = e.number;
}

// ---------------------------------------------------------------------------
// Text.
// ---------------------------------------------------------------------------

constexpr int32_t kReplacement = 0xfffd;

bool is_character(int32_t c) {
  return c >= 0 && c <= 0x10ffff && !(c >= 0xd800 && c < 0xe000);
}

// Write C in UTF-8 to TO; the number of bytes.
size_t encode(int32_t c, char *to) {
  auto u = static_cast<uint32_t>(c);
  if (u < 0x80) {
    to[0] = static_cast<char>(u);
    return 1;
  }
  size_t n = u < 0x800 ? 2 : u < 0x10000 ? 3 : 4;
  for (size_t i = n - 1; i > 0; i--, u >>= 6)
    to[i] = static_cast<char>(0x80 | (u & 0x3f));
  to[0] = static_cast<char>((n == 2 ? 0xc0 : n == 3 ? 0xe0 : 0xf0) | u);
  return n;
}

// Decode one character.  NEXT yields the next byte or -1 at the end, and
// KEEP gets a byte that does not belong to the character.  Every maximal
// part of an invalid sequence gives one replacement character.  The result
// is -1 at the end.
template <typename Next, typename Keep>
int32_t decode(Next next, Keep keep) {
  int c = next();
  if (c < 0x80)
    return c;
  int more, low = 0x80, high = 0xbf;
  int32_t result;
  if (c >= 0xc2 && c <= 0xdf) {
    more = 1;
    result = c & 0x1f;
  } else if (c >= 0xe0 && c <= 0xef) {
    more = 2;
    result = c & 0x0f;
    if (c == 0xe0)
      low = 0xa0;
    else if (c == 0xed)
      high = 0x9f;
  } else if (c >= 0xf0 && c <= 0xf4) {
    more = 3;
    result = c & 0x07;
    if (c == 0xf0)
      low = 0x90;
    else if (c == 0xf4)
      high = 0x8f;
  } else {
    return kReplacement;
  }
  for (; more > 0; more--) {
    int d = next();
    if (d < 0)
      return kReplacement;
    if (d < low || d > high) {
      keep(d);
      return kReplacement;
    }
    result = result << 6 | (d & 0x3f);
    low = 0x80;
    high = 0xbf;
  }
  return result;
}

template <typename T>
T *grow(T *items, size_t count) {
  auto p = static_cast<T *>(std::realloc(items, count * sizeof(T)));
  if (!p) {
    a68_flush_output();
    a68_write_all(2, "Virtual memory exhausted\n", 25);
    std::_Exit(128 + 6);
  }
  return p;
}

// A string of the program in UTF-8.  TEXT is null if it has a character
// without an encoding.
class Utf8 {
 public:
  explicit Utf8(a68_obj *string) {
    auto row = reinterpret_cast<a68_row *>(string);
    int64_t n = a68_elems(string), stride = row->dim[0].stride;
    if (static_cast<size_t>(n) * 4 + 1 > sizeof fixed_)
      text = heap_ = grow<char>(nullptr, static_cast<size_t>(n) * 4 + 1);
    else
      text = fixed_;
    for (int64_t i = 0; i < n; i++) {
      int32_t c =
          *static_cast<int32_t *>(a68_elem_at(string, i * stride, 4));
      if (!is_character(c)) {
        text = nullptr;
        return;
      }
      length += encode(c, text + length);
    }
    text[length] = 0;
  }
  ~Utf8() { std::free(heap_); }
  Utf8(const Utf8 &) = delete;
  Utf8 &operator=(const Utf8 &) = delete;

  char *text;
  size_t length = 0;

 private:
  char *heap_ = nullptr;
  char fixed_[1024];
};

a68_obj *string_of(a68_mut *mut, const char *text) {
  auto at = reinterpret_cast<const unsigned char *>(text);
  int32_t *characters = grow<int32_t>(nullptr, std::strlen(text) + 1);
  int64_t n = 0;
  for (;;) {
    int32_t c = decode([&] { return *at ? *at++ : -1; }, [&](int) { at--; });
    if (c < 0)
      break;
    characters[n++] = c;
  }
  a68_obj *result = a68_string(mut, characters, n);
  std::free(characters);
  return result;
}

#ifdef _WIN32
wchar_t *wide(const char *text) {
  int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
  wchar_t *result = grow<wchar_t>(nullptr, static_cast<size_t>(n) + 1);
  MultiByteToWideChar(CP_UTF8, 0, text, -1, result, n);
  return result;
}

char *narrow(const wchar_t *text) {
  int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr,
                              nullptr);
  char *result = grow<char>(nullptr, static_cast<size_t>(n) + 1);
  WideCharToMultiByte(CP_UTF8, 0, text, -1, result, n, nullptr, nullptr);
  return result;
}
#endif

// ---------------------------------------------------------------------------
// Files.
// ---------------------------------------------------------------------------

struct File {
  int system;  // the descriptor of the system, -1 after fclose
  int kept;    // a byte that was read but belongs to the next read, or -1
};

// Guards the files and the input.  The holder can wait for input, so that the
// others must be inactive for the collector while they wait for the lock.
Lock files_lock;

class FilesGuard {
 public:
  explicit FilesGuard(a68_mut *mut) : held_(a68_threads_run) {
    if (held_ && !files_lock.try_lock())
      gc_deactivate_for_call(mut, wait, nullptr);
  }
  ~FilesGuard() {
    if (held_)
      files_lock.unlock();
  }
  FilesGuard(const FilesGuard &) = delete;
  FilesGuard &operator=(const FilesGuard &) = delete;

 private:
  static void *wait(a68_mut *, void *) {
    files_lock.lock();
    return nullptr;
  }
  bool held_;
};

// Call F, which can wait for input and does not use the heap, with the files
// locked.
template <typename F>
void with_input(a68_mut *mut, F f) {
  if (!a68_threads_run) {
    f();
    return;
  }
  gc_deactivate_for_call(
      mut,
      [](a68_mut *, void *data) -> void * {
        Guard guard(files_lock);
        (*static_cast<F *>(data))();
        return nullptr;
      },
      &f);
}

File standard[3] = {{0, -1}, {1, -1}, {2, -1}};
File *files = nullptr;
size_t file_count = 0;

unsigned char input[8192];  // of descriptor 0
size_t input_used = 0, input_size = 0;

File *file_of(int fd) {
  if (fd >= 0 && fd < 3)
    return &standard[fd];
  if (fd < 3 || static_cast<size_t>(fd) - 3 >= file_count ||
      files[fd - 3].system < 0)
    return nullptr;
  return &files[fd - 3];
}

enum { READ = 1, WRITE = 2, TRUNCATE = 4, CREATE = 8 };

int system_open(const char *path, int how, int mode) {
  int flags = (how & READ) && (how & WRITE) ? O_RDWR
              : how & WRITE                 ? O_WRONLY
                                            : O_RDONLY;
  if (how & TRUNCATE)
    flags |= O_TRUNC;
  if (how & CREATE)
    flags |= O_CREAT;
#ifdef _WIN32
  wchar_t *name = wide(path);
  // Only the permission to write exists.
  int fd = _wopen(name, flags | _O_BINARY | _O_NOINHERIT,
                  mode & 0200 ? _S_IREAD | _S_IWRITE : _S_IREAD);
  std::free(name);
  return fd;
#else
  int fd;
  do
    fd = open(path, flags | O_CLOEXEC, static_cast<mode_t>(mode));
  while (fd < 0 && errno == EINTR);
  return fd;
#endif
}

void system_close(int fd) {
#ifdef _WIN32
  _close(fd);
#else
  close(fd);
#endif
}

// Open a file; its descriptor or -1.
int open_file(const char *path, int how, int mode = 0) {
  int fd = system_open(path, how, mode);
  if (fd < 0) {
    note_error();
    program_errno = last_error;
    return -1;
  }
  program_errno = last_error;
  files = grow(files, file_count + 1);
  files[file_count] = {fd, -1};
  return static_cast<int>(file_count++) + 3;
}

// Read up to SIZE bytes; 0 at the end and after an error, which is noted.
size_t system_read(int fd, unsigned char *to, size_t size) {
  for (;;) {
#ifdef _WIN32
    auto n = _read(fd, to, static_cast<unsigned>(size));
#else
    auto n = read(fd, to, size);
#endif
    if (n >= 0)
      return static_cast<size_t>(n);
    if (errno != EINTR) {
      note_error();
      return 0;
    }
  }
}

int read_byte(int fd) {
  File *file = file_of(fd);
  if (!file || fd == 1 || fd == 2) {
    last_error = kEBADF;
    return -1;
  }
  if (file->kept >= 0) {
    int c = file->kept;
    file->kept = -1;
    return c;
  }
  if (fd == 0) {
    if (input_used == input_size) {
      a68_flush_output();
      input_used = 0;
      input_size = system_read(0, input, sizeof input);
      if (input_size == 0)
        return -1;
    }
    return input[input_used++];
  }
  unsigned char c;
  return system_read(file->system, &c, 1) == 1 ? c : -1;
}

bool write_file(int fd, const char *data, size_t length) {
  if (fd == 1) {
    a68_write_output(data, length);
    return true;
  }
  File *file = fd == 0 ? nullptr : file_of(fd);
  if (!file) {
    last_error = kEBADF;
    return false;
  }
  if (fd == 2)
    a68_flush_output();
  if (!a68_write_all(file->system, data, length)) {
    note_error();
    return false;
  }
  return true;
}

// The size of a file, 0 for a pipe or a device, or -1 after an error.
int64_t system_size(int fd) {
#ifdef _WIN32
  struct _stat64 s;
  if (_fstat64(fd, &s) != 0) {
    note_error();
    return -1;
  }
  return (s.st_mode & _S_IFMT) == _S_IFREG ? s.st_size : 0;
#else
  struct stat s;
  if (fstat(fd, &s) != 0) {
    note_error();
    return -1;
  }
  return S_ISREG(s.st_mode) || S_ISDIR(s.st_mode) ? s.st_size : 0;
#endif
}

// Go to the position AT, or get the current one if AT is null.
int64_t system_seek(int fd, const int64_t *at) {
#ifdef _WIN32
  auto handle = reinterpret_cast<HANDLE>(_get_osfhandle(fd));
  DWORD type = GetFileType(handle), mode;
  // The device NUL accepts every position and stays at 0, as /dev/null.
  if (type == FILE_TYPE_CHAR && !GetConsoleMode(handle, &mode))
    return 0;
  if (type != FILE_TYPE_DISK) {
    last_error = kESPIPE;
    return -1;
  }
  int64_t n = _lseeki64(fd, at ? *at : 0, at ? SEEK_SET : SEEK_CUR);
#else
#ifdef __APPLE__
  // On Linux /dev/null accepts every position and stays at 0.
  struct stat s;
  if (fstat(fd, &s) == 0 && S_ISCHR(s.st_mode) && !isatty(fd))
    return 0;
#endif
  int64_t n = lseek(fd, at ? static_cast<off_t>(*at) : 0,
                    at ? SEEK_SET : SEEK_CUR);
#endif
  if (n < 0)
    note_error();
  return n;
}

// The descriptor of the system for fsize and lseek, or -1.
int descriptor(int fd) {
  File *file = file_of(fd);
  if (!file) {
    last_error = kEBADF;
    return -1;
  }
  if (fd == 1 || fd == 2)
    a68_flush_output();
  return file->system;
}

int64_t seek(int fd, int64_t offset, int whence) {
  int system = descriptor(fd);
  if (system < 0)
    return -1;
  int64_t current = system_seek(system, nullptr);
  if (current < 0)
    return -1;
  File *file = file_of(fd);
  if (fd == 0)
    current -= static_cast<int64_t>(input_size - input_used);
  if (file->kept >= 0)
    current--;
  int64_t to = -1;
  if (whence == 0) {
    to = a68_add_l(current, offset);
  } else if (whence == 1) {
    int64_t size = system_size(system);
    if (size < 0)
      return -1;
    to = a68_add_l(size, offset);
  } else if (whence == 2) {
    to = offset;
  }
  // A device that has no position accepts a negative one.
  int64_t result = system_seek(system, &to);
  if (result < 0)
    return -1;
  if (fd == 0)
    input_used = input_size = 0;
  file->kept = -1;
  return result;
}

int32_t read_character(int fd) {
  return decode([&] { return read_byte(fd); },
                [&](int byte) { file_of(fd)->kept = byte; });
}

int argument_count = 0;
char **arguments = nullptr;

int32_t put_string(int fd, a68_obj *string) {
  Utf8 s(string);
  bool ok = false;
  if (!s.text)
    last_error = kEILSEQ;
  else
    ok = write_file(fd, s.text, s.length);
  program_errno = last_error;
  return ok ? static_cast<int32_t>(s.length) : 0;
}

}  // namespace

void a68_set_arguments(int argc, char **argv) {
  argument_count = argc;
  arguments = argv;
#ifdef _WIN32
  // Those of main are not in UTF-8.
  int n;
  wchar_t **w = CommandLineToArgvW(GetCommandLineW(), &n);
  if (!w)
    return;
  arguments = grow<char *>(nullptr, static_cast<size_t>(n) + 1);
  for (int i = 0; i < n; i++)
    arguments[i] = narrow(w[i]);
  argument_count = n;
  LocalFree(w);
#endif
}

void a68_missing_key(a68_obj *key, const char *mode, const char *file,
                     int line) {
  Utf8 k(key);
  size_t size = k.length + 100;
  char *text = grow<char>(nullptr, size);
  std::snprintf(text, size, "key \"%s\" not in %s", k.text ? k.text : "?", mode);
  a68_error(file, line, text);
}

extern "C" {

void a68_puts(const char *text, size_t length) {
  a68_write_output(text, length);
  program_errno = last_error;
}

void a68_puts_char(int32_t c) {
  char bytes[4];
  if (is_character(c))
    a68_write_output(bytes, encode(c, bytes));
  else
    last_error = kEILSEQ;
  program_errno = last_error;
}

void a68_posix_posixexit(a68_mut *, int32_t status) { a68_exit(status); }

void a68_posix_puts(a68_mut *, a68_obj *string) { put_string(1, string); }

int32_t a68_posix_fputs(a68_mut *mut, int32_t fd, a68_obj *string) {
  if (fd == 1)
    return put_string(fd, string);
  FilesGuard guard(mut);
  return put_string(fd, string);
}

int32_t a68_posix_fputc(a68_mut *mut, int32_t fd, int32_t c) {
  char bytes[4];
  if (!is_character(c))
    return -1;
  size_t length = encode(c, bytes);
  if (fd == 1) {
    a68_write_output(bytes, length);
    return c;
  }
  FilesGuard guard(mut);
  return write_file(fd, bytes, length) ? c : -1;
}

int32_t a68_posix_putchar(a68_mut *mut, int32_t c) {
  return a68_posix_fputc(mut, 1, c);
}

int32_t a68_posix_fgetc(a68_mut *mut, int32_t fd) {
  if (fd == 0) {
    FilesGuard guard(mut);
    if (input_size - input_used >= 4)
      return read_character(fd);  // without waiting
  }
  int32_t c = -1;
  with_input(mut, [&] { c = read_character(fd); });
  return c;
}

int32_t a68_posix_getchar(a68_mut *mut) { return a68_posix_fgetc(mut, 0); }

// COUNT characters, or a line with its end if COUNT is not positive.
a68_obj *a68_posix_fgets(a68_mut *mut, int32_t fd, int32_t count) {
  int32_t *text = nullptr;
  size_t n = 0, room = 0;
  with_input(mut, [&] {
    while (count <= 0 || n < static_cast<size_t>(count)) {
      int32_t c = read_character(fd);
      if (c == -1)
        break;
      if (n == room)
        text = grow(text, room = room ? 2 * room : 128);
      text[n++] = c;
      if (count <= 0 && c == '\n')
        break;
    }
  });
  a68_obj *string = a68_string(mut, text, static_cast<int64_t>(n));
  std::free(text);
  return a68_location(mut, string);
}

a68_obj *a68_posix_gets(a68_mut *mut, int32_t count) {
  return a68_posix_fgets(mut, 0, count);
}

int32_t a68_posix_fopen(a68_mut *mut, a68_obj *path, int32_t flags) {
  FilesGuard guard(mut);
  Utf8 p(path);
  if (!p.text) {
    program_errno = last_error = kEFAULT;
    return -1;
  }
  if (static_cast<uint32_t>(flags) == 0x99999999u) {  // file_o_default
    const int ways[] = {READ | WRITE, READ, WRITE};
    for (int how : ways) {
      int fd = open_file(p.text, how);
      if (fd >= 0)
        return fd;
    }
    return -1;
  }
  int access = flags & 3, truncate = flags & 8 ? TRUNCATE : 0;
  if (access == 0) {
    if (truncate) {
      // This needs the permission to write.
      int fd = system_open(p.text, WRITE | TRUNCATE, 0);
      if (fd < 0) {
        note_error();
        program_errno = last_error;
        return -1;
      }
      system_close(fd);
    }
    return open_file(p.text, READ);
  }
  return open_file(p.text, (access == 1 ? WRITE : READ | WRITE) | truncate);
}

int32_t a68_posix_fcreate(a68_mut *mut, a68_obj *path, int32_t mode) {
  FilesGuard guard(mut);
  Utf8 p(path);
  if (!p.text) {
    program_errno = last_error = kEFAULT;
    return -1;
  }
  return open_file(p.text, WRITE | CREATE | TRUNCATE, mode & 07777);
}

int32_t a68_posix_fconnect(a68_mut *, a68_obj *, int32_t) {
  program_errno = last_error = kEINVAL;
  return -1;
}

int32_t a68_posix_fclose(a68_mut *mut, int32_t fd) {
  FilesGuard guard(mut);
  File *file = file_of(fd);
  int32_t result = 0;
  if (!file) {
    last_error = kEBADF;
    result = -1;
  } else {
    file->kept = -1;
    if (fd > 2) {
      system_close(file->system);
      file->system = -1;
    }
  }
  program_errno = last_error;
  return result;
}

int64_t a68_posix_fsize(a68_mut *mut, int32_t fd) {
  FilesGuard guard(mut);
  int system = descriptor(fd);
  int64_t n = system < 0 ? -1 : system_size(system);
  if (n < 0)
    program_errno = last_error;
  return n;
}

int64_t a68_posix_lseek(a68_mut *mut, int32_t fd, int64_t offset,
                        int32_t whence) {
  FilesGuard guard(mut);
  int64_t n = seek(fd, offset, whence);
  program_errno = last_error;
  return n;
}

int32_t a68_posix_errno(a68_mut *) { return program_errno; }

a68_obj *a68_posix_strerror(a68_mut *mut, int32_t number) {
  for (const Error &e : errors)
    if (e.number == number)
      return string_of(mut, e.text);
  char text[40];
  std::snprintf(text, sizeof text, "Unknown error %d",
                static_cast<int>(number));
  return string_of(mut, text);
}

void a68_posix_perror(a68_mut *mut, a68_obj *prefix) {
  FilesGuard guard(mut);
  Utf8 p(prefix);
  if (p.text)
    write_file(2, p.text, p.length);
  const char *text = "Unknown error";
  for (const Error &e : errors)
    if (e.number == program_errno)
      text = e.text;
  write_file(2, ": ", 2);
  write_file(2, text, std::strlen(text));
  write_file(2, "\n", 1);
}

int32_t a68_posix_argc(a68_mut *) { return argument_count; }

a68_obj *a68_posix_argv(a68_mut *mut, int32_t n) {
  return string_of(mut, n < 1 || n > argument_count ? "" : arguments[n - 1]);
}

a68_obj *a68_posix_getenv(a68_mut *mut, a68_obj *name) {
  Utf8 n(name);
  if (!n.text || n.length == 0)
    return string_of(mut, "");
#ifdef _WIN32
  wchar_t *key = wide(n.text);
  DWORD size = GetEnvironmentVariableW(key, nullptr, 0);
  wchar_t *value = grow<wchar_t>(nullptr, size_t{size} + 1);
  value[0] = 0;
  GetEnvironmentVariableW(key, value, size);
  char *text = narrow(value);
  a68_obj *result = string_of(mut, text);
  std::free(text);
  std::free(value);
  std::free(key);
  return result;
#else
  const char *value = std::getenv(n.text);
  return string_of(mut, value ? value : "");
#endif
}

}  // extern "C"
