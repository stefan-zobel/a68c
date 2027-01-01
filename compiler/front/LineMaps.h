// C++ port of a68j's LineMaps.java: emulation of the parts of GCC's
// libcpp/line-map.cc used by ga68.
//
// Original: Copyright (C) 2000-2025 Free Software Foundation, Inc.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <vector>

namespace a68c {

// A port of the ordinary line maps of GCC's line_table
// (libcpp/line-map.cc): linemap_add, linemap_line_start and
// linemap_position_for_loc_and_offset, plus the expansion of a location into
// file, line and column.
//
// ga68 stores a location_t per source line and derives token locations from
// it.  Whether GCC can encode a column depends on how the maps were laid
// out: columns of 128 and above, and every column on the last line of the
// prelude or of an included file, cannot be represented and GCC then reports
// the bare line ("file:line:").  Emulating the maps reproduces this.  Macro
// maps and ad-hoc locations are not needed by ga68 and are left out.
class LineMaps {
 public:
  // enum lc_reason (only the values ga68 uses).
  enum class Reason { LC_ENTER, LC_LEAVE, LC_RENAME };

  // Locations are the unsigned 64-bit values of GCC.
  using loc_t = unsigned long long;

  static constexpr long long UNKNOWN_LOCATION = 0;
  static constexpr loc_t RESERVED_LOCATION_COUNT = 2;

  // struct line_map_ordinary
  struct Map {
    loc_t startLocation = 0;
    Reason reason = Reason::LC_ENTER;
    bool sysp = false;
    std::string toFile;
    long long toLine = 0;
    int columnAndRangeBits = 0;
    int rangeBits = 0;
    loc_t includedFrom = 0;
  };

  // An expanded location; column 0 means that no column is known.
  struct Expanded {
    bool valid = false;
    std::string file;
    long long line = 0;
    long long column = 0;
  };

  // linemap_add; returns the index of the new map or -1 when leaving the
  // main file.  TO_FILE null stands for a NULL file name.
  int add(Reason reason, bool sysp, const std::string *toFile, long long toLine);
  // linemap_line_start: location of column 0 of line TO_LINE in the current
  // file.
  long long lineStart(long long toLine, long long maxColumnHint);
  // linemap_position_for_loc_and_offset
  long long positionForLocAndOffset(long long loc, long long columnOffset);
  // in_system_header_at: whether LOC lies in a map entered as a system
  // header (prelude, postlude).
  bool inSystemHeader(long long loc) const;
  // expand_location for an ordinary location; not valid for reserved
  // locations.
  Expanded expand(long long loc) const;

 private:
  static constexpr long long LINE_MAP_MAX_COLUMN_NUMBER = (1LL << 31) - 1;
  static constexpr loc_t LINE_MAP_MAX_LOCATION_WITH_PACKED_RANGES = 0x50000000ULL << 31;
  static constexpr loc_t LINE_MAP_MAX_LOCATION_WITH_COLS = 0x60000000ULL << 31;
  static constexpr loc_t LINE_MAP_MAX_LOCATION = 0x70000000ULL << 31;
  // MAX_LOCATION_T + 1, the lowest macro location when there are no macro
  // maps.
  static constexpr loc_t MACRO_LOWEST_LOCATION = (~0ULL >> 2) + 1;
  // line_map_suggested_range_bits, set as default_range_bits in toplev.cc.
  static constexpr int DEFAULT_RANGE_BITS = 7;

  std::vector<Map> maps;
  loc_t highestLocation = RESERVED_LOCATION_COUNT - 1;
  loc_t highestLine = RESERVED_LOCATION_COUNT - 1;
  long long maxColumnHint = 0;
  int depth = 0;

  Map &last() { return maps.back(); }
  static loc_t nextStartLocation(loc_t startLoc, int rangeBits) {
    loc_t mask = (1ULL << rangeBits) - 1;
    return (startLoc + mask) & ~mask;
  }
  static long long sourceLine(const Map &map, loc_t loc) {
    return static_cast<long long>((loc - map.startLocation) >> map.columnAndRangeBits) + map.toLine;
  }
  static long long sourceColumn(const Map &map, loc_t loc) {
    return static_cast<long long>(((loc - map.startLocation) & ((1ULL << map.columnAndRangeBits) - 1))
                                  >> map.rangeBits);
  }
  static bool mainFileP(const Map &map) { return map.includedFrom == 0; }
  // linemap_ordinary_map_lookup: index of the map containing LOC, or -1.
  int lookup(loc_t loc) const;
  // linemap_included_from_linemap
  int includedFromLinemap(const Map &map) const {
    return map.includedFrom == 0 ? -1 : lookup(map.includedFrom);
  }
  long long overflowed();
  // linemap_position_for_line_and_column
  loc_t positionForLineAndColumn(const Map &map, long long line, long long column);
};

}  // namespace a68c
