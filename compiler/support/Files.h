// Access to files for the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "support/String.h"

namespace a68c {

// Names of files are strings of bytes.  On Windows a byte is one character
// of the name (ISO-8859-1).
namespace Files {

// The separator of directories: a backslash on Windows, else a slash.
extern const jchar separatorChar;

// Whether NAME can name a file at all: it has no NUL character, and on
// Windows no control character and no '<', '>', '"', '|', '?', '*', and a
// ':' only after the letter of a drive.
bool isValidName(const String &name);
bool exists(const String &name);
bool isDirectory(const String &name);
// Whether the file NAME exists and can be read.
bool isReadable(const String &name);
bool isAbsolute(const String &name);
// The content of the file NAME in TEXT; false if it cannot be read.
bool readAllBytes(const String &name, String &text);
// TEXT as the new content of the file NAME; false if it cannot be written.
bool write(const String &name, const String &text);
// Creates a new directory for temporary files that only the user can read, and
// returns its name, or null if that fails.
String createTemporaryDirectory();
// Delete a file, and an empty directory.
void remove(const String &name);
void removeDirectory(const String &name);
// The canonical path of the existing file NAME, with the names of its
// directories as the file system has them, or null if there is none.
String realPath(const String &name);
// The home directory: $HOME, else the one of the user.
String homeDirectory();
// The directory of the program that is running, or null if it is unknown.
String programDirectory();
// The value of the environment variable NAME, or null.
String environment(const char *name);

}  // namespace Files

}  // namespace a68c
