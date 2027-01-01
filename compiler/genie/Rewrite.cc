// The rewrite of programs for Algol 68 Genie (-fgenie).
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "genie/Rewrite.h"

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "a68.h"

extern "C" {
// The module of the tool, compiled by the first compiler.
void a68m_GENIEREWRITE_prelude(a68_mut *mut);
// Its procedure genie rewrite (see the file with the entry, which the build
// makes).
a68_obj *a68c_genie_rewrite(a68_mut *mut, a68_obj *text, int32_t upper, int32_t forGenie,
                            int32_t keepFormats);
}

namespace a68c {

namespace {

// The tool runs in the thread of the runtime, which owns the heap of the
// tool; the compiler hands it one text after the other.  The state lives as
// long as the process: the thread of the tool still waits when the compiler
// ends.
struct Exchange {
  std::mutex lock;
  std::condition_variable changed;
  bool started = false;
  bool request = false;
  bool done = false;
  std::string input;
  std::string output;
};

Exchange *exchange() {
  static Exchange *e = new Exchange();
  return e;
}

// The thread of the tool: the runtime starts it as it starts a program.
void tool() {
  static char name[] = "a68c";
  static char *arguments[] = {name, nullptr};
  a68_main(1, arguments);
}

class GenieRewrite : public SourceFilter {
 public:
  Result apply(String text) override {
    Exchange *e = exchange();
    String t = text.replace("\r\n", "\n");
    std::string r;
    {
      std::unique_lock<std::mutex> guard(e->lock);
      if (!threadStarted) {
        threadStarted = true;
        std::thread(tool).detach();
      }
      e->changed.wait(guard, [&] { return e->started; });
      e->input = t.str();
      e->request = true;
      e->changed.notify_all();
      e->changed.wait(guard, [&] { return e->done; });
      e->done = false;
      r = e->output;
    }
    if (!r.empty() && r[0] == '\0') {
      size_t colon = r.find(':');
      bool ok;
      int line = Integer::parseInt(String(r.substr(1, colon - 1)), ok);
      return Result{t, line, String(r.substr(colon + 1))};
    }
    return Result{String(r), 0, nullptr};
  }

 private:
  bool threadStarted = false;
};

}  // namespace

SourceFilter *genieRewrite() {
  return new GenieRewrite();
}

}  // namespace a68c

// The particular program of the runtime: it serves the texts of the compiler.
extern "C" void a68_program(a68_mut *mut) {
  using a68c::exchange;
  a68m_GENIEREWRITE_prelude(mut);
  std::unique_lock<std::mutex> guard(exchange()->lock);
  exchange()->started = true;
  exchange()->changed.notify_all();
  for (;;) {
    exchange()->changed.wait(guard, [] { return exchange()->request; });
    exchange()->request = false;
    // The characters of the text are the bytes of the file.
    const std::string &input = exchange()->input;
    std::vector<int32_t> characters(input.size());
    for (size_t i = 0; i < input.size(); i++) {
      characters[i] = static_cast<unsigned char>(input[i]);
    }
    a68_obj *text = a68_string(mut, characters.data(), static_cast<int64_t>(characters.size()));
    // UPPER stropping, for Algol 68 Genie, the format texts are kept.
    a68_obj *result = a68c_genie_rewrite(mut, text, 1, 1, 1);
    std::string &output = exchange()->output;
    output.clear();
    int32_t n = a68_elems(result);
    for (int32_t i = 0; i < n; i++) {
      int32_t c = *static_cast<int32_t *>(a68_elem_at(result, i, 4));
      output += c < 256 ? static_cast<char>(c) : '?';
    }
    exchange()->done = true;
    exchange()->changed.notify_all();
  }
}
