// a68c runtime of the C back end: regular expressions for the module Regex.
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

// The module Regex (backend/lib/regex.a68) has the regular expressions of
// Algol 68 Genie: the extended ones of POSIX, where "^" and "$" also match at
// a newline, which "." and a list such as [^a] do not match, and with the
// operators \w \W \s \S \b \B \< \> \` \' of GNU.  Back-references are not
// supported.
//
// A pattern becomes a list of instructions.  The search goes through the text
// once and follows all possible ways at the same time, so its time is at most
// proportional to the product of both lengths.  It finds the longest one of the
// matches that start first.

#include "a68.h"
#include "a68_collections.h"
#include "a68_text.h"
#include "a68_threads.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>

using namespace a68;

namespace {

constexpr int64_t kNoMatch = -1, kInvalid = -2;

enum class Op : int32_t {
  // These match one character.
  CHARACTER, // X
  ANY,       // all but a newline
  SET,       // those of the set X
  // These match an empty string at some places.
  LINE_START,
  LINE_END,
  TEXT_START,
  TEXT_END,
  WORD_START,
  WORD_END,
  WORD_EDGE,
  NO_WORD_EDGE,
  // X and Y are relative to the instruction.
  JUMP,
  SPLIT, // go on at X and at Y
  MATCH,
};

struct Instruction {
  Op op;
  int32_t x, y;
};

struct Range {
  int32_t first, last;
};

// The characters of COUNT ranges from the range FIRST on, or all others.
struct Set {
  size_t first, count;
  bool negated;
};

struct Program {
  Buffer<int32_t> pattern;
  Buffer<Instruction> code;
  Buffer<Range> ranges;
  Buffer<Set> sets;
  enum { VALID, INVALID, BACK_REFERENCE } state = VALID;
  int32_t first = -1; // the character that every match starts with, or -1
  int users = 1;

  bool has(size_t set, int32_t c) const {
    const Set &s = sets.data[set];
    for (size_t i = s.first; i < s.first + s.count; i++)
      if (c >= ranges.data[i].first && c <= ranges.data[i].last)
        return !s.negated;
    return s.negated;
  }
};

constexpr Range kAlnum[] = {{'0', '9'}, {'A', 'Z'}, {'a', 'z'}};
constexpr Range kAlpha[] = {{'A', 'Z'}, {'a', 'z'}};
constexpr Range kBlank[] = {{'\t', '\t'}, {' ', ' '}};
constexpr Range kCntrl[] = {{0, 31}, {127, 127}};
constexpr Range kDigit[] = {{'0', '9'}};
constexpr Range kGraph[] = {{33, 126}};
constexpr Range kLower[] = {{'a', 'z'}};
constexpr Range kPrint[] = {{32, 126}};
constexpr Range kPunct[] = {{33, 47}, {58, 64}, {91, 96}, {123, 126}};
constexpr Range kSpace[] = {{'\t', '\r'}, {' ', ' '}};
constexpr Range kUpper[] = {{'A', 'Z'}};
constexpr Range kXdigit[] = {{'0', '9'}, {'A', 'F'}, {'a', 'f'}};
constexpr Range kWord[] = {{'0', '9'}, {'A', 'Z'}, {'_', '_'}, {'a', 'z'}};

struct Class {
  const char *name;
  const Range *ranges;
  size_t count;
};

template <size_t N>
constexpr Class named(const char *name, const Range (&ranges)[N]) {
  return {name, ranges, N};
}

constexpr Class kClasses[] = {
    named("alnum", kAlnum), named("alpha", kAlpha), named("blank", kBlank),
    named("cntrl", kCntrl), named("digit", kDigit), named("graph", kGraph),
    named("lower", kLower), named("print", kPrint), named("punct", kPunct),
    named("space", kSpace), named("upper", kUpper), named("xdigit", kXdigit),
};

bool is_word(int32_t c) {
  for (const Range &r : kWord)
    if (c >= r.first && c <= r.last)
      return true;
  return false;
}

// ---------------------------------------------------------------------------
// From a pattern to a program.
// ---------------------------------------------------------------------------

class Compiler {
 public:
  explicit Compiler(Program &program)
      : program_(program), code_(program.code), at_(program.pattern.data),
        end_(at_ + program.pattern.size) {}

