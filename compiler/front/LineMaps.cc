// C++ port of a68j's LineMaps.java: emulation of the parts of GCC's
// libcpp/line-map.cc used by ga68.
//
// Original: Copyright (C) 2000-2025 Free Software Foundation, Inc.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/LineMaps.h"

namespace a68c {

int LineMaps::lookup(loc_t loc) const {
  if (maps.empty() || loc < maps[0].startLocation) {
    return -1;
  }
  int mn = 0;
  int mx = static_cast<int>(maps.size());
  while (mx - mn > 1) {
    int md = (mn + mx) / 2;
    if (maps[md].startLocation > loc) {
      mx = md;
    } else {
      mn = md;
    }
  }
  return mn;
}

int LineMaps::add(Reason reason, bool sysp, const std::string *toFileIn, long long toLine) {
  loc_t startLocation = highestLocation + 1;
  int rangeBits = 0;
  if (startLocation < LINE_MAP_MAX_LOCATION_WITH_COLS) {
    rangeBits = DEFAULT_RANGE_BITS;
  }
  startLocation = nextStartLocation(startLocation, rangeBits);
  // If we are leaving the main file, return a NULL map.
  if (reason == Reason::LC_LEAVE && mainFileP(last()) && toFileIn == nullptr) {
    depth--;
    return -1;
  }
  if (startLocation >= LINE_MAP_MAX_LOCATION) {
    // We ran out of line map space.
    startLocation = 0;
  }
  maps.emplace_back();
  int idx = static_cast<int>(maps.size()) - 1;
  maps[idx].startLocation = startLocation;
  maps[idx].reason = reason;
  bool hasFile = toFileIn != nullptr;
  std::string toFile = hasFile ? *toFileIn : std::string();
  if (hasFile && toFile.empty()) {
    toFile = "<stdin>";
  }
  int from = -1;
  if (reason == Reason::LC_LEAVE) {
    from = includedFromLinemap(maps[idx - 1]);
    if (!hasFile) {
      const Map &f = maps[from];
      toFile = f.toFile;
      if (maps[from + 1].reason == Reason::LC_RENAME) {
        toLine = sourceLine(f, maps[idx - 1].includedFrom) + 1;
      } else {
        toLine = sourceLine(f, maps[from + 1].startLocation);
      }
      sysp = f.sysp;
    }
  }
  Map &map = maps[idx];
  map.sysp = sysp;
  map.toFile = toFile;
  map.toLine = toLine;
  map.rangeBits = map.columnAndRangeBits = 0;
  highestLocation = startLocation;
  highestLine = startLocation;
  maxColumnHint = 0;
  if (reason == Reason::LC_ENTER) {
    if (depth == 0) {
      map.includedFrom = 0;
    } else {
      int i = -1;
      while (maps[idx + i].startLocation == map.startLocation) {
        --i;
      }
      const Map &mi = maps[idx + i];
      map.includedFrom = ((map.startLocation - 1 - mi.startLocation)
                          & ~((1ULL << mi.columnAndRangeBits) - 1)) + mi.startLocation;
    }
    depth++;
  } else if (reason == Reason::LC_RENAME) {
    map.includedFrom = maps[idx - 1].includedFrom;
  } else {
    depth--;
    map.includedFrom = maps[from].includedFrom;
  }
  return idx;
}

long long LineMaps::lineStart(long long toLine, long long maxColumnHintIn) {
  int mapIndex = static_cast<int>(maps.size()) - 1;
  loc_t highest = highestLocation;
  loc_t r;
  long long lastLine = sourceLine(maps[mapIndex], highestLine);
  long long lineDelta = toLine - lastLine;
  bool addMap = false;
  long long hint = maxColumnHintIn;
  int effectiveColumnBits = maps[mapIndex].columnAndRangeBits - maps[mapIndex].rangeBits;
  if (lineDelta < 0
      || (lineDelta > 10 && lineDelta * maps[mapIndex].columnAndRangeBits > 1000)
      || (hint >= (1LL << effectiveColumnBits))
      || (hint <= 80 && effectiveColumnBits >= 10)
      || (highest > LINE_MAP_MAX_LOCATION_WITH_PACKED_RANGES && maps[mapIndex].rangeBits > 0)
      || (highest > LINE_MAP_MAX_LOCATION_WITH_COLS
          && (this->maxColumnHint != 0 || highest >= LINE_MAP_MAX_LOCATION))) {
    addMap = true;
  } else {
    hint = this->maxColumnHint;
  }
  if (addMap) {
    int columnBits;
    int rangeBits;
    if (hint > LINE_MAP_MAX_COLUMN_NUMBER || highest > LINE_MAP_MAX_LOCATION_WITH_COLS) {
      // Give up on column numbers (and on packed ranges).
      hint = 1;
      columnBits = 0;
      rangeBits = 0;
      if (highest >= LINE_MAP_MAX_LOCATION) {
        return overflowed();
      }
    } else {
      columnBits = 7;
      if (highest <= LINE_MAP_MAX_LOCATION_WITH_PACKED_RANGES) {
        rangeBits = DEFAULT_RANGE_BITS;
      } else {
        rangeBits = 0;
      }
      while (hint >= (1LL << columnBits)) {
        columnBits++;
      }
      hint = 1LL << columnBits;
      columnBits += rangeBits;
    }
    // Allocate the new line_map.  However, if the current map only has a
    // single line we can sometimes just increase its column_bits instead.
    const Map &map = maps[mapIndex];
    if (lineDelta < 0
        || lastLine != map.toLine
        || sourceColumn(map, highest) >= (1LL << (columnBits - rangeBits))
        || ((toLine - map.toLine) & 0xFFFFFFFFLL) >= (1LL << (32 - columnBits))
        || rangeBits < map.rangeBits) {
      bool sysp = map.sysp;
      std::string file = map.toFile;
      mapIndex = add(Reason::LC_RENAME, sysp, &file, toLine);
    }
    Map &m = maps[mapIndex];
    m.columnAndRangeBits = columnBits;
    m.rangeBits = rangeBits;
    r = m.startLocation + (static_cast<loc_t>(toLine - m.toLine) << columnBits);
  } else {
    r = highestLine + (static_cast<loc_t>(lineDelta) << maps[mapIndex].columnAndRangeBits);
  }
  // Locations of ordinary tokens are always lower than locations of macro
  // tokens.
  if (r >= LINE_MAP_MAX_LOCATION) {
    return overflowed();
  }
  highestLine = r;
  if (r > highestLocation) {
    highestLocation = r;
  }
  this->maxColumnHint = hint;
  return static_cast<long long>(r);
}

long long LineMaps::overflowed() {
  highestLine = highestLocation = LINE_MAP_MAX_LOCATION - 1;
  maxColumnHint = 1;
  return 0;
}

LineMaps::loc_t LineMaps::positionForLineAndColumn(const Map &map, long long line, long long column) {
  loc_t r = map.startLocation;
  r += static_cast<loc_t>(line - map.toLine) << map.columnAndRangeBits;
  if (r <= LINE_MAP_MAX_LOCATION_WITH_COLS) {
    r += (static_cast<loc_t>(column) & ((1ULL << map.columnAndRangeBits) - 1)) << map.rangeBits;
  }
  if (r >= MACRO_LOWEST_LOCATION) {
    r = MACRO_LOWEST_LOCATION - 1;
  }
  if (r > highestLocation) {
    highestLocation = r;
  }
  return r;
}

long long LineMaps::positionForLocAndOffset(long long locIn, long long columnOffset) {
  loc_t loc = static_cast<loc_t>(locIn);
  if (columnOffset == 0 || loc < RESERVED_LOCATION_COUNT) {
    return locIn;
  }
  int mi = lookup(loc);
  if (mi < 0) {
    return locIn;
  }
  loc_t shiftedOffset = static_cast<loc_t>(columnOffset) << maps[mi].rangeBits;
  // The new location (loc + offset) should be higher than the first
  // location encoded by MAP.
  if (maps[mi].startLocation >= loc + shiftedOffset) {
    return locIn;
  }
  long long line = sourceLine(maps[mi], loc);
  long long column = sourceColumn(maps[mi], loc);
  // If MAP is not the last line map of its set, then the new location
  // (loc + offset) should be less than the first location encoded by the
  // next line map of the set.
  for (; mi != static_cast<int>(maps.size()) - 1 && loc + shiftedOffset >= maps[mi + 1].startLocation;
       mi++) {
    const Map &next = maps[mi + 1];
    if (next.reason != Reason::LC_RENAME || line < next.toLine || next.toFile != maps[mi].toFile) {
      return locIn;
    }
  }
  const Map &map = maps[mi];
  column += columnOffset;
  // Bail out if the column is not representable within the existing linemap.
  if (column >= (1LL << (map.columnAndRangeBits - map.rangeBits))) {
    return locIn;
  }
  loc_t r = positionForLineAndColumn(map, line, column);
  if (!(r <= highestLocation) || lookup(r) != mi) {
    return locIn;
  }
  return static_cast<long long>(r);
}

bool LineMaps::inSystemHeader(long long locIn) const {
  loc_t loc = static_cast<loc_t>(locIn);
  if (loc < RESERVED_LOCATION_COUNT) {
    return false;
  }
  int mi = lookup(loc);
  return mi >= 0 && maps[mi].sysp;
}

LineMaps::Expanded LineMaps::expand(long long locIn) const {
  loc_t loc = static_cast<loc_t>(locIn);
  if (loc < RESERVED_LOCATION_COUNT) {
    return Expanded();
  }
  int mi = lookup(loc);
  if (mi < 0) {
    return Expanded();
  }
  const Map &map = maps[mi];
  return Expanded{true, map.toFile, sourceLine(map, loc), sourceColumn(map, loc)};
}

}  // namespace a68c
