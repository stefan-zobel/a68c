// C++ port of a68j's Taxes.java, itself a port of ga68's
// a68-parser-taxes.cc: symbol table management.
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

// Symbol table handling, managing TAGS.
//
// Porting notes: the int arguments of the C version that hold an
// attribute (the a of a68_add_tag, the result of
// a68_first_tag_global, the HEAP qualifiers) are Attributes. The
// priority argument p of a68_add_tag stays an int; where C
// passes an attribute there (NORMAL_IDENTIFIER, ROUTINE_TEXT, STOP, ...) its
// ordinal(), which equals the C enum value, is passed.
namespace Taxes {

// a68_set_proc_level: Set level for procedures.
void setProcLevel(A68 &a68, Node *p, int n);
// a68_set_nest: Set nests for diagnostics.
void setNest(A68 &a68, Node *p, Node *s);
// a68_first_tag_global: Find a tag, searching symbol tables towards the root.
Attribute firstTagGlobal(A68 &a68, Table *table, String name);
// a68_collect_taxes: Driver for the processing of TAXes.
void collectTaxes(A68 &a68, Node *p);
// a68_add_tag: Add tag to local symbol table.
Tag *addTag(A68 &a68, Table *s, Attribute a, Node *n, Moid *m, int p);
// a68_find_tag_global: Find a tag, searching symbol tables towards the root.
Tag *findTagGlobal(A68 &a68, Table *table, Attribute a, String name);
// a68_is_identifier_or_label_global: Whether identifier or label global.
// Returns IDENTIFIER, LABEL or STOP (C: 0).
Attribute isIdentifierOrLabelGlobal(A68 &a68, Table *table, String name);
// a68_reset_symbol_table_nest_count: Reset symbol table nest count.
void resetSymbolTableNestCount(A68 &a68, Node *p);
// a68_bind_routine_tags_to_tree: Bind routines in symbol table to the tree.
void bindRoutineTagsToTree(A68 &a68, Node *p);
// a68_fill_symbol_table_outer: Fill outer level of symbol table.
void fillSymbolTableOuter(A68 &a68, Node *p, Table *s);
// a68_finalise_symbol_table_setup: Final structure of symbol table after parsing.
void finaliseSymbolTableSetup(A68 &a68, Node *p, int l);
// a68_preliminary_symbol_table_setup: First structure of symbol table for parsing.
void preliminarySymbolTableSetup(A68 &a68, Node *p);
// a68_mark_moids: Traverse tree and mark modes as used.
void markMoids(A68 &a68, Node *p);
// a68_mark_auxilliary: Mark various tags as used.
void markAuxilliary(A68 &a68, Node *p);
// a68_warn_for_unused_tags: Driver for traversing tree and warn for unused tags.
void warnForUnusedTags(A68 &a68, Node *p);
// a68_jumps_from_procs: Mark jumps and procedured jumps.
void jumpsFromProcs(A68 &a68, Node *p);

}  // namespace Taxes

}  // namespace a68c