  void compile() {
    if (!alternatives(0) || code_.size > kMaxCode) {
      program_.state = Program::INVALID;
      return;
    }
    emit(Op::MATCH);
    if (back_reference_)
      program_.state = Program::BACK_REFERENCE;
    const Instruction *i = code_.data;
    while (i->op == Op::JUMP)
      i += i->x;
    if (i->op == Op::CHARACTER)
      program_.first = i->x;
  }

 private:
  static constexpr int kMaxDepth = 10000;
  static constexpr int kMaxRepeat = 32767;
  static constexpr int kNoLimit = -1;
  static constexpr size_t kMaxCode = size_t{1} << 20;

  bool more() const { return at_ < end_; }
  bool next_is(int32_t c) const { return more() && *at_ == c; }
  bool take(int32_t c) {
    if (!next_is(c))
      return false;
    at_++;
    return true;
  }

  void emit(Op op, int32_t x = 0, int32_t y = 0) { code_.append({op, x, y}); }

  // Branches separated by "|", up to the end or to the ")" of a group.
  bool alternatives(int depth) {
    if (depth > kMaxDepth)
      return false;
    unsigned before = groups_done_, after = before;
    int32_t last_jump = -1; // from the end of a branch; they are a list
    size_t start = code_.size;
    emit(Op::JUMP, 1);
    while (branch(depth)) {
      if (!take('|')) {
        auto end = static_cast<int32_t>(code_.size);
        while (last_jump >= 0) {
          int32_t i = last_jump;
          last_jump = code_.data[i].x;
          code_.data[i].x = end - i;
        }
        groups_done_ |= after;
        return true;
      }
      // A branch does not know the groups of the others.
      after |= groups_done_;
      groups_done_ = before;
      emit(Op::JUMP, last_jump);
      last_jump = static_cast<int32_t>(code_.size) - 1;
      code_.data[start] = {Op::SPLIT, 1,
                           static_cast<int32_t>(code_.size - start)};
      start = code_.size;
      emit(Op::JUMP, 1);
    }
    return false;
  }

  bool branch(int depth) {
    while (more() && *at_ != '|' && !(*at_ == ')' && depth > 0)) {
      size_t start = code_.size;
      bool repeatable = true;
      if (!item(depth, repeatable))
        return false;
      while (repeatable && more()) {
        int least, most;
        if (take('*'))
          least = 0, most = kNoLimit;
        else if (take('+'))
          least = 1, most = kNoLimit;
        else if (take('?'))
          least = 0, most = 1;
        else if (!take('{'))
          break;
        else if (!limits(least, most))
          return false;
        if (!repeat(start, least, most))
          return false;
      }
    }
    return true;
  }

  // One item; nothing can repeat those that match at a place only.
  bool item(int depth, bool &repeatable) {
    int32_t c = *at_++;
    switch (c) {
    case '*':
    case '+':
    case '?':
    case '{':
      return false;
    case '^':
    case '$':
      repeatable = false;
      emit(c == '^' ? Op::LINE_START : Op::LINE_END);
      return true;
    case '.':
      emit(Op::ANY);
      return true;
    case '[':
      return list();
    case '(': {
      int group = ++groups_;
      if (!alternatives(depth + 1) || !take(')'))
        return false;
      if (group <= 9)
        groups_done_ |= 1u << group;
      return true;
    }
    case '\\':
      return more() && escaped(*at_++, repeatable);
    default:
      emit(Op::CHARACTER, c);
      return true;
    }
  }

  bool escaped(int32_t c, bool &repeatable) {
    Op op;
    switch (c) {
    case 'w':
    case 'W':
      word_or_space(kWord, c == 'W');
      return true;
    case 's':
    case 'S':
      word_or_space(kSpace, c == 'S');
      return true;
    case '<': op = Op::WORD_START; break;
    case '>': op = Op::WORD_END; break;
    case 'b': op = Op::WORD_EDGE; break;
    case 'B': op = Op::NO_WORD_EDGE; break;
    case '`': op = Op::TEXT_START; break;
    case '\'': op = Op::TEXT_END; break;
    default:
      if (c >= '1' && c <= '9') {
        if (!(groups_done_ & 1u << (c - '0')))
          return false;
        back_reference_ = true;
      }
      emit(Op::CHARACTER, c);
      return true;
    }
    repeatable = false;
    emit(op);
    return true;
  }

