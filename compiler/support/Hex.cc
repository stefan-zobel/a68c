// Real numbers in hexadecimal for the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "support/Hex.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace a68c {

String hexDouble(double d) {
  uint64_t bits;
  std::memcpy(&bits, &d, sizeof bits);
  std::string r = (bits >> 63) != 0 ? "-" : "";
  uint64_t fraction = bits & ((uint64_t(1) << 52) - 1);
  int exponent = static_cast<int>((bits >> 52) & 0x7ff);
  if (exponent == 0 && fraction == 0) {
    return String(r + "0x0.0p0");
  }
  bool subnormal = exponent == 0;
  r += subnormal ? "0x0." : "0x1.";
  static const char digits[] = "0123456789abcdef";
  std::string f;
  for (int i = 12; i >= 0; i--) {
    f += digits[(fraction >> (4 * i)) & 15];
  }
  while (f.size() > 1 && f.back() == '0') {
    f.pop_back();
  }
  r += f;
  r += "p";
  r += std::to_string(subnormal ? -1022 : exponent - 1023);
  return String(r);
}

String hexFloat(float f) {
  if (std::fabs(f) < 1.17549435e-38f && f != 0.0f) {
    // A subnormal number: its digits as those of a subnormal double.
    std::string s = hexDouble(std::scalbn(static_cast<double>(f), -1022 + 126)).str();
    return String(s.substr(0, s.size() - 6) + "p-126");
  }
  return hexDouble(static_cast<double>(f));
}

}  // namespace a68c
