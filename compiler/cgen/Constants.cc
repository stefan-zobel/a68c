// The constants of the standard prelude and of the module POSIX.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cgen/Constants.h"

#include <cstdint>
#include <cstring>

namespace a68c {

namespace {

struct Constant {
  const char *name;
  Value::Kind kind;
  // The number, or the bits of a real number.
  long long bits;
};

const Constant STANDARD[] = {
    {"bitslengths", Value::INT, 2},
    {"bitsshorths", Value::INT, 3},
    {"bitswidth", Value::INT, 32},
    {"blank", Value::INT, 32},
    {"compllengths", Value::INT, 3},
    {"complshorths", Value::INT, 1},
    {"eofchar", Value::INT, -1},
    {"errorchar", Value::INT, 42},
    {"flip", Value::INT, 84},
    {"flop", Value::INT, 70},
    {"infinity", Value::FLOAT, 0x7f800000LL},
    {"intlengths", Value::INT, 2},
    {"intshorths", Value::INT, 3},
    {"longbitswidth", Value::INT, 64},
    {"longinfinity", Value::DOUBLE, static_cast<long long>(0x7ff0000000000000ULL)},
    {"longlongbitswidth", Value::INT, 64},
    {"longlonginfinity", Value::DOUBLE, static_cast<long long>(0x7ff0000000000000ULL)},
    {"longlongmaxbits", Value::LONG, -1LL},
    {"longlongmaxint", Value::LONG, 9223372036854775807LL},
    {"longlongmaxreal", Value::DOUBLE, static_cast<long long>(0x7fefffffffffffffULL)},
    {"longlongminint", Value::LONG, -9223372036854775807LL - 1},
    {"longlongminreal", Value::DOUBLE, static_cast<long long>(0xffefffffffffffffULL)},
    {"longlongminusinfinity", Value::DOUBLE, static_cast<long long>(0xfff0000000000000ULL)},
    {"longlongpi", Value::DOUBLE, static_cast<long long>(0x400921fb54442d18ULL)},
    {"longlongsmallreal", Value::DOUBLE, static_cast<long long>(0x3cb0000000000000ULL)},
    {"longmaxbits", Value::LONG, -1LL},
    {"longmaxint", Value::LONG, 9223372036854775807LL},
    {"longmaxreal", Value::DOUBLE, static_cast<long long>(0x7fefffffffffffffULL)},
    {"longminint", Value::LONG, -9223372036854775807LL - 1},
    {"longminreal", Value::DOUBLE, static_cast<long long>(0xffefffffffffffffULL)},
    {"longminusinfinity", Value::DOUBLE, static_cast<long long>(0xfff0000000000000ULL)},
    {"longpi", Value::DOUBLE, static_cast<long long>(0x400921fb54442d18ULL)},
    {"longsmallreal", Value::DOUBLE, static_cast<long long>(0x3cb0000000000000ULL)},
    {"maxabschar", Value::INT, 1114111},
    {"maxbits", Value::INT, -1},
    {"maxint", Value::INT, 2147483647},
    {"maxreal", Value::FLOAT, 0x7f7fffffLL},
    {"minint", Value::INT, -2147483647 - 1},
    {"minreal", Value::FLOAT, 0xff7fffffLL},
    {"minusinfinity", Value::FLOAT, 0xff800000LL},
    {"nullcharacter", Value::INT, 0},
    {"pi", Value::FLOAT, 0x40490fdbLL},
    {"reallengths", Value::INT, 3},
    {"realshorths", Value::INT, 1},
    {"replacementchar", Value::INT, 65533},
    {"shortbitswidth", Value::INT, 16},
    {"shortmaxbits", Value::INT, 65535},
    {"shortmaxint", Value::INT, 32767},
    {"shortminint", Value::INT, -32768},
    {"shortshortbitswidth", Value::INT, 8},
    {"shortshortmaxbits", Value::INT, 255},
    {"shortshortmaxint", Value::INT, 127},
    {"shortshortminint", Value::INT, -128},
    {"smallreal", Value::FLOAT, 0x34000000LL},
    {"wordbitswidth", Value::INT, 64},
    {"wordmaxbits", Value::LONG, -1LL},
    {"wordmaxint", Value::LONG, 9223372036854775807LL},
    {"wordmaxreal", Value::DOUBLE, static_cast<long long>(0x7fefffffffffffffULL)},
    {"wordminint", Value::LONG, -9223372036854775807LL - 1},
    {"wordminreal", Value::DOUBLE, static_cast<long long>(0xffefffffffffffffULL)},
    {"wordpi", Value::DOUBLE, static_cast<long long>(0x400921fb54442d18ULL)},
    {"wordsmallreal", Value::DOUBLE, static_cast<long long>(0x3cb0000000000000ULL)},
};

const Constant POSIX[] = {
    {"fileodefault", Value::INT, -1717986919},
    {"fileordonly", Value::INT, 0},
    {"fileordwr", Value::INT, 2},
    {"fileotrunc", Value::INT, 8},
    {"fileowronly", Value::INT, 1},
    {"seekcur", Value::INT, 0},
    {"seekend", Value::INT, 1},
    {"seekset", Value::INT, 2},
    {"stderr", Value::INT, 2},
    {"stdin", Value::INT, 0},
    {"stdout", Value::INT, 1},
};

Value valueOf(const Constant &c) {
  switch (c.kind) {
    case Value::INT: return Value::ofInt(static_cast<int>(c.bits));
    case Value::LONG: return Value::ofLong(c.bits);
    case Value::FLOAT: {
      uint32_t bits = static_cast<uint32_t>(c.bits);
      float f;
      std::memcpy(&f, &bits, sizeof f);
      return Value::ofFloat(f);
    }
    case Value::DOUBLE: {
      double d;
      std::memcpy(&d, &c.bits, sizeof d);
      return Value::ofDouble(d);
    }
    default: return Value::ofBool(c.bits != 0);
  }
}

}  // namespace

Value standardConstant(bool posix, const String &name) {
  if (posix) {
    for (const Constant &c : POSIX) {
      if (name.equals(c.name)) {
        return valueOf(c);
      }
    }
  } else {
    for (const Constant &c : STANDARD) {
      if (name.equals(c.name)) {
        return valueOf(c);
      }
    }
  }
  return Value();
}

}  // namespace a68c
