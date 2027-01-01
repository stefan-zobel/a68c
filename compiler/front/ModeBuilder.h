// C++ port of a68j's ModeBuilder.java, itself a port of ga68's
// a68-parser-modes.cc: mode table management.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"

namespace a68c {

// Mode collection, equivalencing and derived modes (a68-parser-modes.cc).
//
// <h2>Porting notes</h2>
//
// - MOID_T ** and PACK_T ** parameters are Refs; the
// mode and pack lists are linked lists exactly as in C, and modes are compared
// by reference.
// - Symbol texts (NSYMBOL, TEXT) are interned token texts,
// so the C pointer comparisons on them are kept as reference comparisons
// (==) on Strings.
//
// Quirks of the original are preserved on purpose and marked with "Sic".
namespace ModeBuilder {

// Count moids in a pack (a68_count_pack_members).
int countPackMembers(A68 &a68, Pack *u);
// Replace a mode by its equivalent mode (a68_resolve_equivalent).
void resolveEquivalent(A68 &a68, Ref<Moid *> m);
// Renumber moids (a68_renumber_moids).
void renumberMoids(A68 &a68, Moid *p, int n);
// See whether a mode equivalent to the mode M exists in the global mode
// table, and return it. Return NO_MOID if no equivalent mode is found
// (a68_search_equivalent_mode).
Moid *searchEquivalentMode(A68 &a68, Moid *m);
// Register mode in the global mode table, if mode is unique (a68_register_extra_mode).
Moid *registerExtraMode(A68 &a68, Ref<Moid *> z, Moid *u);
// Create a new mode (a68_create_mode).
Moid *createMode(A68 &a68, Attribute att, int dim, Node *node, Moid *sub, Pack *pack);
// Create a new mode and add it to chain Z (a68_add_mode).
Moid *addMode(A68 &a68, Ref<Moid *> z, Attribute att, int dim, Node *node, Moid *sub, Pack *pack);
// Contract a UNION (a68_contract_union).
void contractUnion(A68 &a68, Moid *u);
// Absorb UNION pack (a68_absorb_union_pack).
Pack *absorbUnionPack(A68 &a68, Pack *u);
// Add a moid to a pack, maybe with a (field) name (a68_add_mode_to_pack).
void addModeToPack(A68 &a68, Ref<Pack *> p, Moid *m, String text, Node *node);
// Add a moid to a pack, maybe with a (field) name (a68_add_mode_to_pack_end).
void addModeToPackEnd(A68 &a68, Ref<Pack *> p, Moid *m, String text, Node *node);
// Make list of all modes in the program (a68_make_moid_list).
void makeMoidList(A68 &a68, Job &mod);

}  // namespace ModeBuilder

}  // namespace a68c
