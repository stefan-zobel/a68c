// C++ port of a68j's Exports.java, itself a port of ga68's a68-exports.cc.
// Original: Copyright (C) 2025 Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// Emit the module interfaces of a prelude packet.
//
// Instead of assembler directives for the .a68_exports section,
// the export data is written to a byte buffer with the same layout (little
// endian, 8-byte pointers as on x86_64). The buffer is what ga68 would put in
// the section; a68j writes it to a .m68 file, which
// Imports reads ("a file containing nothing but Algol 68 export
// data").
namespace Exports {

// The export section being written (C: asm_out_file in the exports section).
struct Asm {
  // A delta to a mode whose label is not bound yet.
  struct Fixup {
    int at;
    Moid *mode;
  };

  // The size of the target's pointer type, in bytes (x86-64).
  static constexpr int PTR_SIZE = 8;

  std::string out;
  // ASM_LABEL (m): offset of the emitted mode, -1 while it is being emitted.
  Map<Moid *, int> modeLabel;
  List<Fixup> fixups;
  int moduleLabel = 0;

  int pos() const { return static_cast<int>(out.size()); }

  // dw2_asm_output_data (SIZE, VALUE): little endian.
  void data(int size, long long value) {
    for (int i = 0; i < size; i++) {
      out += static_cast<char>((static_cast<unsigned long long>(value) >> (8 * i)) & 0xff);
    }
  }

  // dw2_asm_output_delta (PTR_SIZE, ASM_LABEL (M), module_label).
  void modeDelta(Moid *m) {
    if (!modeLabel.containsKey(m) || modeLabel.get(m) < 0) {
      fixups.add(Fixup{pos(), m});
      data(PTR_SIZE, 0);
    } else {
      data(PTR_SIZE, modeLabel.get(m) - moduleLabel);
    }
  }

  String finish() {
    std::string b = out;
    for (const Fixup &f : fixups) {
      long long v = modeLabel.get(f.mode) - moduleLabel;
      for (int i = 0; i < PTR_SIZE; i++) {
        b[f.at + i] = static_cast<char>(static_cast<unsigned long long>(v) >> (8 * i));
      }
    }
    return String(b);
  }
};

// Create a new module interface, initially with no modes and no
// extracts. MODULE_NAME is the name of the module as it is accessed at the
// source level, which corresponds to a bold word.
Moif *moifNew(A68 &a68, String moduleName);
// Add a new identifier extract to a module interface.
void addIdentifierToMoif(A68 &a68, Moif *moif, Tag *tag, String tagSymbol);
// a68_do_exports: the export data for the module definitions in the parse
// tree P (empty if there are none). Lowering mangles the symbols of the
// public declarations; that is done here in the same order.
String doExports(A68 &a68, Node *p);

}  // namespace Exports

}  // namespace a68c