  template <size_t N>
  void word_or_space(const Range (&ranges)[N], bool negated) {
    size_t first = program_.ranges.size;
    program_.ranges.append(ranges, N);
    add_set(first, negated);
  }

  void add_set(size_t first, bool negated) {
    emit(Op::SET, static_cast<int32_t>(program_.sets.size));
    program_.sets.append({first, program_.ranges.size - first, negated});
  }

  // A list such as [a-z_] after the "[".
  bool list() {
    size_t first = program_.ranges.size;
    bool negated = take('^');
    for (bool start = true; start || !next_is(']'); start = false) {
      int32_t from, to;
      bool is_class = false;
      // "-" is a character at the start and at the end.
      if (!start && next_is('-') && !(at_ + 1 < end_ && at_[1] == ']'))
        return false;
      if (!element(from, is_class))
        return false;
      to = from;
      if (next_is('-') && !(at_ + 1 < end_ && at_[1] == ']')) {
        at_++;
        bool is_class_too = false;
        if (is_class || !element(to, is_class_too) || is_class_too || to < from)
          return false;
      }
      if (!is_class)
        program_.ranges.append({from, to});
      if (!more())
        return false;
    }
    at_++;
    if (negated)
      program_.ranges.append({'\n', '\n'});
    add_set(first, negated);
    return true;
  }

  // A character C of a list, or a class, whose characters are added.
  bool element(int32_t &c, bool &is_class) {
    if (!more())
      return false;
    c = *at_++;
    if (c != '[' || !(next_is(':') || next_is('=') || next_is('.')))
      return true;
    int32_t kind = *at_++;
    const int32_t *name = at_;
    while (at_ + 1 < end_ && !(at_[0] == kind && at_[1] == ']'))
      at_++;
    if (at_ + 1 >= end_)
      return false;
    auto length = static_cast<size_t>(at_ - name);
    at_ += 2;
    is_class = kind != '.';
    if (kind == ':')
      return add_class(name, length);
    if (length != 1)
      return false;
    c = *name;
    if (is_class)
      program_.ranges.append({c, c});
    return true;
  }

  bool add_class(const int32_t *name, size_t length) {
    for (const Class &k : kClasses) {
      if (std::strlen(k.name) != length)
        continue;
      size_t i = 0;
      while (i < length && name[i] == k.name[i])
        i++;
      if (i == length) {
        program_.ranges.append(k.ranges, k.count);
        return true;
      }
    }
    return false;
  }

  // {2}, {2,}, {,3} or {2,3} after the "{".
  bool limits(int &least, int &most) {
    int first = number();
    least = first < 0 ? 0 : first;
    if (take(',')) {
      most = number();
      if (most >= 0 && most < least)
        return false;
    } else {
      if (first < 0)
        return false;
      most = least;
    }
    return take('}') && least <= kMaxRepeat && most <= kMaxRepeat;
  }

  // A number, or -1 if there is none.
  int number() {
    int n = -1;
    for (; more() && *at_ >= '0' && *at_ <= '9'; at_++) {
      n = (n < 0 ? 0 : n) * 10 + (*at_ - '0');
      if (n > kMaxRepeat)
        n = kMaxRepeat + 1;
    }
    return n;
  }

  // Repeat the instructions from START on.
  bool repeat(size_t start, int least, int most) {
    size_t size = code_.size - start;
    auto times = static_cast<size_t>(most == kNoLimit ? least + 1 : most);
    if (code_.size + times * (size + 2) > kMaxCode)
      return false;
    if (most == 0)
      code_.size = start;
    if (most == 0 || size == 0)
      return true;
    auto length = static_cast<int32_t>(size);
    if (least == 0) {
      emit(Op::JUMP);
      Instruction *first = code_.data + start;
      std::memmove(first + 1, first, size * sizeof(Instruction));
      if (most == kNoLimit) {
        *first = {Op::SPLIT, 1, length + 2};
        emit(Op::JUMP, -(length + 1));
        return true;
      }
      *first = {Op::SPLIT, 1, most * (length + 1)};
      optional(start + 1, size, most - 1);
      return true;
    }
    for (int i = 1; i < least; i++)
      copy(start, size);
    if (most == kNoLimit)
      emit(Op::SPLIT, -length, 1);
    else
      optional(start, size, most - least);
    return true;
  }

