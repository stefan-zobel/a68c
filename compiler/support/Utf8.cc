// UTF-8 for the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "support/Utf8.h"

namespace a68c {
namespace Utf8 {

static bool isNotContinuation(int b) {
  return (b & 0xc0) != 0x80;
}

List<int> decode(const String &bytes) {
  List<int> out;
  int sp = 0;
  const int sl = bytes.length();
  auto at = [&](int i) { return static_cast<int>(bytes.charAt(i)); };
  while (sp < sl) {
    int b1 = at(sp++);
    if (b1 < 0x80) {
      out.add(b1);
    } else if ((b1 >> 5) == 6 && (b1 & 0x1e) != 0) {
      // Two bytes: C2..DF.
      if (sp < sl) {
        int b2 = at(sp);
        if (isNotContinuation(b2)) {
          out.add(0xfffd);
        } else {
          sp++;
          out.add(((b1 & 0x1f) << 6) | (b2 & 0x3f));
        }
        continue;
      }
      out.add(0xfffd);
      break;
    } else if ((b1 >> 4) == 14) {
      // Three bytes: E0..EF.
      if (sp + 1 < sl) {
        int b2 = at(sp), b3 = at(sp + 1);
        bool malformed =
            (b1 == 0xe0 && (b2 & 0xe0) == 0x80) || isNotContinuation(b2) || isNotContinuation(b3);
        if (malformed) {
          out.add(0xfffd);
          // The lead byte alone, or with a second byte that fits.
          sp += ((b1 == 0xe0 && (b2 & 0xe0) == 0x80) || isNotContinuation(b2)) ? 0 : 1;
        } else {
          int c = ((b1 & 0x0f) << 12) | ((b2 & 0x3f) << 6) | (b3 & 0x3f);
          sp += 2;
          out.add(c >= 0xd800 && c <= 0xdfff ? 0xfffd : c);
        }
        continue;
      }
      if (sp < sl && ((b1 == 0xe0 && (at(sp) & 0xe0) == 0x80) || isNotContinuation(at(sp)))) {
        out.add(0xfffd);
        continue;
      }
      out.add(0xfffd);
      break;
    } else if ((b1 >> 3) == 30) {
      // Four bytes: F0..F7.
      if (sp + 2 < sl) {
        int b2 = at(sp), b3 = at(sp + 1), b4 = at(sp + 2);
        int c = ((b1 & 0x07) << 18) | ((b2 & 0x3f) << 12) | ((b3 & 0x3f) << 6) | (b4 & 0x3f);
        bool malformed = isNotContinuation(b2) || isNotContinuation(b3) || isNotContinuation(b4) ||
                         c < 0x10000 || c > 0x10ffff;
        if (malformed) {
          out.add(0xfffd);
          // The bytes that can start a character: 1, 2 or 3 of them.
          if (b1 > 0xf4 || (b1 == 0xf0 && (b2 < 0x90 || b2 > 0xbf)) || (b1 == 0xf4 && (b2 & 0xf0) != 0x80) ||
              isNotContinuation(b2)) {
            sp += 0;
          } else if (isNotContinuation(b3)) {
            sp += 1;
          } else {
            sp += 2;
          }
        } else {
          sp += 3;
          out.add(c);
        }
        continue;
      }
      if (b1 > 0xf4 || (sp < sl && ((b1 == 0xf0 && (at(sp) < 0x90 || at(sp) > 0xbf)) ||
                                    (b1 == 0xf4 && (at(sp) & 0xf0) != 0x80) || isNotContinuation(at(sp))))) {
        out.add(0xfffd);
        continue;
      }
      sp++;
      if (sp < sl && isNotContinuation(at(sp))) {
        out.add(0xfffd);
        continue;
      }
      out.add(0xfffd);
      break;
    } else {
      out.add(0xfffd);
    }
  }
  return out;
}

void encode(int c, std::string &out) {
  if (c < 0x80) {
    out += static_cast<char>(c);
  } else if (c < 0x800) {
    out += static_cast<char>(0xc0 | (c >> 6));
    out += static_cast<char>(0x80 | (c & 0x3f));
  } else if (c >= 0xd800 && c <= 0xdfff) {
    out += '?';
  } else if (c < 0x10000) {
    out += static_cast<char>(0xe0 | (c >> 12));
    out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
    out += static_cast<char>(0x80 | (c & 0x3f));
  } else {
    out += static_cast<char>(0xf0 | (c >> 18));
    out += static_cast<char>(0x80 | ((c >> 12) & 0x3f));
    out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
    out += static_cast<char>(0x80 | (c & 0x3f));
  }
}

String encode(const List<int> &text) {
  std::string out;
  for (int c : text) {
    encode(c, out);
  }
  return String(out);
}

String fromLatin1(const String &s) {
  std::string out;
  for (int i = 0; i < s.length(); i++) {
    encode(s.charAt(i), out);
  }
  return String(out);
}

}  // namespace Utf8
}  // namespace a68c
