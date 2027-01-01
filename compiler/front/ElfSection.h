// Export data in object files.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Types.h"

namespace a68c {

namespace ElfSection {

// Look for export data in the object file FILENAME with the content
// CONTENT: the section .a68_exports of an ELF file.  Null if there is none.
String findObjectExportData(A68 &a68, String filename, String content);

}  // namespace ElfSection

}  // namespace a68c