  // Up to TIMES more copies of the SIZE instructions from START on.
  void optional(size_t start, size_t size, int times) {
    for (; times > 0; times--) {
      emit(Op::SPLIT, 1, times * (static_cast<int32_t>(size) + 1));
      copy(start, size);
    }
  }

  void copy(size_t start, size_t size) {
    code_.extend(size); // this can move them
    code_.append(code_.data + start, size);
  }

  Program &program_;
  Buffer<Instruction> &code_;
  const int32_t *at_, *end_;
  int groups_ = 0;
  unsigned groups_done_ = 0; // those with a number up to 9 that are complete
  bool back_reference_ = false;
};

// ---------------------------------------------------------------------------
// The search.
// ---------------------------------------------------------------------------

class Search {
 public:
  Search(const Program &program, const int32_t *text, int64_t length,
         bool not_line_start)
      : program_(program), text_(text), length_(length),
        not_line_start_(not_line_start) {
    size_t n = program.code.size;
    size_t bytes = n * (2 * sizeof(Way) + sizeof(int64_t)) +
                   (2 * n + 1) * sizeof(int32_t);
    memory_ = bytes <= sizeof fixed_ ? fixed_ : grow<char>(nullptr, bytes);
    seen_ = reinterpret_cast<int64_t *>(memory_);
    now_ = reinterpret_cast<Way *>(seen_ + n);
    then_ = now_ + n;
    stack_ = reinterpret_cast<int32_t *>(then_ + n);
    for (size_t i = 0; i < n; i++)
      seen_[i] = -1;
  }
  ~Search() {
    if (memory_ != fixed_)
      std::free(memory_);
  }
  Search(const Search &) = delete;
  Search &operator=(const Search &) = delete;

  // The first match as the module wants it.
  int64_t run() {
    for (int64_t i = 0; i <= length_; i++) {
      // The ways are in the order of their starts, and the first one that
      // comes to an instruction keeps it.
      size_t n = count_;
      count_ = 0;
      for (size_t k = 0; k < n; k++) {
        Way way = now_[k];
        if (start_ >= 0 && way.start > start_)
          break;
        if (accepts(program_.code.data[way.at], text_[i - 1]))
          follow(way.at + 1, way.start, i);
      }
      if (start_ < 0) {
        if (count_ == 0 && program_.first >= 0) {
          while (i < length_ && text_[i] != program_.first)
            i++;
          if (i == length_)
            break;
        }
        follow(0, static_cast<int32_t>(i), i);
      } else if (count_ == 0) {
        break;
      }
      Way *w = now_;
      now_ = then_;
      then_ = w;
    }
    return start_ < 0 ? kNoMatch : start_ << 32 | end_;
  }

 private:
  // A match that started at START goes on with the instruction AT, which
  // matches a character.
  struct Way {
    int32_t at, start;
  };

  bool accepts(const Instruction &i, int32_t c) const {
    switch (i.op) {
    case Op::CHARACTER:
      return c == i.x;
    case Op::ANY:
      return c != '\n';
    default:
      return program_.has(static_cast<size_t>(i.x), c);
    }
  }

  // Whether an instruction that matches an empty string does so before
  // character I.
  bool holds(Op op, int64_t i) const {
    switch (op) {
    case Op::LINE_START:
      return i == 0 ? !not_line_start_ : text_[i - 1] == '\n';
    case Op::LINE_END:
      return i == length_ || text_[i] == '\n';
    case Op::TEXT_START:
      return i == 0;
    case Op::TEXT_END:
      return i == length_;
    default:
      break;
    }
    bool before = i > 0 && is_word(text_[i - 1]);
    bool after = i < length_ && is_word(text_[i]);
    switch (op) {
    case Op::WORD_START:
      return !before && after;
    case Op::WORD_END:
      return before && !after;
    case Op::WORD_EDGE:
      return before != after;
    default:
      return before == after;
    }
  }

