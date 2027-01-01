// a68c runtime of the C back end: the functions of the module Math and the
// powers of ten.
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

// The module Math (backend/lib/math.a68): the inverse hyperbolic functions and
// the gamma function.
//
// The C libraries have them too, but differ in the last digits and at the
// poles.  Here an argument outside the domain gives NaN and a pole an
// infinity on every system; nothing is a runtime error.

#include "a68.h"

#include <cmath>
#include <limits>

// Ten powers with the first digits T of the exponent, from 0 to 9 or from 9
// to 0.
#define UP(t)                                                                  \
  1e##t##0, 1e##t##1, 1e##t##2, 1e##t##3, 1e##t##4, 1e##t##5, 1e##t##6,        \
      1e##t##7, 1e##t##8, 1e##t##9
#define DOWN(t)                                                                \
  1e-##t##9, 1e-##t##8, 1e-##t##7, 1e-##t##6, 1e-##t##5, 1e-##t##4, 1e-##t##3, \
      1e-##t##2, 1e-##t##1, 1e-##t##0

const double a68_powers_of_ten[323 + 308 + 1] = {
    1e-323, 1e-322, 1e-321, 1e-320,
    DOWN(31), DOWN(30), DOWN(29), DOWN(28), DOWN(27), DOWN(26), DOWN(25),
    DOWN(24), DOWN(23), DOWN(22), DOWN(21), DOWN(20), DOWN(19), DOWN(18),
    DOWN(17), DOWN(16), DOWN(15), DOWN(14), DOWN(13), DOWN(12), DOWN(11),
    DOWN(10), DOWN(9), DOWN(8), DOWN(7), DOWN(6), DOWN(5), DOWN(4), DOWN(3),
    DOWN(2), DOWN(1),
    1e-9, 1e-8, 1e-7, 1e-6, 1e-5, 1e-4, 1e-3, 1e-2, 1e-1,
    1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9,
    UP(1), UP(2), UP(3), UP(4), UP(5), UP(6), UP(7), UP(8), UP(9), UP(10),
    UP(11), UP(12), UP(13), UP(14), UP(15), UP(16), UP(17), UP(18), UP(19),
    UP(20), UP(21), UP(22), UP(23), UP(24), UP(25), UP(26), UP(27), UP(28),
    UP(29),
    1e300, 1e301, 1e302, 1e303, 1e304, 1e305, 1e306, 1e307, 1e308};

#undef UP
#undef DOWN

namespace {

constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kPi = 3.141592653589793;
constexpr double kLn2 = 0.6931471805599453;
constexpr double kLnSqrt2Pi = 0.9189385332046728;

// Above this, x and x + 1/x are the same in double precision.
constexpr double kLarge = 0x1p28;

// The Lanczos approximation with g = 7 and nine coefficients.
constexpr double kG = 7;
constexpr double kLanczos[] = {
    0.99999999999980993,  676.5203681218851,     -1259.1392167224028,
    771.32342877765313,   -176.61502916214059,   12.507343278686905,
    -0.13857109526572012, 9.9843695780195716e-6, 1.5056327351493116e-7,
};

// The Lanczos sum for an argument of at least 0.5; x is one less.
double lanczos_sum(double x) {
  double a = kLanczos[0];
  for (int i = 1; i < 9; i++)
    a += kLanczos[i] / (x + i);
  return a;
}

bool is_integer(double x) { return x == std::floor(x); }

// sin (pi x), exact at the integers and halves.
double sin_pi(double x) {
  double r = x - 2 * std::floor(x / 2); // in [0, 2)
  if (r == 0 || r == 1)
    return 0;
  if (r == 0.5)
    return 1;
  if (r == 1.5)
    return -1;
  return std::sin(kPi * r);
}

} // namespace

// ln (x + sqrt (x^2 + 1)), odd.
double a68_math_asinh(double x) {
  double a = std::fabs(x);
  double r;
  if (std::isnan(x) || std::isinf(x))
    return x;
  if (a > kLarge) {
    r = std::log(a) + kLn2;
  } else if (a > 2) {
    r = std::log(2 * a + 1 / (a + std::sqrt(a * a + 1)));
  } else {
    double a2 = a * a;
    r = std::log1p(a + a2 / (1 + std::sqrt(1 + a2)));
  }
  return std::copysign(r, x);
}

// ln (x + sqrt (x^2 - 1)), for x >= 1.
double a68_math_acosh(double x) {
  if (std::isnan(x) || x < 1)
    return kNaN;
  if (x == kInf)
    return x;
  if (x > kLarge)
    return std::log(x) + kLn2;
  if (x > 2)
    return std::log(2 * x - 1 / (x + std::sqrt(x * x - 1)));
  double t = x - 1;
  return std::log1p(t + std::sqrt(2 * t + t * t));
}

// ln ((1 + x) / (1 - x)) / 2, odd; an infinity at 1 and -1.
double a68_math_atanh(double x) {
  double a = std::fabs(x);
  double r;
  if (std::isnan(x) || a > 1)
    return kNaN;
  if (a == 1)
    r = kInf;
  else if (a < 0.5)
    r = 0.5 * std::log1p(2 * a + 2 * a * a / (1 - a));
  else
    r = 0.5 * std::log1p(2 * a / (1 - a));
  return std::copysign(r, x);
}

// (x - 1)! for the positive integers; NaN at the negative integers, an
// infinity at plus or minus 0 and where the value is too large.
double a68_math_gamma(double x) {
  if (std::isnan(x) || x == -kInf)
    return kNaN;
  if (x == 0)
    return std::copysign(kInf, x);
  if (is_integer(x)) {
    if (x < 0)
      return kNaN;
    if (x > 171)
      return kInf;
    double f = 1;
    for (int i = 2; i < static_cast<int>(x); i++)
      f *= i;
    return f;
  }
  // Reflection: gamma (x) gamma (1 - x) = pi / sin (pi x).
  if (x < 0.5)
    return kPi / (sin_pi(x) * a68_math_gamma(1 - x));
  if (x > 171.7)
    return kInf;
  double y = x - 1;
  double t = y + kG + 0.5;
  // t^(y + 0.5) in two halves, which do not overflow below 171.7.
  double h = std::pow(t, (y + 0.5) / 2);
  return std::sqrt(2 * kPi) * h * std::exp(-t) * h * lanczos_sum(y);
}

// ln |gamma (x)|: an infinity at 0 and the negative integers.
double a68_math_lgamma(double x) {
  if (std::isnan(x))
    return x;
  if (std::isinf(x) || (x <= 0 && is_integer(x)))
    return kInf;
  if (x == 1 || x == 2)
    return 0;
  if (x < 0.5)
    return std::log(kPi / std::fabs(sin_pi(x))) - a68_math_lgamma(1 - x);
  double y = x - 1;
  double t = y + kG + 0.5;
  return kLnSqrt2Pi + (y + 0.5) * std::log(t) - t + std::log(lanczos_sum(y));
}

// The logarithm of gamma: NaN where gamma is negative.
double a68_math_ln_gamma(double x) {
  double g = a68_math_gamma(x);
  return g < 0 ? kNaN : std::log(g);
}
