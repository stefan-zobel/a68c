// C++ port of the parts of a68j's GenRows.java that the C back end uses:
// the bounds of declarers and the subscripts of slices.
//
// Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

// The bounds of one dimension of a declarer: the units of the lower bound
// (or null) and of the upper bound.
struct BoundPair {
  Node *lower;
  Node *upper;
  Node *operator[](int i) const { return i == 0 ? lower : upper; }
};

namespace GenRows {

// The pair of a row without bounds: a STRING, or a row of a mode whose
// declarer is not at hand.
extern BoundPair *const NO_BOUNDS;

// The bounds for a generator of mode M with the actual declarer DECLARER,
// one pair {lower or null, upper} for each pair that the description of the
// mode takes, in order: a STRING is empty and takes no bounds, and the
// bounds are those of collect_declarer_bounds. Null if there is no
// declarer or the pairs do not fit the mode.
//
// ga68 collects the bounds of FLEX [1 : n] CHAR but creates every STRING
// empty, so that the bounds go to the next row of a structure, and it
// collects the bounds of a declarer shared by several fields once
// (docs/ga68-bug-reports.md, entries 10 and 30). Here every row gets the
// bounds that its declarer says.
const List<BoundPair *> *declarerBounds(Gen *g, Node *declarer, Moid *m);
// Whether the SLICE P selects one element: it has only subscripts, as many
// as the row has dimensions.
bool isElementAccess(Gen *g, Node *p);
// The subscripts (UNIT) and trimmers (TRIMMER) of an indexer, in order.
void indexerItems(Node *p, const List<Node *> &out);
// Collect the subscripts of an indexer; false if it contains trimmers.
bool subscripts(Node *p, const List<Node *> &out);

}  // namespace GenRows

}  // namespace a68c
