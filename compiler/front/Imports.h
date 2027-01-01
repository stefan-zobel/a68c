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

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include "front/Parser.h"

namespace a68c {

// Importing Algol 68 module interfaces (a68-imports.cc): finding the exports
// data of a module in the file system, and decoding it into MOIFs.
//
// Porting notes:
// - A file is read as a whole; libiberty's simple_object is replaced by
//   ElfSection (ELF64 little-endian only).
// - A C char * buffer plus its size_t size is a string of bytes; the size
//   out-parameters (size_t *psize, size_t *plen) are therefore dropped.
// - Positions in the exports data (size_t pos) are 64-bit numbers, because
//   they are combined with the 64-bit offsets read from the data; unsigned
//   C comparisons use Long::compareUnsigned.
// - The decoding macros DINT8, DUINT8, ... goto decode_error; here they
//   throw DecodeError, which is caught at the decode_error label of the
//   decoding function.
// - encoded_modes_map_t (a GCC hash_map) is emulated by EncodedModesMap,
//   including GCC's open addressing, so that the iteration order (which
//   determines the order in which moids are created and stored in the MOIF)
//   is the same as in ga68.
// - Reading archives (a68-imports-archive.cc) is not ported.
namespace Imports {

// The goto decode_error of the decoding macros below.
struct DecodeError : std::exception {
  DecodeError() {}
};

// struct encoded_triplet
struct EncodedTriplet {
  long long lb = 0;
  long long ub = 0;
};

// struct encoded_field
struct EncodedField {
  long long modeOffset = 0;
  String name;
};

// struct encoded_arg
struct EncodedArg {
  long long argModeOffset = 0;
  String argName;
};

// struct encoded_mode. The members of the C union data are
// separate fields here; name.sub_offset and flex.sub_offset share storage
// in C.
struct EncodedMode {
  Moid *moid = nullptr;
  long long offset = 0;
  // uint8_t
  int kind = 0;
  // int8_t
  int sizety = 0;
  // data.name
  long long nameSubOffset = 0;
  // data.flex
  long long flexSubOffset = 0;
  // data.row
  int rowNdims = 0;
  EncodedTriplet **rowTriplets;
  long long rowSubOffset = 0;
  // data.sct
  int sctNfields = 0;
  EncodedField **sctFields;
  // data.union_
  int unionNmodes = 0;
  long long *unionModes = nullptr;
  // data.proc
  long long procRetModeOffset = 0;
  int procNargs = 0;
  EncodedArg **procArgs;
};

// encoded_modes_map_t: {@code hash_map<int_hash<uint64_t,NO_OFFSET>,
// struct encoded_mode *>}.
//
// An emulation of GCC's hash_table (hash-table.h, hash-table.cc): open
// addressing with double hashing over a prime-sized table, the same
// expansion policy, and iteration in slot order. The hash of a key is the
// key truncated to 32 bits (int_hash_base::hash). Entries are never
// removed. The iteration order of the C code depends on all this.
// NO_OFFSET: the key of an empty slot.
inline const long long NO_OFFSET = -1LL;

class EncodedModesMap {
 public:
  // An element of the map, as seen when iterating (C: auto entry).
  struct Entry {
    long long first;
    EncodedMode *second;
  };

  // hash_map (size_t n)
  EncodedModesMap(A68 &a68, long long n) {
    sizePrimeIndex = higherPrimeIndex(n);
    size = (int)PRIMES[sizePrimeIndex];
    allocEntries(size);
    nElements = 0;
    nDeleted = 0;
  }

  // hash_map::put
  void put(long long k, EncodedMode *v) {
    int e = findSlotWithHash(k, hash(k));
    bool ins = isEmpty(e);
    if (ins) {
      keys[e] = k;
    }
    values[e] = v;
  }

  // hash_map::get (C returns a pointer to the value, NULL if absent).
  EncodedMode *get(long long k) const {
    long long h = hash(k);
    long long index = mod1(h, sizePrimeIndex);
    if (isEmpty((int)index) || keys[(int)index] == k) {
      return isEmpty((int)index) ? nullptr : values[(int)index];
    }
    long long hash2 = mod2(h, sizePrimeIndex);
    for (;;) {
      index += hash2;
      if (index >= size) {
        index -= size;
      }
      if (isEmpty((int)index) || keys[(int)index] == k) {
        return isEmpty((int)index) ? nullptr : values[(int)index];
      }
    }
  }

  // The elements in slot order, as hash_map::iterator.
  List<Entry> entries() const {
    List<Entry> r;
    for (int slot = 0; slot < size; slot++) {
      if (!isEmpty(slot)) {
        r.add(Entry{keys[slot], values[slot]});
      }
    }
    return r;
  }

 private:
  // The primes of prime_tab in hash-table.cc.
  static constexpr long long PRIMES[] = {
      7LL,         13LL,        31LL,        61LL,         127LL,        251LL,       509LL,      1021LL,
      2039LL,      4093LL,      8191LL,      16381LL,      32749LL,      65521LL,     131071LL,   262139LL,
      524287LL,    1048573LL,   2097143LL,   4194301LL,    8388593LL,    16777213LL,  33554393LL, 67108859LL,
      134217689LL, 268435399LL, 536870909LL, 1073741789LL, 2147483647LL, 0xfffffffbLL};
  static constexpr int PRIMES_LENGTH = sizeof PRIMES / sizeof PRIMES[0];

  std::vector<long long> keys;
  std::vector<EncodedMode *> values;
  int sizePrimeIndex;
  int size;
  long long nElements;
  long long nDeleted;

  void allocEntries(int n) {
    keys.assign(n, NO_OFFSET);
    values.assign(n, nullptr);
  }

