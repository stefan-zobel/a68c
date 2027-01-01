// C++ port of a68j's Pragmat.java, itself a port of ga68's
// a68-parser-pragmat.cc: handling of compiler pragmats.
// Original: Copyright (C) 2025 Jose E. Marchesi.
// Written by Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/Pragmat.h"

#include "front/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

namespace Pragmat {

static jchar at(String s, int p);
static int strncmp(String s, int p, String t, int n);
static int skipWhitespaces(A68 &a68, String s, int p);
static int parseWord(A68 &a68, String s, int p, Ref<String> w);

// *(P) for an index into S: the character, or NUL at/after the end.
static jchar at(String s, int p) {
  return p >= 0 && p < s.length() ? s.charAt(p) : '\0';
}

// strncmp (S + P, T, N) for an index P into S.
static int strncmp(String s, int p, String t, int n) {
  for (int i = 0; i < n; i++) {
    jchar a = at(s, p + i);
    jchar b = i < t.length() ? t.charAt(i) : '\0';
    if (a != b) {
      return a - b;
    }
    if (a == '\0') {
      return 0;
    }
  }
  return 0;
}

// Utility macros useful for parsing pragmat contents.

// SKIP_WHITESPACES (P): returns the advanced P.
static int skipWhitespaces(A68 &a68, String s, int p) {
  while (CType::isSpace(at(s, p))) {
    p++;
  }
  return p;
}

// PARSE_WORD (P, W): stores the word in W and returns the advanced P.
static int parseWord(A68 &a68, String s, int p, Ref<String> w) {
  StringBuilder sb;
  while (CType::isAlpha(at(s, p))) {
    sb.append(at(s, p++));
  }
  w.set(sb.toString());
  return p;
}

// Parse a string denotation and return its value in an allocated buffer in
// *STR. It is up to the caller to dispose of the allocated memory.
//
// This function returns a pointer to the character following the string
// denotation in P, or P in case of parse error.
//
// In case of parse error *STR is also set to NULL.
//
// Here: P is an index into TEXT.
int parseStringDenotation(A68 &a68, String text, int p, Ref<String> str) {
  int orig = p;
  // C: char *s = (char *) xmalloc (2 * strlen (p));
  StringBuilder s;

  {
    if (at(text, p++) != '\"') {
      goto error;
    }
    while (at(text, p) != '\0' && at(text, p) != '\"') {
      if (at(text, p) == '\'' && at(text, p + 1) == '\"') {
        s.append('\"');
        p += 2;
      } else {
        s.append(at(text, p));
        p++;
      }
    }
    if (at(text, p) != '\"') {
      goto error;
    }

    // Sic: in C the buffer S is never NUL-terminated, so the string
    // returned in *STR is followed by whatever the uninitialised
    // xmalloc'ed memory contains. Here it is just the collected
    // characters.
    str.set(s.toString());
    return p + 1;
  }
error:
  // C: free (s);
  str.set(nullptr);
  return orig;
}

// PR access MODULE in "filename" PR
//
// Here: PRAGMAT is an index into NPRAGMAT (p); returns an index into
// it, or -1 for NULL.
int handleAccessInPragmat(A68 &a68, Node *p, int pragmat, int pos) {
  String text = p->info->pragmat;
  int beginning = pragmat;
  pragmat = skipWhitespaces(a68, text, pragmat);
  // Parse module name.
  Ref<String> moduleRef = box<String>(nullptr);
  pragmat = parseWord(a68, text, pragmat, moduleRef);
  String module = moduleRef.get();
  if (module.isEmpty()) {
    a68.diagnostics->errorInPragmat(p, pos + pragmat - beginning,
                                    "invalid pragmat: expected module name after %<access%>");
    return -1;
  }
  pragmat = skipWhitespaces(a68, text, pragmat);
  // Parse "in "
  // Sic: only the first two characters of "in " are compared, but three
  // characters are skipped below.
  if (strncmp(text, pragmat, "in ", 2) != 0) {
    a68.diagnostics->errorInPragmat(p, pos + pragmat - beginning,
                                    "invalid pragmat: expected %<in%> after module name");
    return -1;
  }
  pragmat += 3;
  pragmat = skipWhitespaces(a68, text, pragmat);
  // Parse a string denotation.
  Ref<String> filenameRef = box<String>(nullptr);
  pragmat = parseStringDenotation(a68, text, pragmat, filenameRef);
  String filename = filenameRef.get();
  if (filename == nullptr) {
    int off = pos + pragmat - beginning;
    Ref<String> found = box<String>(nullptr);
    pragmat = parseWord(a68, text, pragmat, found);
    a68.diagnostics->errorInPragmat(p, off, "in %<access%> pragmat, expected string, found %qs", found.get());
    return -1;
  }

  // Normalize module indicant to upper-case.
  StringBuilder q = StringBuilder(module.length());
  for (int i = 0; i < module.length(); ++i) {
    q.append(CType::toUpper(module.charAt(i)));
  }
  module = q.toString();

  // Add entry in the module files map.
  // C: const char **pmodule = A68_MODULE_FILES->get (module);
  bool pmodule = a68.moduleFiles.containsKey(module);
  if (pmodule) {
    a68.diagnostics->errorInPragmat(p, pos + pragmat - beginning,
                                    "module %qs cannot appear in multiple %<access%> pragmats", module);
    return -1;
  }

  pragmat = skipWhitespaces(a68, text, pragmat);
  // Skip closing PR or PRAGMAT.
  if (p->info->pragmatType == STYLE_I_PRAGMAT_SYMBOL) {
    pragmat += 2;
  } else if (p->info->pragmatType == STYLE_I_PRAGMAT_BEGIN_SYMBOL) {
    pragmat += 2;
  } else {
    pragmat += 7;
  }

  a68.moduleFiles.put(module, filename);
  // C: free (filename);
  return pragmat;
}

// Parse and action on a pragmat.
void handlePragmat(A68 &a68, Node *p) {
  String text = p->info->pragmat;
  if (text != nullptr &&
      (p->info->pragmatType == STYLE_I_PRAGMAT_SYMBOL ||
       p->info->pragmatType == STYLE_I_PRAGMAT_BEGIN_SYMBOL || p->info->pragmatType == BOLD_PRAGMAT_SYMBOL)) {
    int pragmat = 0;
    // Process pragmat commands.
    do {
      pragmat = skipWhitespaces(a68, text, pragmat);
      // Skip PR or PRAGMAT.
      if (p->info->pragmatType == STYLE_I_PRAGMAT_SYMBOL) {
        pragmat += 2;
      } else if (p->info->pragmatType == STYLE_I_PRAGMAT_BEGIN_SYMBOL) {
        pragmat += 2;
      } else {
        pragmat += 7;
      }
      pragmat = skipWhitespaces(a68, text, pragmat);
      // Get first word in pragmat and dispatch.
      pragmat = skipWhitespaces(a68, text, pragmat);
      StringBuilder wordBuf;
      // Sic: newlines are accepted as part of the word.
      while (CType::isAlpha(at(text, pragmat)) || at(text, pragmat) == '\n') {
        wordBuf.append(at(text, pragmat++));
      }
      String word = wordBuf.toString();

      if (word.equals("access")) {
        // C: pragmat - NPRAGMAT (p); NPRAGMAT (p) is index 0.
        pragmat = handleAccessInPragmat(a68, p, pragmat, pragmat - 0);
        if (pragmat == -1) {
          break;
        }
      } else if (word.equals("include")) {
        // Include pragmats are handled in the scanner.
        return;
      } else {
        // C: pragmat - NPRAGMAT (p); NPRAGMAT (p) is index 0.
        a68.diagnostics->errorInPragmat(p, pragmat - 0, "unrecognized pragmat %qs", word);
        break;
      }
    } while (at(text, pragmat) != '\0');
  }
}

// Entry point: handle all pragmats in the given parse tree.
void handlePragmats(A68 &a68, Node *p) {
  for (; p != nullptr; p = p->next) {
    handlePragmats(a68, p->sub);
    handlePragmat(a68, p);
  }
}

}  // namespace Pragmat
}  // namespace a68c
