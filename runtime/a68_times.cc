// a68c runtime of the C back end: the clock for the module Times.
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

// The module Times (backend/lib/times.a68): its procedures of Algol 68 Genie,
// without the modes for dates, date-times, durations and periods.

#include "a68.h"
#include "a68_collections.h"
#include "a68_io.h"
#include "a68_threads.h"

#include <cmath>
#include <cstdint>

#ifndef _WIN32
#include <time.h>
#endif

using namespace a68;

namespace {

constexpr int kFields = 8;

struct Fields {
  int32_t value[kFields];
};

#ifdef _WIN32

int64_t monotonic_nanos() {
  LARGE_INTEGER now, frequency;
  QueryPerformanceCounter(&now);
  QueryPerformanceFrequency(&frequency);
  int64_t f = frequency.QuadPart;
  return now.QuadPart / f * 1000000000 + now.QuadPart % f * 1000000000 / f;
}

double cpu_seconds() {
  FILETIME created, ended, kernel, user;
  if (!GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user))
    return 0;
  auto ticks = [](const FILETIME &t) {
    return static_cast<uint64_t>(t.dwHighDateTime) << 32 | t.dwLowDateTime;
  };
  return static_cast<double>(ticks(kernel) + ticks(user)) / 1e7;
}

// The functions of Windows and not localtime, which misunderstands a variable
// TZ such as Europe/Berlin.
Fields clock_fields(bool local) {
  SYSTEMTIME t;
  bool summer = false;
  GetSystemTime(&t);
  if (local) {
    TIME_ZONE_INFORMATION zone;
    SYSTEMTIME utc = t;
    summer = GetTimeZoneInformation(&zone) == TIME_ZONE_ID_DAYLIGHT;
    if (!SystemTimeToTzSpecificLocalTime(nullptr, &utc, &t))
      GetLocalTime(&t);
  }
  return {{t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
           t.wDayOfWeek + 1, summer}};
}

void wait_nanos(int64_t n) {
  int64_t milliseconds = (n + 999999) / 1000000;
  Sleep(static_cast<DWORD>(milliseconds < 1000000000 ? milliseconds
                                                     : 1000000000));
}

#else

int64_t nanos(clockid_t clock) {
  timespec t;
  if (clock_gettime(clock, &t) != 0)
    return 0;
  return int64_t{t.tv_sec} * 1000000000 + t.tv_nsec;
}

int64_t monotonic_nanos() { return nanos(CLOCK_MONOTONIC); }

double cpu_seconds() {
  return static_cast<double>(nanos(CLOCK_PROCESS_CPUTIME_ID)) / 1e9;
}

Fields clock_fields(bool local) {
  time_t now = time(nullptr);
  tm t = {};
  if (local)
    localtime_r(&now, &t);
  else
    gmtime_r(&now, &t);
  return {{t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min,
           t.tm_sec, t.tm_wday + 1, t.tm_isdst > 0}};
}

void wait_nanos(int64_t n) {
  timespec t;
  t.tv_sec = static_cast<time_t>(n / 1000000000);
  t.tv_nsec = static_cast<long>(n % 1000000000);
  nanosleep(&t, nullptr);
}

#endif

// Taken before the main function runs, in programs that use the module.
const int64_t start_nanos = monotonic_nanos();

a68_obj *fields_row(a68_mut *mut, bool local) {
  Fields fields = clock_fields(local);
  a68_obj *row = new_row(mut, &a68_ints, kFields);
  std::memcpy(a68_elem_at(row, 0, sizeof(int32_t)), fields.value,
              sizeof fields.value);
  return row;
}

} // namespace

extern "C" {

a68_obj *a68_jlib_Times_localTime(a68_mut *mut, const char *, int) {
  return fields_row(mut, true);
}

a68_obj *a68_jlib_Times_utcTime(a68_mut *mut, const char *, int) {
  return fields_row(mut, false);
}

// REAL is a float.
float a68_jlib_Times_cpuTime(a68_mut *, const char *, int) {
  return static_cast<float>(cpu_seconds());
}

float a68_jlib_Times_wallTime(a68_mut *, const char *, int) {
  return static_cast<float>(
      static_cast<double>(monotonic_nanos() - start_nanos) / 1e9);
}

// The output appears before the program waits.
int32_t a68_jlib_Times_sleep(a68_mut *mut, float seconds, const char *file,
                             int line) {
  double a = std::fabs(static_cast<double>(seconds));
  if (!(a < 9e9))
    a68_error(file, line, "invalid argument for sleep");
  int64_t end = monotonic_nanos() + static_cast<int64_t>(a * 1e9);
  outside(mut, [&] {
    a68_flush_output();
    for (int64_t left = end - monotonic_nanos(); left > 0;
         left = end - monotonic_nanos())
      wait_nanos(left);
  });
  return 0;
}

} // extern "C"
