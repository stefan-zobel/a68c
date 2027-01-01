// C++ port of a68j's Imports.java, itself a port of ga68's
// a68-imports.cc: importing Algol 68 module interfaces.
// Original: Copyright (C) 2025 Jose E. Marchesi,
//           Copyright (C) 2010-2026 Free Software Foundation, Inc.
// Written by Jose E. Marchesi.
//
// The following utility functions have been adapted from the Go front-end:
//
//   a68_open_packet
//   a68_try_packet_in_directory
//   a68_try_suffixes
//   a68_find_export_data
//   a68_find_object_export_data
//   a68_read_export_data
//
//
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/Imports.h"

#include "front/All.h"
#include "support/Files.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

namespace Imports {

static jchar at(String s, int i);
static void skipWhitespaces(A68 &a68, String s, int *p);
static String parseBasename(A68 &a68, String s, int *p);
static String parseIndicant(A68 &a68, String s, int *p);
static int lbasenamePos(String filename);
static bool isAbsolutePath(String f);
static bool isDirSeparator(jchar c);
static String getPacketExports(A68 &a68, String filename, String relativeImportPath);
static int dint8(A68 &a68, String data, long long size, long long *pos);
static int duint8(A68 &a68, String data, long long size, long long *pos);
static int duint16(A68 &a68, String data, long long size, long long *pos);
static long long doffset(A68 &a68, String data, long long size, long long *pos);
static String dstr(A68 &a68, String data, long long size, long long *pos);
static String ggcStrdup(String s);
static void encodedModeFree(A68 &a68, EncodedMode *em);
static EncodedMode *getEncodedMode(EncodedModesMap *encodedModes, long long offset);
static Moid *completeEncodedMode(A68 &a68, EncodedModesMap *encodedModes, long long offset);
static void replaceSubmode(A68 &a68, Moid *t, Moid *m, Moid *r);
static void replaceEquivalentMode(A68 &a68, Moif *moif, Moid *m, Moid *r);
static bool decodeModes(A68 &a68, Moif *moif, EncodedModesMap *encodedModes, String data, long long posIn,
                        long long moifPos, long long *ppos, Ref<String> errstr);
static bool decodeExtracts(A68 &a68, Moif *moif, EncodedModesMap *encodedModes, String data, long long posIn,
                           long long *ppos, Ref<String> errstr);
static bool decodeMoifs(A68 &a68, String data, Ref<String> errstr);

// ------------------------------------------------------------------
// Definitions from a68.h.
// ------------------------------------------------------------------

// ga68 export format definitions. See ga68-exports.pk.

// The character at index I of S, or NUL past its end (as a C string).
static jchar at(String s, int i) {
  return i < s.length() ? s.charAt(i) : '\0';
}

// ------------------------------------------------------------------
// Module maps.
// ------------------------------------------------------------------

// A few macros to aid parsing of module map strings below.

// SKIP_WHITESPACES (P)
static void skipWhitespaces(A68 &a68, String s, int *p) {
  while (CType::isSpace(at(s, p[0]))) {
    p[0]++;
  }
}

// PARSE_BASENAME (P, W): returns W.
static String parseBasename(A68 &a68, String s, int *p) {
  StringBuilder w;
  while (at(s, p[0]) != '=' && !CType::isSpace(at(s, p[0])) && at(s, p[0]) != '\0') {
    w.append(at(s, p[0]++));
  }
  return w.toString();
}

// PARSE_INDICANT (P, W): returns W.
static String parseIndicant(A68 &a68, String s, int *p) {
  StringBuilder w;
  if (CType::isAlpha(at(s, p[0]))) {
    w.append(at(s, p[0]++));
    while (CType::isAlpha(at(s, p[0])) || CType::isDigit(at(s, p[0])) || at(s, p[0]) == '_') {
      if (at(s, p[0]) == '_') {
        p[0]++;
      } else {
        w.append(at(s, p[0]++));
      }
    }
  }
  return w.toString();
}

// Parse module map information in MAP and add entries to A68_MODULE_FILES
// accordingly. Existing entries in the map are overridden without warning.
//
// If MAP is not a valid module map specification then this function
// returns `false' and sets *ERRMSG to some explanatory message. Otherwise it
// returns `true' and sets *ERRMSG to NULL.
bool processModuleMap(A68 &a68, String map, Ref<String> errmsg) {
  int p[] = {0};

  while (at(map, p[0]) != '\0') {
    String filename;
    skipWhitespaces(a68, map, p);
    filename = parseBasename(a68, map, p);

    if (at(map, p[0]) != '=') {
      errmsg.set("expected = after filename");
      return false;  // C: goto error
    }
    p[0]++;

    // Parse one or more joined module indicants.
    while (at(map, p[0]) != ':' && at(map, p[0]) != '\0') {
      String module;
      skipWhitespaces(a68, map, p);
      module = parseIndicant(a68, map, p);
      if (at(module, 0) == '\0') {
        errmsg.set("expected module indicant");
        return false;  // C: goto error
      }

      skipWhitespaces(a68, map, p);
      if (at(map, p[0]) != ',' && at(map, p[0]) != ':' && at(map, p[0]) != '\0') {
        errmsg.set("expected comma or end of string after module indicant");
        return false;  // C: goto error
      }

      StringBuilder q;
      for (int i = 0; i < module.length(); ++i) {
        q.append(CType::toUpper(module.charAt(i)));
      }
      module = q.toString();
      a68.moduleFiles.put(module, filename);

      if (at(map, p[0]) == ',') {
        p[0]++;
      }
    }

    skipWhitespaces(a68, map, p);
    if (at(map, p[0]) != ':' && at(map, p[0]) != '\0') {
      errmsg.set("expected semicolon or end of string");
      return false;  // C: goto error
    }

    if (at(map, p[0]) == ':') {
      p[0]++;
    }
  }

  errmsg.set(nullptr);
  return true;
}

// ------------------------------------------------------------------
// Reading export data from files.
// ------------------------------------------------------------------

// Look for export data in the file FILENAME with the content CONTENT.
static String findExportData(A68 &a68, String filename, String content) {
  // See if we can read this as an object file.
  String exports = ElfSection::findObjectExportData(a68, filename, content);
  if (exports != nullptr) {
    return exports;
  }

  if (content.length() < A68_EXPORT_MAGIC_LEN) {
    return nullptr;
  }

  // Check for a file containing nothing but Algol 68 export data.
  if (content[0] == 0x0a && content[1] == 0x68) {
    // read whole file.
    return content;
  }

  // See if we can read this as an archive.
  if (content.length() < 8) {
    a68.diagnostics->error(nullptr, "read %qs failed", filename);
    return nullptr;
  }
  // Reading .a archives (a68-imports-archive.cc) is out of the scope of
  // this port. Returning NULL here makes the caller report that the file
  // contains no export data.
  return nullptr;
}

// libiberty lbasename (Unix): the part of FILENAME after the last '/'.
static int lbasenamePos(String filename) {
  return filename.lastIndexOf('/') + 1;
}

// Given *PFILENAME, where *PFILENAME does not exist, try various suffixes.
// If we find one, set *FILENAME to the one we found. Return the content of
// the file (null where C returns -1).
static String trySuffixes(A68 &a68, Ref<String> pfilename) {
  String content;
  String filename = pfilename.get() << ".m68";
  if (Files::readAllBytes(filename, content)) {
    pfilename.set(filename);
    return content;
  }

  int basenamePos = lbasenamePos(pfilename.get());
  String basename = pfilename.get().substring(basenamePos);

  // C: #if TARGET_MACHO, Macos uses .dylib as extension for libraries;
  // #elif TARGET_PECOFF, Windows uses .dll, maybe prefixed with lib.
  // Only the branch for the x86_64-linux target is ported:
  // Other supported systems use .so.
  filename = pfilename.get().substring(0, basenamePos) << "lib" << basename << ".so";
  if (Files::readAllBytes(filename, content)) {
    pfilename.set(filename);
    return content;
  }

  filename = pfilename.get().substring(0, basenamePos) << "lib" << basename << ".a";
  if (Files::readAllBytes(filename, content)) {
    pfilename.set(filename);
    return content;
  }

  filename = pfilename.get() << ".o";
  if (Files::readAllBytes(filename, content)) {
    pfilename.set(filename);
    return content;
  }

  return nullptr;
}

// Try to find the export data for FILENAME.
static String tryPacketInDirectory(A68 &a68, String filename) {
  Ref<String> foundFilename = box<String>(filename);
  String content = trySuffixes(a68, foundFilename);
  if (content == nullptr) {
    return nullptr;
  }

  // The export data may not be in this file.
  String exports = findExportData(a68, foundFilename.get(), content);
  if (exports != nullptr) {
    return exports;
  }

  a68.diagnostics->error(nullptr, "file %qs exists but does not contain any export data",
                         foundFilename.get());
  return nullptr;
}

// IS_ABSOLUTE_PATH (Unix)
static bool isAbsolutePath(String f) {
  return at(f, 0) == '/';
}

// IS_DIR_SEPARATOR (Unix)
static bool isDirSeparator(jchar c) {
  return c == '/';
}

// Find import data in FILENAME.
//
// This searches the file system for FILENAME, reads exports information
// from it, and returns a buffer with the exports data. If the file is not
// found, this function returns NULL.
//
// When FILENAME is not an absolute path and does not start with ./ or
// ../, we use the search path provided by -I and -L options.
//
// When FILENAME does start with ./ or ../, we use RELATIVE_IMPORT_PATH
// as a prefix.
//
// When FILENAME does not exist, we try modifying FILENAME to find the
// file. We use the first of these which exists:
//
// - We append ".m68".
// - a68j (JVM): we turn the base of FILENAME into libFILENAME.jar, a
// library jar (libraryJar).
// - We turn the base of FILENAME info libFILENAME.so.
// - We turn the base of FILENAME into libFILENAME.a.
// - We append ".o".
//
//
// When using a search path, we apply each of these transformations at
// each entry on the search path before moving on to the next entry. If the
// file exists, but does not contain Algol 68 export data, we stop; we do not
// keep looking for another file with the same name later in the search
// path.
static String getPacketExports(A68 &a68, String filename, String relativeImportPath) {
  String exports;

  bool isLocal;
  if (isAbsolutePath(filename)) {
    isLocal = true;
  } else if (at(filename, 0) == '.' && (at(filename, 1) == '\0' || isDirSeparator(at(filename, 1)))) {
    isLocal = true;
  } else if (at(filename, 0) == '.' && at(filename, 1) == '.' &&
             (at(filename, 2) == '\0' || isDirSeparator(at(filename, 2)))) {
    isLocal = true;
  } else {
    isLocal = false;
  }

  String fn = filename;
  if (isLocal && !isAbsolutePath(filename) && !relativeImportPath.isEmpty()) {
    if (fn.equals(".")) {
      // A special case.
      fn = relativeImportPath;
    } else if (at(fn, 0) == '.' && at(fn, 1) == '.' && (at(fn, 2) == '\0' || isDirSeparator(at(fn, 2)))) {
      // We are going to join relative_import_path and fn, and it will
      // look like DIR/../PATH. BUt DIR does not necessarily exist in
      // this case, and if it doesn't the use of .. will fail although
      // it shouldn't.
      int index;
      for (index = relativeImportPath.length() - 1;
           index > 0 && !isDirSeparator(relativeImportPath.charAt(index)); index--) {
        // Empty.
      }
      if (index > 0) {
        fn = relativeImportPath.substring(0, index) << fn.substring(2);
      } else {
        fn = relativeImportPath << '/' << fn;
      }
    } else {
      fn = relativeImportPath << '/' << fn;
    }
    isLocal = false;
  }

  if (!isLocal) {
    for (String path : a68.importPaths) {
      if (!path.isEmpty() && path.charAt(path.length() - 1) != '/') {
        path += '/';
      }
      path += fn;
      exports = tryPacketInDirectory(a68, path);
      if (exports != nullptr) {
        return exports;
      }
    }
  }

  return tryPacketInDirectory(a68, fn);
}

// ------------------------------------------------------------------
// Decoding of exports data.
// ------------------------------------------------------------------

// The size of the target's pointer type, in bytes (x86-64).
static const int PTR_SIZE = 8;

// BYTES_BIG_ENDIAN (x86-64).
static const bool BYTES_BIG_ENDIAN = false;

// Collection of decoding helper macros, to be exclusively used in the
// a68_decode_* functions below. POS is the position (C: pos, a local
// variable of the calling function) and SIZE the size of DATA.

// DINT8 (V): returns V.
static int dint8(A68 &a68, String data, long long size, long long *pos) {
  if (pos[0] + 1 > size) {
    throw DecodeError();  // C: goto decode_error
  }
  return data[(int)pos[0]++];
}

// DUINT8 (V): returns V.
static int duint8(A68 &a68, String data, long long size, long long *pos) {
  if (pos[0] + 1 > size) {
    throw DecodeError();  // C: goto decode_error
  }
  return data[(int)pos[0]++] & 0xff;
}

// DUINT16 (V): returns V.
static int duint16(A68 &a68, String data, long long size, long long *pos) {
  if (pos[0] + 2 > size) {
    throw DecodeError();  // C: goto decode_error
  }
  int p = (int)pos[0];
  int v;
  if (BYTES_BIG_ENDIAN) {
    v = ((data[p] & 0xff) << 8) | (data[p + 1] & 0xff);
  } else {
    v = ((data[p + 1] & 0xff) << 8) | (data[p] & 0xff);
  }
  pos[0] += 2;
  return v;
}

// DOFFSET (V): returns V.
//
// Sic: in C each byte is a uint8_t promoted to int, so
// the shift is a 32-bit shift: a byte at index 3 with its top bit set is
// sign-extended into the upper half of V, and shifts by 32 or more are
// undefined. ga68 (x86-64) computes them with a 32-bit shl %cl,
// i.e. with the shift count taken modulo 32, followed by a sign extension
// (cltq); Java's int shift has exactly these semantics.
// For the small offsets and sizes found in practice the result is the
// plain little-endian value.
static long long doffset(A68 &a68, String data, long long size, long long *pos) {
  if (pos[0] + PTR_SIZE > size) {
    throw DecodeError();  // C: goto decode_error
  }
  long long v = 0;
  int p = (int)pos[0];
  if (BYTES_BIG_ENDIAN) {
    for (int i = 0; i < PTR_SIZE; i++) {
      v = v | (long long)static_cast<int>(static_cast<unsigned>(data[p + i] & 0xff)
                                          << (((PTR_SIZE - i - 1) * 8) & 31));
    }
  } else {
    for (int i = 0; i < PTR_SIZE; i++) {
      v = v | (long long)static_cast<int>(static_cast<unsigned>(data[p + i] & 0xff) << ((i * 8) & 31));
    }
  }
  pos[0] += PTR_SIZE;
  return v;
}

// DSTR (V): returns V, NULL for an empty string.
//
// The encoded length includes the terminating NUL, which the C code
// copies along with the string. The Java string ends at the first NUL.
// Sic: if there is no NUL within the encoded length, C reads past the end
// of the copied string; here the string just ends there.
static String dstr(A68 &a68, String data, long long size, long long *pos) {
  int len;
  String str = nullptr;
  len = duint16(a68, data, size, pos);
  if (pos[0] + len > size) {
    throw DecodeError();  // C: goto decode_error
  }
  if (len > 0) {
    int p = (int)pos[0];
    int n = 0;
    while (n < len && data[p + n] != 0) {
      n++;
    }
    str = data.substring(p, p + n);
    pos[0] += len;
  }
  return str;
}

// ggc_strdup. Sic: ggc_strdup (NULL) crashes in C (strlen (NULL)); this
// happens for an extract with an empty (zero length) name.
static String ggcStrdup(String s) {
  if (s == nullptr) {
    throw InternalError("ggc_strdup (NULL)");
  }
  return s;
}

// Types to denote encoded modes.

// Free the memory used by an encoded mode.
static void encodedModeFree(A68 &a68, EncodedMode *em) {
  switch (em->kind) {
    case GA68_MODE_ROW: em->rowTriplets = nullptr; break;
    case GA68_MODE_STRUCT:
      // Note that the field names are installed in moids in
      // encoded_mode_to_moid, so we should not free them.
      em->sctFields = nullptr;
      break;
    case GA68_MODE_UNION: em->unionModes = nullptr; break;
    case GA68_MODE_PROC:
      // Sic: the argument names were installed in the packs of the
      // moids by complete_encoded_mode, so freeing them leaves the
      // TEXT of those packs dangling in C (use after free). Java
      // strings stay valid: only the references held here are
      // dropped.
      for (int i = 0; i < em->procNargs; i++) {
        em->procArgs[i]->argName = nullptr;
      }
      em->procArgs = nullptr;
      break;
    default: break;
  }
  // free (em): garbage collected.
}

// A collection of encoded modes indexed by offsets.

// *(encoded_modes.get (offset)). Sic: the C code dereferences the
// result without checking it, so an offset that does not denote a mode
// entry crashes ga68; here it throws NullPointerException.
static EncodedMode *getEncodedMode(EncodedModesMap *encodedModes, long long offset) {
  EncodedMode *em = encodedModes->get(offset);
  if (em == nullptr) {
    throw InternalError(String("no encoded mode at offset ") << Long::toUnsignedString(offset));
  }
  return em;
}

// Complete a encoded mode.
static Moid *completeEncodedMode(A68 &a68, EncodedModesMap *encodedModes, long long offset) {
  EncodedMode *em = getEncodedMode(encodedModes, offset);
  Moid *sub;
  Ref<Pack *> pack = box<Pack *>(nullptr);

  if (em->moid != nullptr) {
    return em->moid;
  }

  switch (em->kind) {
    case GA68_MODE_VOID: em->moid = a68.modes.VOID; break;
    case GA68_MODE_CHAR: em->moid = a68.modes.CHAR; break;
    case GA68_MODE_BOOL: em->moid = a68.modes.BOOL; break;
    case GA68_MODE_STRING: em->moid = a68.modes.FLEX_ROW_CHAR; break;
    case GA68_MODE_INT:
      switch (em->sizety) {
        case 0: em->moid = a68.modes.INT; break;
        case 1: em->moid = a68.modes.LONG_INT; break;
        case 2: em->moid = a68.modes.LONG_LONG_INT; break;
        case -1: em->moid = a68.modes.SHORT_INT; break;
        case -2: em->moid = a68.modes.SHORT_SHORT_INT; break;
        case 100: em->moid = a68.modes.WORD_INT; break;
        default: throw Parser::gccUnreachable();
      }
      break;
    case GA68_MODE_BITS:
      switch (em->sizety) {
        case 0: em->moid = a68.modes.BITS; break;
        case 1: em->moid = a68.modes.LONG_BITS; break;
        case 2: em->moid = a68.modes.LONG_LONG_BITS; break;
        case -1: em->moid = a68.modes.SHORT_BITS; break;
        case -2: em->moid = a68.modes.SHORT_SHORT_BITS; break;
        case 100: em->moid = a68.modes.WORD_BITS; break;
        default: throw Parser::gccUnreachable();
      }
      break;
    case GA68_MODE_BYTES:
      switch (em->sizety) {
        case 0: em->moid = a68.modes.BYTES; break;
        case 1: em->moid = a68.modes.LONG_BYTES; break;
        case 100: em->moid = a68.modes.WORD_BYTES; break;
        default: throw Parser::gccUnreachable();
      }
      break;
    case GA68_MODE_REAL:
      switch (em->sizety) {
        case 0: em->moid = a68.modes.REAL; break;
        case 1: em->moid = a68.modes.LONG_REAL; break;
        case 2: em->moid = a68.modes.LONG_LONG_REAL; break;
        case 100: em->moid = a68.modes.WORD_REAL; break;
        default: throw Parser::gccUnreachable();
      }
      break;
    case GA68_MODE_CMPL:
      switch (em->sizety) {
        case 0: em->moid = a68.modes.COMPLEX; break;
        case 1: em->moid = a68.modes.LONG_COMPLEX; break;
        case 2: em->moid = a68.modes.LONG_LONG_COMPLEX; break;
        case 100: em->moid = a68.modes.WORD_COMPLEX; break;
        default: throw Parser::gccUnreachable();
      }
      break;
    case GA68_MODE_NAME:
    case GA68_MODE_FLEX:
      // For recursive declarations.
      em->moid = ModeBuilder::createMode(a68, em->kind == GA68_MODE_NAME ? REF_SYMBOL : FLEX_SYMBOL, 0,
                                         nullptr, a68.modes.ERROR, nullptr);
      sub = completeEncodedMode(a68, encodedModes,
                                em->kind == GA68_MODE_NAME ? em->nameSubOffset : em->flexSubOffset);
      if (sub == nullptr) {
        // Free em->moid
        // Sic: em->moid is left set to the incomplete mode.
        return nullptr;
      }
      em->moid->sub = sub;
      break;
    case GA68_MODE_ROW:
      // XXX how to convey actual bounds.
      // For recursive declarations.
      em->moid = ModeBuilder::createMode(a68, ROW_SYMBOL, 0, nullptr, a68.modes.ERROR, nullptr);
      sub = completeEncodedMode(a68, encodedModes, em->rowSubOffset);
      if (sub == nullptr) {
        // Free em->moid
        // Sic: em->moid is left set to the incomplete mode.
        return nullptr;
      }
      em->moid->sub = sub;
      em->moid->dim = em->rowNdims;
      break;
    case GA68_MODE_STRUCT:
      // For recursive declarations.
      em->moid = ModeBuilder::createMode(a68, STRUCT_SYMBOL, 0, nullptr, nullptr, nullptr);
      pack.set(nullptr);
      for (int i = 0; i < em->sctNfields; i++) {
        // Note we have to do this from last field to first field,
        // because a68_add_mode_to_pack prepends to the list.
        int index = (em->sctNfields - 1 - i) & 0xffff;
        String fieldName = em->sctFields[index]->name;
        Moid *fieldMoid = completeEncodedMode(a68, encodedModes, em->sctFields[index]->modeOffset);
        if (fieldMoid == nullptr) {
          // XXX free em->moid
          em->moid = nullptr;
          return nullptr;
        }
        ModeBuilder::addModeToPack(a68, pack, fieldMoid, fieldName, nullptr);
      }
      em->moid->dim = ModeBuilder::countPackMembers(a68, pack.get());
      em->moid->pack = pack.get();
      break;
    case GA68_MODE_UNION:
      // For recursive declarations.
      em->moid = ModeBuilder::createMode(a68, UNION_SYMBOL, 0, nullptr, nullptr, nullptr);
      pack.set(nullptr);
      for (int i = 0; i < em->unionNmodes; i++) {
        // The order of union alternatives is irrelevant.
        int index = i;
        Moid *unitedMoid = completeEncodedMode(a68, encodedModes, em->unionModes[index]);
        if (unitedMoid == nullptr) {
          // XXX free em->moid
          em->moid = nullptr;
          return nullptr;
        }
        ModeBuilder::addModeToPack(a68, pack, unitedMoid, nullptr, nullptr);
      }
      em->moid->dim = ModeBuilder::countPackMembers(a68, pack.get());
      em->moid->pack = pack.get();
      break;
    case GA68_MODE_PROC:
      // For recursive declarations.
      em->moid = ModeBuilder::createMode(a68, PROC_SYMBOL, 0, nullptr, nullptr, nullptr);
      pack.set(nullptr);
      for (int i = 0; i < em->procNargs; i++) {
        // Note we have to do this from last argument mode to first
        // argument mode, because a68_add_mode_to_pack prepends to
        // the list.
        int index = (em->procNargs - 1 - i) & 0xffff;
        String argName = em->procArgs[index]->argName;
        Moid *argMoid = completeEncodedMode(a68, encodedModes, em->procArgs[index]->argModeOffset);
        if (argMoid == nullptr) {
          // XXX free em->moid
          em->moid = nullptr;
          return nullptr;
        }
        ModeBuilder::addModeToPack(a68, pack, argMoid, argName, nullptr);
      }
      em->moid->sub = completeEncodedMode(a68, encodedModes, em->procRetModeOffset);
      if (em->moid->sub == nullptr) {
        // Free em->moid
        em->moid = nullptr;
        return nullptr;
      }
      em->moid->dim = ModeBuilder::countPackMembers(a68, pack.get());
      em->moid->pack = pack.get();
      break;
    default: throw Parser::gccUnreachable();
  }

  return em->moid;
}

// Substitute any reference to mode M in T to R.
static void replaceSubmode(A68 &a68, Moid *t, Moid *m, Moid *r) {
  if (t->sub == m) {
    t->sub = r;
  }

  for (Pack *p = t->pack; p != nullptr; p = p->next) {
    if (p->type == m) {
      p->type = r;
    }
  }
}

// Substitute mode M with mode R in all modes in MODES_LIST.
// The entry for M in MODES_LIST is set to NO_MOID.
static void replaceEquivalentMode(A68 &a68, Moif *moif, Moid *m, Moid *r) {
  // Handle the mode to be replaced.
  List<Moid *> modeList = moif->modes;
  for (int i = 0; i < modeList.size(); ++i) {
    if (modeList.get(i) == m) {
      modeList.set(i, nullptr);
    } else if (modeList.get(i) != nullptr) {
      replaceSubmode(a68, modeList.get(i), m, r);
    }
  }

  // Update extracts to reflect the replacement.
  for (Extract *e : moif->indicants) {
    if (e->mode == m) {
      e->mode = r;
    }
  }

  for (Extract *e : moif->identifiers) {
    if (e->mode == m) {
      e->mode = r;
    }
  }

  for (Extract *e : moif->operators) {
    if (e->mode == m) {
      e->mode = r;
    }
  }
}

// Decode a modes table at DATA + POS.
static bool decodeModes(A68 &a68, Moif *moif, EncodedModesMap *encodedModes, String data, long long posIn,
                        long long moifPos, long long *ppos, Ref<String> errstr) {
  long long size = data.length();
  long long pos[] = {posIn};
  bool siga;
  int kind;
  long long modeTableSize, modeTableEnd;

  try {
    // Get the size of the modes table.
    modeTableSize = doffset(a68, data, size, pos);
    modeTableEnd = pos[0] + modeTableSize;

    // Decode all the mode entries and fill in encoded_modes.
    while (Long::compareUnsigned(pos[0], modeTableEnd) < 0) {
      int sizety;
      int ndims, nmodes, nargs;
      int nfields;
      long long modeOffset = pos[0] - moifPos;
      long long sub, retModeOffset;
      EncodedMode *encodedMode;

      kind = duint8(a68, data, size, pos);
      encodedMode = new EncodedMode();
      encodedMode->moid = nullptr;
      encodedMode->offset = modeOffset;
      encodedMode->kind = kind;
      encodedMode->sizety = 0;
      switch (kind) {
        case GA68_MODE_VOID:
        case GA68_MODE_CHAR:
        case GA68_MODE_BOOL:
        case GA68_MODE_STRING: break;
        case GA68_MODE_INT:
        case GA68_MODE_REAL:
        case GA68_MODE_BITS:
        case GA68_MODE_BYTES:
        case GA68_MODE_CMPL:
          sizety = dint8(a68, data, size, pos);
          encodedMode->sizety = sizety;
          break;
        case GA68_MODE_NAME:
          sub = doffset(a68, data, size, pos);
          encodedMode->nameSubOffset = sub;
          break;
        case GA68_MODE_FLEX:
          sub = doffset(a68, data, size, pos);
          encodedMode->flexSubOffset = sub;
          break;
        case GA68_MODE_ROW:
          ndims = duint8(a68, data, size, pos);
          encodedMode->rowTriplets = new EncodedTriplet *[ndims]();
          for (int i = 0; i < ndims; i++) {
            long long lb, ub;
            lb = doffset(a68, data, size, pos);
            ub = doffset(a68, data, size, pos);
            encodedMode->rowTriplets[i] = new EncodedTriplet();
            encodedMode->rowTriplets[i]->lb = lb;
            encodedMode->rowTriplets[i]->ub = ub;
          }
          sub = doffset(a68, data, size, pos);
          encodedMode->rowNdims = ndims;
          encodedMode->rowSubOffset = sub;
          break;
        case GA68_MODE_UNION:
          // Sic: nmodes is an uint8_t in C, so the 16-bit value
          // is truncated.
          nmodes = duint16(a68, data, size, pos) & 0xff;
          encodedMode->unionNmodes = nmodes;
          encodedMode->unionModes = new long long[nmodes]();
          for (int i = 0; i < nmodes; i++) {
            long long mode;
            mode = doffset(a68, data, size, pos);
            encodedMode->unionModes[i] = mode;
          }
          break;
        case GA68_MODE_PROC:
          retModeOffset = doffset(a68, data, size, pos);
          nargs = duint8(a68, data, size, pos);
          encodedMode->procRetModeOffset = retModeOffset;
          encodedMode->procNargs = nargs;
          encodedMode->procArgs = new EncodedArg *[nargs]();
          for (int i = 0; i < nargs; i++) {
            long long argModeOffset;
            String argName;
            argModeOffset = doffset(a68, data, size, pos);
            argName = dstr(a68, data, size, pos);
            encodedMode->procArgs[i] = new EncodedArg();
            encodedMode->procArgs[i]->argModeOffset = argModeOffset;
            encodedMode->procArgs[i]->argName = argName;
          }
          break;
        case GA68_MODE_STRUCT:
          nfields = duint16(a68, data, size, pos);
          encodedMode->sctNfields = nfields;
          encodedMode->sctFields = new EncodedField *[nfields]();
          for (int i = 0; i < nfields; i++) {
            long long fieldModeOffset;
            String fieldName;
            fieldModeOffset = doffset(a68, data, size, pos);
            fieldName = dstr(a68, data, size, pos);
            encodedMode->sctFields[i] = new EncodedField();
            encodedMode->sctFields[i]->modeOffset = fieldModeOffset;
            encodedMode->sctFields[i]->name = fieldName;
          }
          break;
        case GA68_MODE_UNKNOWN:
        default: errstr.set("invalid kind in mode"); throw DecodeError();  // C: goto decode_error
      }

      encodedModes->put(modeOffset, encodedMode);
    }

    // Sanity check.
    if (pos[0] != modeTableEnd) {
      errstr.set("invalid mode table size");
      throw DecodeError();  // C: goto decode_error
    }

    // Complete all encoded modes.
    // This operation must conform a transitive closure.
    siga = true;
    while (siga) {
      siga = false;
      for (const EncodedModesMap::Entry &entry : encodedModes->entries()) {
        long long offset = entry.first;
        EncodedMode *em = entry.second;

        if (em->moid == nullptr && completeEncodedMode(a68, encodedModes, offset) != nullptr) {
          siga = true;
        }
      }
    }

    // At this point all the encoded modes are complete and they are all
    // associated with moids. Put them in the moif.
    for (const EncodedModesMap::Entry &entry : encodedModes->entries()) {
      EncodedMode *em = entry.second;
      Parser::gccAssert(em->moid != nullptr);
      moif->modes.add(em->moid);
    }

    errstr.set(nullptr);
    ppos[0] = pos[0];
    return true;
  } catch (const DecodeError &e) {
    // C: decode_error:
  }
  if (errstr.get() == nullptr) {
    errstr.set("error decoding mode");
  }
  return false;
}

// Decode an extracts table at DATA + POS.
static bool decodeExtracts(A68 &a68, Moif *moif, EncodedModesMap *encodedModes, String data, long long posIn,
                           long long *ppos, Ref<String> errstr) {
  long long size = data.length();
  long long pos[] = {posIn};
  long long extractsTableSize, extractsTableEnd;

  try {
    // Get the size of the extracts table.
    extractsTableSize = doffset(a68, data, size, pos);
    extractsTableEnd = pos[0] + extractsTableSize;

    // Decode all the extracts entries, adding them to MOIF as we go.
    while (Long::compareUnsigned(pos[0], extractsTableEnd) < 0) {
      int marker, prio, variable, inProc;
      long long extractSize, extractEnd, modeOffset;
      long long mdextraSize;
      String name;

      Extract *e = new Extract();

      extractSize = doffset(a68, data, size, pos);
      extractEnd = pos[0] + extractSize;

      marker = duint8(a68, data, size, pos);
      switch (marker) {
        case GA68_EXTRACT_MODU:
          name = dstr(a68, data, size, pos);
          mdextraSize = doffset(a68, data, size, pos);
          if (mdextraSize != 0) {
            errstr.set("non-empty mdextra in module extract");
            throw DecodeError();  // C: goto decode_error
          }
          e->kind = GA68_EXTRACT_MODU;
          e->symbol = ggcStrdup(name);
          e->mode = nullptr;
          e->priority = 0;
          e->variable = false;
          e->inProc = false;
          moif->modules.add(e);
          break;
        case GA68_EXTRACT_IDEN:
          name = dstr(a68, data, size, pos);
          modeOffset = doffset(a68, data, size, pos);
          mdextraSize = doffset(a68, data, size, pos);
          if (mdextraSize != 2) {
            errstr.set("mdextra size should be 2 in iden extract");
            throw DecodeError();  // C: goto decode_error
          }
          variable = duint8(a68, data, size, pos);
          inProc = duint8(a68, data, size, pos);
          e->kind = GA68_EXTRACT_IDEN;
          e->symbol = ggcStrdup(name);
          e->mode = getEncodedMode(encodedModes, modeOffset)->moid;
          e->priority = 0;
          e->variable = variable != 0;
          e->inProc = inProc != 0;
          moif->identifiers.add(e);
          break;
        case GA68_EXTRACT_MODE:
          name = dstr(a68, data, size, pos);
          modeOffset = doffset(a68, data, size, pos);
          mdextraSize = doffset(a68, data, size, pos);
          if (mdextraSize != 0) {
            errstr.set("non-empty mdextra in indicant extract");
            throw DecodeError();  // C: goto decode_error
          }
          e->kind = GA68_EXTRACT_MODE;
          e->symbol = ggcStrdup(name);
          e->mode = getEncodedMode(encodedModes, modeOffset)->moid;
          e->priority = 0;
          e->variable = false;
          e->inProc = false;
          moif->indicants.add(e);
          break;
        case GA68_EXTRACT_PRIO:
          name = dstr(a68, data, size, pos);
          prio = duint8(a68, data, size, pos);
          mdextraSize = doffset(a68, data, size, pos);
          if (mdextraSize != 0) {
            errstr.set("non-empty mdextra in prio extract");
            throw DecodeError();  // C: goto decode_error
          }
          e->kind = GA68_EXTRACT_PRIO;
          e->symbol = ggcStrdup(name);
          e->mode = nullptr;
          e->priority = prio;
          e->variable = false;
          e->inProc = false;
          moif->prios.add(e);
          break;
        case GA68_EXTRACT_OPER:
          name = dstr(a68, data, size, pos);
          modeOffset = doffset(a68, data, size, pos);
          mdextraSize = doffset(a68, data, size, pos);
          if (mdextraSize != 2) {
            errstr.set("mdextra size should be 2 in oper extract");
            throw DecodeError();  // C: goto decode_error
          }
          variable = duint8(a68, data, size, pos);
          inProc = duint8(a68, data, size, pos);
          e->kind = GA68_EXTRACT_OPER;
          e->symbol = ggcStrdup(name);
          e->mode = getEncodedMode(encodedModes, modeOffset)->moid;
          e->priority = 0;
          e->variable = variable != 0;
          e->inProc = inProc != 0;
          moif->operators.add(e);
          break;
        default: errstr.set("invalid marker in extract"); throw DecodeError();  // C: goto decode_error
      }

      // Sanity check.
      if (pos[0] != extractEnd) {
        errstr.set("invalid extract size");
        throw DecodeError();  // C: goto decode_error
      }
    }

    // Sanity check.
    if (pos[0] != extractsTableEnd) {
      errstr.set("invalid extracts table size");
      throw DecodeError();  // C: goto decode_error
    }

    errstr.set(nullptr);
    ppos[0] = pos[0];
    return true;
  } catch (const DecodeError &e) {
    // C: decode_error:
  }
  if (errstr.get() == nullptr) {
    errstr.set("error decoding extract");
  }
  return false;
}

// Decode the given exports data into moifs, add them to the TOP_MOIF
// list, and return true. If there is a decoding error then put an
// explicative message in *ERRSTR and return false.
static bool decodeMoifs(A68 &a68, String data, Ref<String> errstr) {
  long long size = data.length();
  Moif *moifList = nullptr;
  long long pos[] = {0};

  int magic1, magic2;
  int version;
  String name, prelude, postlude;

  try {
    while (pos[0] < size) {
      Moif *moif = Exports::moifNew(a68, nullptr /* name */);
      moif->next = moifList;
      moifList = moif;

      long long moifPos = pos[0];
      magic1 = duint8(a68, data, size, pos);
      magic2 = duint8(a68, data, size, pos);
      if (magic1 != A68_EXPORT_MAGIC1 || magic2 != A68_EXPORT_MAGIC2) {
        errstr.set("invalid magic number");
        throw DecodeError();  // C: goto decode_error
      }

      version = duint16(a68, data, size, pos);
      if (version != 1) {
        errstr.set("invalid a68 exports version");
        throw DecodeError();  // C: goto decode_error
      }

      name = dstr(a68, data, size, pos);
      prelude = dstr(a68, data, size, pos);
      postlude = dstr(a68, data, size, pos);
      moif->name = name;
      moif->prelude = prelude;
      moif->postlude = postlude;

      EncodedModesMap *encodedModes = new EncodedModesMap(a68, 16);

      // Decode the modes table.
      // This installs the resulting moids in MOIF.
      if (!decodeModes(a68, moif, encodedModes, data, pos[0], moifPos, pos, errstr)) {
        throw DecodeError();  // C: goto decode_error
      }

      // Decode the extracts table.
      // This installs the resulting tags in MOIF.
      if (!decodeExtracts(a68, moif, encodedModes, data, pos[0], pos, errstr)) {
        throw DecodeError();  // C: goto decode_error
      }

      // We don't need the encoded modes anymore.
      for (const EncodedModesMap::Entry &entry : encodedModes->entries()) {
        EncodedMode *em = entry.second;
        encodedModeFree(a68, em);
      }
    }
  } catch (const DecodeError &e) {
    // C: decode_error:
    if (errstr.get() == nullptr) {
      errstr.set("premature end of data");
    }
    return false;
  }

  // Add the moifs in moif_list to the global list of moifs.
  // XXX error and fail on duplicates?
  {
    Moif *end = a68.job.topMoif;
    if (end == nullptr) {
      a68.job.topMoif = moifList;
    } else {
      while (end->next != nullptr) {
        end = end->next;
      }
      end->next = moifList;
    }
  }

  return true;
}

// a68_open_packet (module) with the default argument FILENAME = NULL.
Moif *openPacket(A68 &a68, String module) {
  return openPacket(a68, module, nullptr);
}

// Get a moif with the exports for module named MODULE. If no exports can
// be found then return NULL.
//
// If BASENAME is not NULL then it specifies the basefile of the file to
// open for the module exports: BASENAME.o, libBASENAME.so, etc. If BASENAME
// is NULL then the filename is derived from the module name.
Moif *openPacket(A68 &a68, String module, String basename) {
  // We may have a suitable moif already decoded for the requested
  // module. If so, use it.

  // Sic: a moif with a NULL name (empty name in the exports data) makes
  // strcmp crash in C; here equals throws NullPointerException.
  Moif *moif = a68.job.topMoif;
  while (moif != nullptr) {
    if (moif->name.equals(module)) {
      break;
    }
    moif = moif->next;
  }

  // If we didn't find already decoded exports for the requested module,
  // look in the modules location maps to see if there is an entry for
  // MODULE. If there is one, use the specified filename. Otherwise
  // canonicalize the module name to a file name.

  if (moif == nullptr) {
    String filename;
    if (basename != nullptr) {
      filename = basename;
    } else {
      String pfilename = a68.moduleFiles.get(module);
      if (pfilename == nullptr) {
        // Turn the module indicant in MODULE to lower-case.
        StringBuilder f;
        int i = 0;
        for (; i < module.length(); i++) {
          f.append(CType::toLower(module.charAt(i)));
        }
        filename = f.toString();
      } else {
        filename = pfilename;
      }
    }

    // Try to read exports data in a buffer.
    String exportsData;
    exportsData = getPacketExports(a68, filename, ".");
    if (exportsData == nullptr) {
      return nullptr;
    }

    // Got some data. Decode it into a list of moif.
    Ref<String> errstr = box<String>(nullptr);
    if (!decodeMoifs(a68, exportsData, errstr)) {
      a68.diagnostics->error(nullptr, "reading module exports: %s", errstr.get());
      return nullptr;
    }

    // The androids we are looking for are likely to be now in the
    // global list.
    moif = a68.job.topMoif;
    while (moif != nullptr && !moif->name.equals(module)) {
      moif = moif->next;
    }
  }

  // If we got a moif, we need to make sure that it doesn't introduce new
  // modes that are equivalent to any mode in the compiler's mode list,
  // nor modes that are equivalent to other modes introduced in this same
  // moif. If it does, we replace the mode everywhere in the moif.

  if (moif != nullptr) {
    List<Moid *> knownMoids;

    // As in C, the iteration sees the entries that
    // a68_replace_equivalent_mode sets to NO_MOID.
    for (Moid *m : moif->modes) {
      Moid *r = ModeBuilder::searchEquivalentMode(a68, m);
      if (r == nullptr) {
        for (int i = 0; i < knownMoids.size(); ++i) {
          if (MoidsEquivalence::proveMoidEquivalence(a68, m, knownMoids.get(i))) {
            r = knownMoids.get(i);
            break;
          }
        }
      }

      if (r == nullptr) {
        knownMoids.add(m);
      } else if (r != m) {
        replaceEquivalentMode(a68, moif, m, r);
      }
    }
  }

  return moif;
}

}  // namespace Imports
}  // namespace a68c