  // hash_table_higher_prime_index
  static int higherPrimeIndex(long long n) {
    int low = 0;
    int high = PRIMES_LENGTH;

    while (low != high) {
      int mid = low + (high - low) / 2;
      if (n > PRIMES[mid]) {
        low = mid + 1;
      } else {
        high = mid;
      }
    }

    // If we've run out of primes, abort.
    Parser::gccAssert(n <= PRIMES[low]);

    return low;
  }

  // int_hash_base::hash: hashval_t (unsigned 32 bits).
  static long long hash(long long key) { return key & 0xffffffffLL; }

  // hash_table_mod1
  static long long mod1(long long hash, int index) { return hash % PRIMES[index]; }

  // hash_table_mod2
  static long long mod2(long long hash, int index) { return 1 + hash % (PRIMES[index] - 2); }

  bool isEmpty(int slot) const { return keys[slot] == NO_OFFSET; }

  // hash_table::too_empty_p
  bool tooEmptyP(long long elts) const { return elts * 8 < size && size > 32; }

  // hash_table::find_empty_slot_for_expand
  int findEmptySlotForExpand(long long hash) const {
    long long index = mod1(hash, sizePrimeIndex);
    if (isEmpty((int)index)) {
      return (int)index;
    }

    long long hash2 = mod2(hash, sizePrimeIndex);
    for (;;) {
      index += hash2;
      if (index >= size) {
        index -= size;
      }

      if (isEmpty((int)index)) {
        return (int)index;
      }
    }
  }

  // hash_table::expand
  void expand() {
    std::vector<long long> okeys = keys;
    std::vector<EncodedMode *> ovalues = values;
    int oindex = sizePrimeIndex;
    int osize = size;
    long long elts = nElements - nDeleted;

    // Resize only when table after removal of unused elements is
    // either too full or too empty.
    int nindex;
    int nsize;
    if (elts * 2 > osize || tooEmptyP(elts)) {
      nindex = higherPrimeIndex(elts * 2);
      nsize = (int)PRIMES[nindex];
    } else {
      nindex = oindex;
      nsize = osize;
    }

    allocEntries(nsize);
    size = nsize;
    sizePrimeIndex = nindex;
    nElements -= nDeleted;
    nDeleted = 0;

    for (int p = 0; p < osize; p++) {
      if (okeys[p] != NO_OFFSET) {
        int q = findEmptySlotForExpand(hash(okeys[p]));
        keys[q] = okeys[p];
        values[q] = ovalues[p];
      }
    }
  }

  // hash_table::find_slot_with_hash (..., INSERT)
  int findSlotWithHash(long long key, long long hash) {
    if ((long long)size * 3 <= nElements * 4) {
      expand();
    }

    long long index = mod1(hash, sizePrimeIndex);
    long long hash2 = mod2(hash, sizePrimeIndex);
    if (isEmpty((int)index)) {
      nElements++;
      return (int)index;
    } else if (keys[(int)index] == key) {
      return (int)index;
    }

    for (;;) {
      index += hash2;
      if (index >= size) {
        index -= size;
      }

      if (isEmpty((int)index)) {
        nElements++;
        return (int)index;
      } else if (keys[(int)index] == key) {
        return (int)index;
      }
    }
  }
};

// Magic number for the exports data.
inline const int A68_EXPORT_MAGIC_LEN = 2;
inline const int A68_EXPORT_MAGIC1 = 0x0a;
inline const int A68_EXPORT_MAGIC2 = 0x68;
// The segment name we pass to simple_object_start_read to find Algol 68 export data.
inline const String A68_EXPORT_SEGMENT_NAME = "__GNU_A68";
// The section name we use when reading and writing export data.
inline const String A68_EXPORT_SECTION_NAME = ".a68_exports";
inline const int GA68_EXPORTS_VERSION = 1;
inline const int GA68_MODE_UNKNOWN = 0;
inline const int GA68_MODE_VOID = 1;
inline const int GA68_MODE_INT = 2;
inline const int GA68_MODE_REAL = 3;
inline const int GA68_MODE_BITS = 4;
inline const int GA68_MODE_BYTES = 5;
inline const int GA68_MODE_CHAR = 6;
inline const int GA68_MODE_BOOL = 7;
inline const int GA68_MODE_CMPL = 8;
inline const int GA68_MODE_ROW = 9;
inline const int GA68_MODE_STRUCT = 10;
inline const int GA68_MODE_UNION = 11;
inline const int GA68_MODE_NAME = 12;
inline const int GA68_MODE_PROC = 13;
inline const int GA68_MODE_STRING = 14;
inline const int GA68_MODE_FLEX = 15;
inline const int GA68_EXTRACT_MODU = 0;
inline const int GA68_EXTRACT_IDEN = 1;
inline const int GA68_EXTRACT_MODE = 2;
inline const int GA68_EXTRACT_PRIO = 3;
inline const int GA68_EXTRACT_OPER = 4;
// Parse module map information in MAP and add entries to A68_MODULE_FILES
// accordingly. Existing entries in the map are overridden without warning.
//
// If MAP is not a valid module map specification then this function
// returns `false' and sets *ERRMSG to some explanatory message. Otherwise it
// returns `true' and sets *ERRMSG to NULL.
bool processModuleMap(A68 &a68, String map, Ref<String> errmsg);
// a68_open_packet (module) with the default argument FILENAME = NULL.
Moif *openPacket(A68 &a68, String module);
// Get a moif with the exports for module named MODULE. If no exports can
// be found then return NULL.
//
// If BASENAME is not NULL then it specifies the basefile of the file to
// open for the module exports: BASENAME.o, libBASENAME.so, etc. If BASENAME
// is NULL then the filename is derived from the module name.
Moif *openPacket(A68 &a68, String module, String basename);

}  // namespace Imports

}  // namespace a68c
