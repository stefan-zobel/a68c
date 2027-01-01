// Export data in object files.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/ElfSection.h"

namespace a68c {
namespace ElfSection {

String findObjectExportData(A68 &a68, String filename, String content) {
  // A file that is not recognized as an object file has no export data.
  return nullptr;
}

}  // namespace ElfSection
}  // namespace a68c
