// A thread with a large stack for the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <functional>

namespace a68c {

// Runs BODY in a thread with a stack of SIZE bytes and returns its result.
// The front end recurses deeply: once per nested construct and once per
// element of a long list.
int runWithStack(size_t size, const std::function<int()> &body);

}  // namespace a68c
