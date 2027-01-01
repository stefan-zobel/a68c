// C++ port of a68j's MoidsMisc.java, itself a port of ga68's
// a68-moids-misc.cc: miscellaneous MOID routines.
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

// Miscellaneous MOID routines (a68-moids-misc.cc): mode checker helpers,
// coercibility predicates, balancing and coercion insertion.
//
// <h2>Porting notes</h2>
//
// - Deflexing strategies stay int; the constants of the C enum in
// a68.h are defined here (NO_DEFLEXING ... SKIP_DEFLEXING).
// - Sorts (int sort, int c) and attributes are
// Attributes; MOID_T ** / SOID_T ** are Refs,
// bool * out-parameters are boolean[] of length 1.
// - The macros IS_INTEGRAL, IS_BITS, IS_REAL and
// A68_IF_MODE_IS_WELL have no shared Java equivalent yet and are
// private helpers here.
//
// Quirks of the original are preserved on purpose and marked with "Sic".
namespace MoidsMisc {

// NO_DEFLEXING (a68.h).
inline const int NO_DEFLEXING = 1;
// SAFE_DEFLEXING (a68.h).
inline const int SAFE_DEFLEXING = 2;
// ALIAS_DEFLEXING (a68.h).
inline const int ALIAS_DEFLEXING = 3;
// FORCE_DEFLEXING (a68.h).
inline const int FORCE_DEFLEXING = 4;
// SKIP_DEFLEXING (a68.h).
inline const int SKIP_DEFLEXING = 5;
// A68_DEPREF (a68.h).
inline const bool A68_DEPREF = true;
// A68_NO_DEPREF (a68.h).
inline const bool A68_NO_DEPREF = false;
// Absorb nested series modes recursively (a68_absorb_series_pack).
void absorbSeriesPack(A68 &a68, Ref<Moid *> p);
// Make SERIES (u, v) (a68_make_series_from_moids).
Moid *makeSeriesFromMoids(A68 &a68, Moid *u, Moid *v);
// Absorb firmly related unions in mode (a68_absorb_related_subsets).
//
// For instance invalid UNION (PROC REF UNION (A, B), A, B) -> valid
// UNION (A, B), which is used in balancing conformity clauses.
Moid *absorbRelatedSubsets(A68 &a68, Moid *m);
// Absorb nested series and united modes recursively (a68_absorb_series_union_pack).
void absorbSeriesUnionPack(A68 &a68, Ref<Moid *> p);
// Make united mode, from mode that is a SERIES (..) (a68_make_united_mode).
Moid *makeUnitedMode(A68 &a68, Moid *m);
// Make SOID data structure (a68_make_soid).
void makeSoid(A68 &a68, Soid *s, Attribute sort, Moid *type, Attribute attribute);
// Whether mode is not well defined (a68_is_mode_isnt_well).
bool isModeIsntWell(A68 &a68, Moid *p);
// Add SOID data to free chain (a68_free_soid_list).
void freeSoidList(A68 &a68, Soid *root);
// Add SOID data structure to soid list (a68_add_to_soid_list).
//
// ga68 recurses down the list to its end; this walks there in a loop,
// which appends at the same place and takes the new element from the
// free chain at the same moment, but needs no stack frame and no
// Ref per element.
void addToSoidList(A68 &a68, Ref<Soid *> root, Node *where, Soid *soid);
// As addToSoidList(A68, Ref, Node, Soid), but the walk to the
// end of the list starts at from, an element of the list, or at
// its start if from is null. Returns the new element. A caller
// that appends many elements one after the other passes the element
// returned last, so that appending stays linear in the length of the
// list instead of quadratic (a68j; ga68 always walks from the start).
// The list, the place of the new element and the use of the free chain
// are the same as without from.
Soid *addToSoidList(A68 &a68, Ref<Soid *> root, Soid *from, Node *where, Soid *soid);
// Pack soids in moid, gather resulting moids from terminators in a clause
// (a68_pack_soids_in_moid).
Moid *packSoidsInMoid(A68 &a68, Soid *topSl, Attribute attribute);
// Whether P is compatible with Q (a68_is_equal_modes).
bool isEqualModes(A68 &a68, Moid *p, Moid *q, int deflex);
// Whether mode is deprefable, i.e. whether it can be either deferred or
// deprocedured (a68_is_deprefable).
bool isDeprefable(A68 &a68, Moid *p);
// Deref or deproc the mode P once (a68_depref_once).
Moid *deprefOnce(A68 &a68, Moid *p);
// Depref mode completely (a68_depref_completely).
Moid *deprefCompletely(A68 &a68, Moid *p);
// Deproc_completely (a68_deproc_completely).
Moid *deprocCompletely(A68 &a68, Moid *p);
// Depref rows (a68_depref_rows).
Moid *deprefRows(A68 &a68, Moid *p, Moid *q);
// Derow mode, strip FLEX and BOUNDS (a68_derow).
Moid *derow(A68 &a68, Moid *p);
// Whether rows type (a68_is_rows_type).
bool isRowsType(A68 &a68, Moid *p);
// Whether mode is PROC (REF FILE) VOID or FORMAT (a68_is_proc_ref_file_void_or_format).
bool isProcRefFileVoidOrFormat(A68 &a68, Moid *p);
// Whether mode can be transput (a68_is_transput_mode).
bool isTransputMode(A68 &a68, Moid *p, jchar rw);
// Whether mode is printable (a68_is_printable_mode).
bool isPrintableMode(A68 &a68, Moid *p);
// Whether mode is readable (a68_is_readable_mode).
bool isReadableMode(A68 &a68, Moid *p);
// Whether name struct (a68_is_name_struct).
bool isNameStruct(A68 &a68, Moid *p);
// Yield mode to unite to (a68_unites_to).
Moid *unitesTo(A68 &a68, Moid *m, Moid *u);
// Whether moid in pack (a68_is_moid_in_pack).
bool isMoidInPack(A68 &a68, Moid *u, Pack *v, int deflex);
// Whether a rows type in pack (a68_is_rows_in_pack).
bool isRowsInPack(A68 &a68, Pack *v);
// Whether P is a subset of Q (a68_is_subset).
bool isSubset(A68 &a68, Moid *p, Moid *q, int deflex);
// Whether P can be united to UNION Q (a68_is_unitable).
bool isUnitable(A68 &a68, Moid *p, Moid *q, int deflex);
// Whether all or some components of U can be firmly coerced to a component
// mode of V.. (a68_investigate_firm_relations).
void investigateFirmRelations(A68 &a68, Pack *u, Pack *v, bool *all, bool *some);
// Whether there is a soft path from P to Q (a68_is_softly_coercible).
bool isSoftlyCoercible(A68 &a68, Moid *p, Moid *q, int deflex);
// Whether there is a weak path from P to Q (a68_is_weakly_coercible).
bool isWeaklyCoercible(A68 &a68, Moid *p, Moid *q, int deflex);
// Whether there is a meek path from P to Q (a68_is_meekly_coercible).
bool isMeeklyCoercible(A68 &a68, Moid *p, Moid *q, int deflex);
// Whether there is a firm path from P to Q (a68_is_firmly_coercible).
bool isFirmlyCoercible(A68 &a68, Moid *p, Moid *q, int deflex);
// Whether firm (a68_is_firm).
bool isFirm(A68 &a68, Moid *p, Moid *q);
// Whether P widens to Q (a68_widens_to).
//
// This function returns:
//
// The destination mode Q if P, or
// Some other mode which is an intermediate step from P to Q, or
// NO_MOID if P cannot be widened to Q.
//
// This means that if P is known to widen to Q (a68_is_widenable (P,Q) return
// true) this function can be invoked repeatedly and it will eventually return
// Q.
Moid *widensTo(A68 &a68, Moid *p, Moid *q);
// Whether P widens to Q (a68_is_widenable).
bool isWidenable(A68 &a68, Moid *p, Moid *q);
// Whether P is a REF ROW (a68_is_ref_row).
bool isRefRow(A68 &a68, Moid *p);
// Whether strong name (a68_is_strong_name).
bool isStrongName(A68 &a68, Moid *p, Moid *q);
// Whether strong slice (a68_is_strong_slice).
bool isStrongSlice(A68 &a68, Moid *p, Moid *q);
// Whether strongly coercible (a68_is_strongly_coercible).
bool isStronglyCoercible(A68 &a68, Moid *p, Moid *q, int deflex);
// a68j: -fgenie, -fformats. Whether a value of mode P, which is not
// unitable to it, is an item of print, printf, read or readf of mode Q
// all the same (see straightensTo).
bool straightens(A68 &a68, Moid *p, Moid *q);
// a68j: -fgenie, -fformats. Whether a value of mode P can be straightened
// into values of the members of the union U, as Algol 68 Genie does with
// the items of print and printf: a member is itself, a structure is its
// fields in order, and a row is its elements in the order of their
// subscripts, each straightened in turn. A name of a structure or of a
// row is the names of its fields or elements in the same way, for the
// items of read and readf, whose members are names. The back end makes
// the parts (GenCoercions#uniting).
bool straightensTo(A68 &a68, Moid *p, Moid *u);
// a68j: the member REF T of the union U, or null.
Moid *nameMember(A68 &a68, Moid *t, Moid *u);
// Basic coercions (a68_basic_coercions).
bool basicCoercions(A68 &a68, Moid *p, Moid *q, Attribute c, int deflex);
// Whether coercible stowed (a68_is_coercible_stowed).
bool isCoercibleStowed(A68 &a68, Moid *p, Moid *q, Attribute c, int deflex);
// Whether coercible series (a68_is_coercible_series).
bool isCoercibleSeries(A68 &a68, Moid *p, Moid *q, Attribute c, int deflex);
// Whether P can be coerced to Q in a C context (a68_is_coercible).
//
// If P is a STOWED modes series (A, B, ...) and Q is a routine mode like `proc
// (X, Y, ...)' then this routine determines whether A can be coerced to X, B
// to Y, etc.
bool isCoercible(A68 &a68, Moid *p, Moid *q, Attribute c, int deflex);
// Whether coercible in context (a68_is_coercible_in_context).
bool isCoercibleInContext(A68 &a68, Soid *p, Soid *q, int deflex);
// Whether list Y is balanced (a68_is_balanced).
bool isBalanced(A68 &a68, Node *n, Soid *y, Attribute sort);
// A moid from M to which all other members can be coerced.
// If no fulcrum of the balance is found, return NO_MOID
// (a68_get_balanced_mode_or_no_mode).
Moid *getBalancedModeOrNoMode(A68 &a68, Moid *m, Attribute sort, bool returnDepreffed, int deflex);
// A moid from M to which all other members can be coerced.
// If no fulcrum of the balance is found, return M (a68_get_balanced_mode).
Moid *getBalancedMode(A68 &a68, Moid *m, Attribute sort, bool returnDepreffed, int deflex);
// Whether we can search a common mode from a clause or not (a68_clause_allows_balancing).
bool clauseAllowsBalancing(A68 &a68, Attribute att);
// A unique mode from Z (a68_determine_unique_mode).
Moid *determineUniqueMode(A68 &a68, Soid *z, int deflex);
// a68_is_c_mode with the C default argument LEVEL = 0.
bool isCMode(A68 &a68, Moid *m);
// Whether the given mode M is a valid mode for a C formal hole.  See
// metaproduction rule 561B in ga68.vw (a68_is_c_mode).
bool isCMode(A68 &a68, Moid *m, int level);
// a68j: whether M is a valid mode for a Java formal hole (-fnest-java):
// plain modes, STRING, rows of plain modes, names (passed as such, or a
// Java object, see docs/java-modules.md) and procedures of these.
bool isJavaMode(A68 &a68, Moid *m);
// Insert coercion A in the tree (a68_make_coercion).
void makeCoercion(A68 &a68, Node *l, Attribute a, Moid *m);
// Make ref rowing coercion (a68_make_ref_rowing_coercion).
void makeRefRowingCoercion(A68 &a68, Node *n, Moid *p, Moid *q);
// Make rowing coercion (a68_make_rowing_coercion).
void makeRowingCoercion(A68 &a68, Node *n, Moid *p, Moid *q);
// Make uniting coercion (a68_make_uniting_coercion).
void makeUnitingCoercion(A68 &a68, Node *n, Moid *q);
// Make depreffing coercion to coerce node N from mode P to mode Q in a strong
// context (a68_make_depreffing_coercion).
void makeDepreffingCoercion(A68 &a68, Node *n, Moid *p, Moid *q);
// Whether p is a nonproc mode (that is voided directly) (a68_is_nonproc).
bool isNonproc(A68 &a68, Moid *p);
// Voiden in an appropriate way (a68_make_void).
void makeVoid(A68 &a68, Node *p, Moid *q);
// Make strong coercion of node N from mode P to mode Q (a68_make_strong).
void makeStrong(A68 &a68, Node *n, Moid *p, Moid *q);

}  // namespace MoidsMisc

}  // namespace a68c
