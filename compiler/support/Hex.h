// Real numbers in hexadecimal for the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "support/String.h"

namespace a68c {

// The finite number D as a hexadecimal constant of C: 0x1.8p1 for 3,
// 0x0.0p0 for zero, 0x0.0000000000001p-1022 for the smallest number.  The
// fraction has as many digits as it needs, at least one.
String hexDouble(double d);

// The same for a single real number; the smallest one is 0x0.000002p-126.
String hexFloat(float f);

}  // namespace a68c
