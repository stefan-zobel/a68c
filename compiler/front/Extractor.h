// C++ port of a68j's Extractor.java, itself a port of ga68's
// a68-parser-extract.cc: extract tags from phrases.
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// Original implementation by J. Marcel van der Veer, adapted for GCC by
// Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include <climits>
#include <cstdio>

namespace a68c {

// This is part of the bottom-up parser. Here is a set of routines that gather
// definitions from phrases. This way we can apply tags before defining them.
// These routines do not look very elegant as they have to scan through all kind
// of symbols to find a pattern that they recognise.
namespace Extractor {

// Whether S is the language indication Java (-fnest-java): Java in SUPPER, JAVA in UPPER stropping.
bool isJavaLanguage(String s);
// Whether S is the language indication Runtime: RUNTIME in UPPER stropping.
// The formal holes of the bundled modules name functions of the runtime
// with it, whatever language the runtime is written in.
bool isRuntimeLanguage(String s);
// a68_elaborate_bold_tags: Fill in whether bold tag is operator, indicant,
// module indicant or language indicant.
void elaborateBoldTags(A68 &a68, Node *p);
// a68_extract_revelation: Extract the revelation associated with the
// module MODULE.
//
// The node Q is used for symbol table and diagnostic purposes
//
// Publicized modules are recursively extracted as well. This call may
// result in one or more errors.
//
// If FILENAME is not NULL then the module exports are looked in
// libFILENAME.so, FILENAME.o, etc. If it is NULL, the filename is derived
// from the module name.
//
// This function is visible externally because it is used to extract
// revelations of modules distributed as part of libga68, in
// a68-parser-prelude.cc
void extractRevelation(A68 &a68, Node *q, String module, String filename, Tag *tag);
// Overload for the C default argument tag = NO_TAG.
void extractRevelation(A68 &a68, Table *t, Line *l, String module, String filename);
// Overload for the C default argument tag = NO_TAG.
void extractRevelation(A68 &a68, Node *q, String module, String filename);
// a68_extract_revelation: This version of a68_extract_revelation gets a
// symbol table and line info rather than a node. It is used to extract
// revelations from standard modules distributed in the run-time library.
// See a68-parser-prelude.cc
void extractRevelation(A68 &a68, Table *t, Line *l, String module, String filename, Tag *tag);
// a68_extract_indicants: Search [MODE|MODULE] A = .., B = .. and ACCESS A,
// B, .. and store indicants.
void extractIndicants(A68 &a68, Node *p);
// a68_extract_priorities: Search PRIO X = .., Y = .. and store priorities.
void extractPriorities(A68 &a68, Node *p);
// a68_extract_operators: Search OP [( .. ) ..] X = .., Y = .. and store operators.
void extractOperators(A68 &a68, Node *p);
// a68_extract_labels: Search and store labels.
void extractLabels(A68 &a68, Node *p, Attribute expect);
// a68_extract_declarations: Schedule gathering of definitions in a phrase.
void extractDeclarations(A68 &a68, Node *p);

}  // namespace Extractor

}  // namespace a68c