  // Add the ways from the instruction AT on, before character I.
  void follow(int32_t at, int32_t start, int64_t i) {
    size_t n = 0;
    stack_[n++] = at;
    while (n > 0) {
      at = stack_[--n];
      if (seen_[at] == i)
        continue;
      seen_[at] = i;
      const Instruction &next = program_.code.data[at];
      switch (next.op) {
      case Op::CHARACTER:
      case Op::ANY:
      case Op::SET:
        then_[count_++] = {at, start};
        break;
      case Op::JUMP:
        stack_[n++] = at + next.x;
        break;
      case Op::SPLIT:
        stack_[n++] = at + next.y;
        stack_[n++] = at + next.x;
        break;
      case Op::MATCH:
        start_ = start;
        end_ = i;
        break;
      default:
        if (holds(next.op, i))
          stack_[n++] = at + 1;
      }
    }
  }

  const Program &program_;
  const int32_t *text_;
  int64_t length_;
  bool not_line_start_;
  char *memory_;
  int64_t *seen_; // the last place where an instruction was reached
  Way *now_, *then_;
  int32_t *stack_;
  size_t count_ = 0;
  int64_t start_ = -1, end_ = -1;
  alignas(8) char fixed_[4096];
};

// ---------------------------------------------------------------------------
// The patterns used last.
// ---------------------------------------------------------------------------

constexpr int kKept = 16;
Program *kept[kKept];
Lock kept_lock;

void release(Program *p) {
  if (p && --p->users == 0) {
    p->~Program();
    std::free(p);
  }
}

// The program in place K becomes the first one.
Program *to_front(int k, Program *p) {
  std::memmove(kept + 1, kept, static_cast<size_t>(k) * sizeof *kept);
  p->users++;
  return kept[0] = p;
}

Program *program_for(const int32_t *pattern, size_t length) {
  {
    Guard guard(kept_lock);
    for (int k = 0; k < kKept && kept[k]; k++) {
      Program *p = kept[k];
      if (p->pattern.size == length &&
          (length == 0 || std::memcmp(p->pattern.data, pattern,
                                      length * sizeof *pattern) == 0))
        return to_front(k, p);
    }
  }
  auto p = new (grow<char>(nullptr, sizeof(Program))) Program;
  p->pattern.append(pattern, length);
  Compiler(*p).compile();
  Guard guard(kept_lock);
  release(kept[kKept - 1]);
  return to_front(kKept - 1, p);
}

// The characters of a string, one after the other.
class Characters {
 public:
  explicit Characters(a68_obj *string) : length(a68_elems(string)) {
    auto row = reinterpret_cast<a68_row *>(string);
    int64_t stride = row->dim[0].stride;
    if (length == 0)
      return;
    if (stride == 1 && !row->path) {
      data = static_cast<const int32_t *>(a68_elem_at(string, 0, 4));
      return;
    }
    int32_t *to = copy_.extend(static_cast<size_t>(length));
    for (int64_t i = 0; i < length; i++)
      to[i] = *static_cast<int32_t *>(a68_elem_at(string, i * stride, 4));
    data = to;
  }

  const int32_t *data = nullptr;
  int64_t length;

 private:
  Buffer<int32_t> copy_;
};

} // namespace

extern "C" int64_t a68_jlib_PosixRegex_grep(a68_mut *, a68_obj *pattern,
                                            a68_obj *string,
                                            int32_t not_line_start,
                                            const char *file, int line) {
  // Nothing is allocated in the heap while these are in use.
  Characters p(pattern), s(string);
  Program *program = program_for(p.data, static_cast<size_t>(p.length));
  if (program->state == Program::BACK_REFERENCE)
    a68_error(file, line,
              "back-references in regular expressions are not supported");
  int64_t result =
      program->state == Program::INVALID
          ? kInvalid
          : Search(*program, s.data, s.length, not_line_start != 0).run();
  Guard guard(kept_lock);
  release(program);
  return result;
}
