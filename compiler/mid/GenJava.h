// a68j JVM backend: formal holes naming Java methods and fields (-fnest-java).
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "front/Diagnostics.h"
#include "front/Types.h"
#include "mid/Gen.h"
#include "mid/JType.h"

namespace a68c {

// nest Java "pkg.Class.member" (an a68j extension, -fnest-java; see
// docs/java-modules.md). The mode of the formal hole, given by its context,
// says what is meant:
//
//
// - a procedure mode: the public static method member of the class
//     whose parameters and result fit the mode. The value is a closure over
//     a bridge method (Frame, Object[]) -> Object that converts the
//     arguments, calls the method with invokestatic and converts the result;
// - another mode: the value of the public static field member.
//
//
// nest Java "pkg.Class::member" and "pkg.Class::new" are
// read as method references in Java (procedure modes only): a public static
// method, a public instance method whose object is the first parameter, or a
// public constructor (Target). If no method fits, a public field
// member: read by a procedure with the object as parameter (none for
// a static field), or written by one with the object and the new value
// (findField). An object of a class that does not extend
// Ref is an JavaHandle in Algol 68.
//
// A method or constructor may be followed by the types of its parameters
// as Java declares them, "pkg.Class::member(java.io.Reader, int)":
// only the overloads with these parameters are looked at (select).
// That names one of several overloads that fit the mode equally well.
//
// The class is looked up when the program is compiled (loader), so
// a wrong name or a mismatch of the modes is a compile-time error.
//
// Algol 68 and Java values: INT int (also long, double), LONG INT long,
// REAL float (also double), LONG REAL double, BOOL boolean, CHAR int (code
// point) or char, BITS int, STRING String, one-dimensional rows of INT,
// LONG INT, REAL, LONG REAL, BOOL and STRING arrays (copied), any row also
// Row (as it is, not copied), and names
// (REF modes) a subclass of Ref: either the name itself (an output
// parameter, an IntCell for REF INT ...) or a Java object
// (JavaObject).
namespace GenJava {

// The text of the string denotation of the formal hole P.
String text(Node *p);

}  // namespace GenJava

}  // namespace a68c
