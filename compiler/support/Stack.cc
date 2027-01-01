// A thread with a large stack for the a68c compiler.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "support/Stack.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <pthread.h>
#endif

namespace a68c {

namespace {

struct Call {
  const std::function<int()> *body;
  int result;
};

#ifdef _WIN32
DWORD WINAPI run(LPVOID arg) {
  Call *call = static_cast<Call *>(arg);
  call->result = (*call->body)();
  return 0;
}
#else
void *run(void *arg) {
  Call *call = static_cast<Call *>(arg);
  call->result = (*call->body)();
  return nullptr;
}
#endif

}  // namespace

int runWithStack(size_t size, const std::function<int()> &body) {
  Call call{&body, 4};
#ifdef _WIN32
  // The size is reserved, and committed only as the stack grows.
  HANDLE thread = CreateThread(nullptr, size, run, &call, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
  if (thread == nullptr) {
    return body();
  }
  WaitForSingleObject(thread, INFINITE);
  CloseHandle(thread);
#else
  pthread_attr_t attr;
  pthread_t thread;
  pthread_attr_init(&attr);
  if (pthread_attr_setstacksize(&attr, size) != 0 || pthread_create(&thread, &attr, run, &call) != 0) {
    pthread_attr_destroy(&attr);
    return body();
  }
  pthread_attr_destroy(&attr);
  pthread_join(thread, nullptr);
#endif
  return call.result;
}

}  // namespace a68c
