#!/usr/bin/env python3
"""Write random valid Algol 68 programs, for differential tests of compilers.

The programs mix modes, declarations, clauses, formulas and coercions at
random, but every phrase has the mode that its context needs.  So a compiler
must accept them, and the output must be the same with every back end:

- Values stay in known bounds, subscripts are in range and loops and
  recursions end, so that there is no runtime error.
- Procedures and expressions have no side effects on variables of outer
  ranges, so that the order of elaboration, which the language leaves open,
  makes no difference.
- Real values are mostly multiples of powers of two, and are printed with
  few digits.

Usage: generate_programs.py SEED COUNT OUTDIR [SIZE [ROUNDS]]

writes OUTDIR/genSEED-NNNN.a68.  SIZE is the number of statements of the main
program (default 25).  ROUNDS is how often a program does everything (default
1); only the last round is printed.  Many rounds make work for the garbage
collector.  The same arguments always give the same programs.
"""

import os
import random
import sys

INT, REAL, BOOL, CHAR, STRING = "int", "real", "bool", "char", "string"
BITS, LONG, COMPL = "bits", "long int", "compl"
SIMPLE = [INT, REAL, BOOL, CHAR, STRING]

# Priorities: the operators have those of the standard prelude.
OR, AND, EQ, LT, ADD, MUL, MONADIC, PRIMARY = 2, 3, 4, 5, 6, 7, 10, 12

LIMIT = 9999        # the largest absolute value in an int or real variable
MAXCOST = 30000     # the largest number of steps of one statement, roughly


class Row:
    """The mode of a row of ELEM with the lower bound 1; SIZE is None if it is
    only known that the row is not empty."""

    def __init__(self, elem, size=None):
        self.elem, self.size = elem, size


class Matrix:
    def __init__(self, rows, cols):
        self.rows, self.cols = rows, cols


class Struct:
    def __init__(self, name, fields):
        self.name, self.fields = name, fields


class Union:
    def __init__(self, name, members):
        self.name, self.members = name, members


class Proc:
    def __init__(self, params, result):
        self.params, self.result = params, result


def same(a, b):
    """Whether a value of mode A can be used for the mode B without widening."""
    if isinstance(a, Row) and isinstance(b, Row):
        return same(a.elem, b.elem) and (b.size is None or a.size == b.size)
    if isinstance(a, Proc) and isinstance(b, Proc):
        return (len(a.params) == len(b.params) and same(a.result, b.result)
                and all(same(x, y) for x, y in zip(a.params, b.params)))
    return a is b or (isinstance(a, str) and a == b)


def mode(m):
    """The declarer of the mode M."""
    if isinstance(m, str):
        return m
    if isinstance(m, Row):
        return "[] " + mode(m.elem)
    if isinstance(m, Matrix):
        return "[,] int"
    if isinstance(m, Proc):
        params = " (" + ", ".join(mode(p) for p in m.params) + ")" if m.params else ""
        return "proc" + params + " " + mode(m.result)
    return m.name


class Item:
    """A declared identifier."""

    def __init__(self, name, mode, variable=False, cost=1):
        self.name, self.mode, self.variable, self.cost = name, mode, variable, cost


class Text:
    """An expression: the source, its priority and a bound of its value (for
    numbers the absolute value, for strings the length)."""

    def __init__(self, s, prio=PRIMARY, bound=0):
        self.s, self.prio, self.bound = s, prio, bound

    def at(self, prio):
        """The source as an operand that needs the priority PRIO."""
        return self.s if self.prio >= prio else "(" + self.s + ")"


class Generator:
    def __init__(self, seed, size, rounds):
        self.r = random.Random(seed)
        self.size, self.rounds = size, rounds
        self.count = 0
        self.scope = []       # the identifiers that can be used here
        self.own = 0          # those from this index on can be assigned to
        self.structs, self.unions, self.operators = [], [], []
        self.cost, self.mult = 0, 1

    # -- helpers

    def name(self, prefix):
        self.count += 1
        return f"{prefix}{self.count}"

    def chance(self, p):
        return self.r.random() < p

    def pick(self, choices):
        """Call one of the functions in CHOICES, a list of (weight, function)."""
        return self.r.choices([f for _, f in choices], [w for w, _ in choices])[0]()

    def spend(self, n=1):
        self.cost += n * self.mult

    def find(self, test):
        return [x for x in self.scope if test(x)]

    def some_mode(self):
        """A mode for a variable, a constant or a parameter."""
        k = self.r.random()
        if k < 0.55:
            return self.r.choice(SIMPLE + [INT, INT])
        if k < 0.63:
            return self.r.choice([BITS, LONG, COMPL])
        if k < 0.80:
            return Row(self.r.choice(SIMPLE + ([self.r.choice(self.structs)] if self.structs else [])),
                       self.r.randint(1, 4))
        if k < 0.92 and self.structs:
            return self.r.choice(self.structs)
        if self.unions:
            return self.r.choice(self.unions)
        return INT

    # -- expressions: every function yields a Text of exactly the mode, except
    #    that STRONG allows a source that is coerced to it

    def expr(self, m, depth, strong=False):
        self.spend()
        if depth > 0 and self.chance(0.25):
            t = self.clause(m, depth - 1, strong)
            if t:
                return t
        if depth > 0 and self.chance(0.12):
            t = self.call(m, depth - 1)
            if t:
                return t
        if depth > 0 and self.chance(0.1):
            t = self.part(m, depth - 1)
            if t:
                return t
        if strong:
            if m == REAL and self.chance(0.25):
                return self.expr(INT, depth, True)
            if isinstance(m, Row) and m.size == 1 and m.elem != STRING and self.chance(0.3):
                # Rowing of one element.
                return self.expr(m.elem, depth)
            if isinstance(m, Union) and self.chance(0.8):
                return self.expr(self.r.choice(m.members), depth)
        if isinstance(m, Row):
            return self.row(m, depth, strong)
        if isinstance(m, Struct):
            return self.struct(m, depth, strong)
        if isinstance(m, Union):
            return self.variable(m) or Text(f"{m.name} ({self.expr(self.r.choice(m.members), depth).s})")
        if isinstance(m, Proc):
            return self.routine(m, depth, strong)
        return {INT: self.int, REAL: self.real, BOOL: self.bool, CHAR: self.char, STRING: self.string,
                BITS: self.bits, LONG: self.long, COMPL: self.compl}[m](depth)

    def variable(self, m):
        """An identifier of the mode M, or None."""
        found = self.find(lambda x: same(x.mode, m))
        if not found:
            return None
        x = self.r.choice(found[-8:])
        return Text(x.name, PRIMARY, {STRING: 24}.get(m, LIMIT) if isinstance(m, str) else 0)

    def leaf(self, m, literal):
        return (self.chance(0.65) and self.variable(m)) or literal()

    def small(self, t, limit=LIMIT):
        """The int T, reduced if it can be larger than LIMIT."""
        if t.bound <= limit:
            return t
        m = self.r.choice([7, 97, 997, 1009]) if limit >= 1009 else limit
        return Text(f"{t.at(MUL)} {self.r.choice(['%*', 'MOD'])} {m}", MUL, m)

    def int(self, depth):
        if depth <= 0:
            return self.leaf(INT, lambda: (lambda n: Text(str(n), PRIMARY, n))(self.r.randint(0, 99)))

        def add():
            a, b = self.small(self.int(depth - 1), 10**6), self.small(self.int(depth - 1), 10**6)
            return Text(f"{a.at(ADD)} {self.r.choice('+-')} {b.at(ADD + 1)}", ADD, a.bound + b.bound)

        def multiply():
            a, b = self.small(self.int(depth - 1)), self.small(self.int(depth - 1))
            return Text(f"{a.at(MUL)} * {b.at(MUL + 1)}", MUL, a.bound * b.bound)

        def divide():
            a, n = self.int(depth - 1), self.r.randint(2, 20)
            if self.chance(0.5):
                return Text(f"{a.at(MUL)} {self.r.choice(['%', 'OVER'])} {n}", MUL, a.bound)
            return Text(f"{a.at(MUL)} {self.r.choice(['%*', 'MOD'])} {n}", MUL, n)

        def monadic():
            a = self.int(depth - 1)
            return Text(f"{self.r.choice(['-', 'ABS', '+'])} {a.at(MONADIC)}", MONADIC, a.bound)

        def convert():
            k = self.r.randrange(6)
            if k == 0:
                return Text(f"ABS {self.char(depth - 1).at(MONADIC)}", MONADIC, 255)
            if k == 1:
                return Text(f"ABS {self.bool(depth - 1).at(MONADIC)}", MONADIC, 1)
            if k == 2:
                a = self.real(depth - 1)
                return Text(f"{self.r.choice(['ENTIER', 'ROUND'])} {a.at(MONADIC)}", MONADIC, a.bound + 1)
            if k == 3:
                return Text(f"SIGN {self.expr(self.r.choice([INT, REAL]), depth - 1).at(MONADIC)}", MONADIC, 1)
            if k == 4:
                return Text(f"ABS ({self.bits(depth - 1).at(AND)} AND 16r3ff)", MONADIC, 1023)
            a = self.long(depth - 1)
            return Text(f"SHORTEN ({a.at(MUL)} %* long 1009)", MONADIC, 1009)

        def bound():
            rows = self.find(lambda x: isinstance(x.mode, Row) or x.mode == STRING)
            if not rows:
                return add()
            return Text(f"{self.r.choice(['UPB', 'ELEMS', 'LWB'])} {self.r.choice(rows).name}", MONADIC, 24)

        return self.pick([(4, add), (3, multiply), (2, divide), (1, monadic), (2, convert), (1, bound),
                          (1, lambda: self.int(0))])

    def real(self, depth):
        def literal():
            n = self.r.randint(0, 399)
            return Text(f"{n // 4}.{n % 4 * 25:02d}", PRIMARY, n / 4)

        if depth <= 0:
            return self.leaf(REAL, literal)

        def operand(limit):
            a = self.expr(REAL, depth - 1) if self.chance(0.7) else self.int(depth - 1)
            return self.smallreal(a, limit)

        def add():
            a, b = operand(10**6), self.smallreal(self.real(depth - 1), 10**6)
            if self.chance(0.5):
                a, b = b, a
            return Text(f"{a.at(ADD)} {self.r.choice('+-')} {b.at(ADD + 1)}", ADD, a.bound + b.bound)

        def multiply():
            a, b = operand(LIMIT), self.smallreal(self.real(depth - 1), LIMIT)
            return Text(f"{a.at(MUL)} * {b.at(MUL + 1)}", MUL, a.bound * b.bound)

        def divide():
            a = operand(10**6)
            return Text(f"{a.at(MUL)} / {self.r.choice(['2', '4', '8.0', '0.5'])}", MUL, a.bound * 2)

        def monadic():
            a = self.real(depth - 1)
            return Text(f"{self.r.choice(['-', 'ABS'])} {a.at(MONADIC)}", MONADIC, a.bound)

        def component():
            z = self.expr(COMPL, depth - 1)
            return self.smallreal(Text(f"{self.r.choice(['re', 'im'])}'{z.at(PRIMARY)}", MONADIC + 1, 10**9), LIMIT)

        def cast():
            return Text(f"real ({self.small(self.int(depth - 1), 10**6).s})", PRIMARY, 10**6)

        return self.pick([(4, add), (3, multiply), (1, divide), (1, monadic), (1, component), (1, cast),
                          (1, lambda: self.real(0))])

    def smallreal(self, t, limit=LIMIT):
        """The number T, reduced to a multiple of a quarter if it can be larger than LIMIT."""
        if t.bound <= limit:
            return t
        return Text(f"cut_real ({t.s})", PRIMARY, 1000)

    def bool(self, depth):
        if depth <= 0:
            return self.leaf(BOOL, lambda: Text(self.r.choice(["true", "false"])))

        def compare():
            m = self.r.choice([INT, INT, REAL, CHAR, STRING, LONG])
            a, b = self.expr(m, depth - 1), self.expr(m, depth - 1)
            if m == REAL and self.chance(0.3):
                a = self.int(depth - 1)
            op = self.r.choice(["=", "/=", "<", "<=", ">", ">=", "EQ", "NE", "LT", "GE"])
            p = EQ if op in ("=", "/=", "EQ", "NE") else LT
            return Text(f"{a.at(p)} {op} {b.at(p + 1)}", p)

        def logic():
            op, p = self.r.choice([("AND", AND), ("OR", OR), ("XOR", ADD - 3)])
            return Text(f"({self.bool(depth - 1).at(PRIMARY)} {op} {self.bool(depth - 1).at(PRIMARY)})")

        def lazy():
            return Text(f"({self.bool(depth - 1).at(MONADIC)} {self.r.choice(['andth', 'orel'])} "
                        f"{self.bool(depth - 1).at(MONADIC)})")

        def negate():
            return Text(f"NOT {self.bool(depth - 1).at(MONADIC)}", MONADIC)

        def odd():
            return Text(f"ODD {self.int(depth - 1).at(MONADIC)}", MONADIC)

        def element():
            return Text(f"{self.r.randint(1, 32)} ELEM {self.bits(depth - 1).at(MUL + 1)}", MUL)

        return self.pick([(5, compare), (2, logic), (1, lazy), (2, negate), (1, odd), (1, element)])

    def char(self, depth):
        if depth <= 0 or self.chance(0.5):
            return self.leaf(CHAR, lambda: Text('"' + self.r.choice("abcxyzABC019 +") + '"'))
        return Text(f'REPR (ABS "a" + {self.small(self.int(depth - 1), 26).at(MUL)})'
                    if self.chance(0.7) else f"REPR (ABS {self.char(depth - 1).at(MONADIC)})", MONADIC)

    def string(self, depth):
        def literal():
            # A string denotation of one symbol is a char.
            n = self.r.choice([0, 2, 3, 4, 5])
            return Text('"' + "".join(self.r.choice("abcdefgh XYZ123") for _ in range(n)) + '"', PRIMARY, n)

        if depth <= 0:
            return self.leaf(STRING, literal)

        def join():
            a, b = self.cut(self.string(depth - 1)), self.cut(self.string(depth - 1))
            if self.chance(0.3):
                b = Text(*(lambda c: (c.s, c.prio, 1))(self.char(depth - 1)))
            return Text(f"{a.at(ADD)} + {b.at(ADD + 1)}", ADD, a.bound + b.bound)

        def repeat():
            a, n = self.cut(self.string(depth - 1)), self.r.randint(0, 3)
            return Text(f"{a.at(MUL)} * {n}", MUL, a.bound * n)

        def part():
            a = self.cut(self.string(depth - 1))
            n, i = self.r.randint(2, 6), self.r.randint(1, 2)
            fill = "".join(self.r.choice("pqrs") for _ in range(n))
            return Text(f'("{fill}" + {a.at(ADD + 1)})[{i}:{self.r.randint(i, n)}]', PRIMARY, n)

        def convert():
            if self.chance(0.5):
                return Text(f"whole ({self.small(self.int(depth - 1)).s}, 0)", PRIMARY, 6)
            return Text(f"fixed ({self.smallreal(self.real(depth - 1)).s}, 0, 2)", PRIMARY, 9)

        return self.pick([(4, join), (1, repeat), (2, part), (2, convert), (1, lambda: self.string(0)),
                          (1, lambda: Text(f"string ({self.char(depth - 1).s})", PRIMARY, 1))])

    def cut(self, t, limit=24):
        return t if t.bound <= limit else Text(f"cut_string ({t.s})", PRIMARY, 24)

    def bits(self, depth):
        if depth <= 0:
            return self.leaf(BITS, lambda: Text(self.r.choice([f"2r{self.r.randrange(256):b}",
                                                               f"16r{self.r.randrange(65536):x}"])))
        k = self.r.randrange(5)
        if k == 0:
            return Text(f"NOT {self.bits(depth - 1).at(MONADIC)}", MONADIC)
        if k == 1:
            return Text(f"({self.bits(depth - 1).at(MUL + 2)} {self.r.choice(['SHL', 'SHR'])} "
                        f"{self.r.randint(0, 9)})")
        if k == 2:
            return Text(f"BIN {self.small(Text('ABS ' + self.int(depth - 1).at(MONADIC), MONADIC, 10**18)).at(PRIMARY)}",
                        MONADIC)
        return Text(f"({self.bits(depth - 1).at(PRIMARY)} {self.r.choice(['AND', 'OR', 'XOR'])} "
                    f"{self.bits(depth - 1).at(PRIMARY)})")

    def long(self, depth):
        if depth <= 0:
            return self.leaf(LONG, lambda: Text(f"long {self.r.randint(0, 999)}", PRIMARY, 999))

        def small(t, limit):
            return t if t.bound <= limit else Text(f"{t.at(MUL)} %* long 10007", MUL, 10007)

        k = self.r.randrange(4)
        if k == 0:
            a = self.small(self.int(depth - 1), 10**6)
            return Text(f"LENG {a.at(MONADIC)}", MONADIC, a.bound)
        a, b = small(self.long(depth - 1), 10**8), small(self.long(depth - 1), 10**8)
        if k == 1:
            return Text(f"{a.at(MUL)} * {b.at(MUL + 1)}", MUL, a.bound * b.bound)
        return Text(f"{a.at(ADD)} {self.r.choice('+-')} {b.at(ADD + 1)}", ADD, a.bound + b.bound)

    def compl(self, depth):
        if depth > 0 and self.chance(0.4):
            a, b = self.compl(depth - 1), self.compl(depth - 1)
            return Text(f"cut_compl ({a.at(MUL)} {self.r.choice(['+', '-', '*'])} {b.at(MUL + 1)})")
        t = self.variable(COMPL) if self.chance(0.5) else None
        if t:
            return t
        a, b = (self.smallreal(self.expr(self.r.choice([INT, REAL]), depth - 1)) for _ in range(2))
        return Text(f"({a.at(PRIMARY)} I {b.at(PRIMARY)})") if self.chance(0.5) else Text(f"compl ({a.s}, {b.s})")

    def row(self, m, depth, strong):
        # A row or a column of a matrix.
        parts = []
        for x in self.find(lambda x: isinstance(x.mode, Matrix)) if m.elem == INT else []:
            if m.size in (None, x.mode.cols):
                parts.append((x.name, x.mode.rows, "[{}, ]"))
            if m.size in (None, x.mode.rows):
                parts.append((x.name, x.mode.cols, "[, {}]"))
        if parts and self.chance(0.6):
            name, n, form = self.r.choice(parts)
            return Text(name + form.format(self.subscript(n, depth - 1)))
        t = self.variable(m) if self.chance(0.4) else None
        if t:
            return t
        longer = self.find(lambda x: isinstance(x.mode, Row) and same(x.mode.elem, m.elem) and x.mode.size
                           and m.size and x.mode.size > m.size)
        if longer and self.chance(0.5):
            x = self.r.choice(longer)
            i = self.r.randint(1, x.mode.size - m.size + 1)
            return Text(f"{x.name}[{i}:{i + m.size - 1}]")
        n = m.size or self.r.randint(1, 4)
        if n == 1:
            s = self.stored(m.elem, depth - 1, False).s
            return Text(f"[] {mode(m.elem)} ({s})") if m.elem != STRING else Text(
                f"([1:1] string {(x := self.name('t'))}; {x}[1] := {s}; {x})")
        s = "(" + ", ".join(self.stored(m.elem, depth - 1, True).s for _ in range(n)) + ")"
        return Text(s if strong else f"[] {mode(m.elem)} {s}")

    def struct(self, m, depth, strong):
        t = self.variable(m) if self.chance(0.4) else None
        if t:
            return t
        ops = [o for o in self.operators if o.mode is m]
        if ops and depth > 0 and self.chance(0.4):
            o = self.r.choice(ops)
            if (o.cost + 1) * self.mult + self.cost < MAXCOST:
                self.spend(o.cost)
                a, b = self.struct(m, depth - 1, False), self.struct(m, depth - 1, False)
                return Text(f"({a.at(PRIMARY)} {o.name} {b.at(PRIMARY)})")
        s = "(" + ", ".join(self.stored(f, depth - 1, True).s for _, f in m.fields) + ")"
        return Text(s if strong else f"{m.name} {s}")

    def routine(self, m, depth, strong):
        """A procedure of the mode M: an identifier or a routine text."""
        t = self.variable(m) if self.chance(0.6) else None
        if t:
            return t
        return Text(self.routine_text(m, min(depth, 2))[0], 0)

    def subscript(self, n, depth):
        """A subscript from 1 to N, a number or the text of a number."""
        if n == 1 or self.chance(0.4):
            return str(self.r.randint(1, n)) if isinstance(n, int) else f"UPB {n}"
        i = self.int(max(depth, 0))
        bound = str(n) if isinstance(n, int) else f"ELEMS {n}"
        return f"{i.at(MUL)} %* {bound} + 1"

    def stored(self, m, depth, strong):
        """An expression whose value a variable or a field can hold."""
        t = self.expr(m, depth, strong)
        if m == INT:
            return self.small(t)
        if m == REAL:
            return self.smallreal(t)
        if m == STRING:
            return self.cut(t)
        if m == LONG and t.bound > LIMIT:
            return Text(f"{t.at(MUL)} %* long 9973", MUL, 9973)
        return t

    # -- parts of other values, calls and clauses, for every mode

    def part(self, m, depth):
        """An element of a row or a field of a structure."""
        found = []
        for x in self.scope:
            if isinstance(x.mode, Row) and same(x.mode.elem, m):
                found.append(lambda x=x: f"{x.name}[{self.subscript(x.mode.size or x.name, depth)}]")
            elif isinstance(x.mode, Matrix) and m == INT:
                found.append(lambda x=x: f"{x.name}[{self.subscript(x.mode.rows, depth)}, "
                                         f"{self.subscript(x.mode.cols, depth)}]")
            elif isinstance(x.mode, Struct):
                found += [lambda x=x, f=f: f"({f}'{x.name})" for f, fm in x.mode.fields if same(fm, m)]
            elif isinstance(x.mode, Row) and isinstance(x.mode.elem, Struct):
                found += [lambda x=x, f=f: f"({f}'{x.name}[{self.subscript(x.mode.size or x.name, depth)}])"
                          for f, fm in x.mode.elem.fields if same(fm, m)]
        return Text(self.r.choice(found)(), PRIMARY, 24 if m == STRING else LIMIT) if found else None

    def call(self, m, depth):
        procs = self.find(lambda x: isinstance(x.mode, Proc) and same(x.mode.result, m)
                          and self.cost + (x.cost + 1) * self.mult < MAXCOST)
        if not procs:
            return None
        p = self.r.choice(procs)
        self.spend(p.cost)
        args = [self.stored(a, depth, True).s for a in p.mode.params]
        return Text(p.name + (f" ({', '.join(args)})" if args else ""), PRIMARY, 24 if m == STRING else LIMIT)

    def scoped(self, f):
        """Call F in a new range: what it declares can be assigned to there, and
        is forgotten afterwards."""
        n, own = len(self.scope), self.own
        self.own = max(self.own, n) if self.inner else own
        try:
            return f()
        finally:
            del self.scope[n:]
            self.own = own

    inner = True  # within an expression: no assignments to outer variables

    def clause(self, m, depth, strong):
        """An enclosed clause that yields M."""
        bounds = []
        known = isinstance(m, str) or not isinstance(m, Proc)
        if not known:
            return None

        def yielded():
            t = self.stored(m, depth, strong) if m in (INT, REAL, STRING, LONG) else self.expr(m, depth, strong)
            bounds.append(t.bound)
            return t.s

        def unit():
            if self.chance(0.25):
                return self.scoped(lambda: self.locals(depth) + yielded())
            return yielded()

        def choice():
            c = self.bool(depth).s
            if self.chance(0.3):
                return f"({c} | {unit()} | {unit()})"
            middle = f" elif {self.bool(depth).s} then {unit()}" if self.chance(0.3) else ""
            return f"if {c} then {unit()}{middle} else {unit()} fi"

        def case():
            i, n = self.small(self.int(depth)).s, self.r.randint(2, 4)
            parts = ", ".join(yielded() for _ in range(n))
            return (f"({i} | {parts} | {unit()})" if self.chance(0.3) else
                    f"case {i} in {parts} out {unit()} esac")

        def closed():
            return self.scoped(lambda: f"begin {self.locals(depth)}{yielded()} end" if self.chance(0.4)
                               else f"({self.locals(depth)}{yielded()})")

        def jump():
            label = self.name("l")
            # No declaration can follow a label.
            return f"(if {self.bool(depth).s} then goto {label} fi; {unit()} exit {label}: {yielded()})"

        def conformity():
            us = self.find(lambda x: isinstance(x.mode, Union))
            if not us:
                return closed()
            u = self.r.choice(us)
            members = self.r.sample(u.mode.members, self.r.randint(1, len(u.mode.members)))
            parts = []
            for member in members:
                x = self.name("u")

                def branch():
                    self.scope.append(Item(x, member))
                    return yielded()
                parts.append(f"({mode(member)} {x}): {self.scoped(branch)}"
                             if self.chance(0.8) else f"({mode(member)}): {yielded()}")
            return f"case {u.name} in {', '.join(parts)} out {yielded()} esac"

        def loop():
            return self.scoped(lambda: self.accumulate(m, depth))

        choices = [(4, choice), (2, case), (3, closed), (1, jump), (2, conformity)]
        if m in (INT, REAL, STRING, BOOL) and self.mult < 60:
            choices.append((2, loop))
        s = self.pick(choices)
        bound = max(bounds) if bounds else 0
        return Text(s, PRIMARY, max(bound, 24 if m == STRING else LIMIT))

    def accumulate(self, m, depth):
        """A loop that computes a value in a variable."""
        v, i, n = self.name("v"), self.name("i"), self.r.randint(1, 5)
        start = self.stored(m, 0, True).s
        self.scope += [Item(v, m, True)]
        n0, mult = len(self.scope), self.mult
        self.mult *= n
        if self.chance(0.7):
            self.scope.append(Item(i, INT))
            a, step = self.r.randint(-3, 5), self.r.choice([1, 1, 2, -1, -3])
            head = f"for {i} from {a}" + (f" by {step}" if step != 1 else "") + f" to {a + (n - 1) * step}"
            if self.chance(0.3):
                head += f" while {self.bool(min(depth, 1)).s}"
            body = f"{v} := {self.stored(m, depth, True).s}"
            if self.chance(0.3):
                body += f"; {v} := {self.stored(m, 1, True).s}"
            s = f"({mode(m)} {v} := {start}; {head} do {body} od; {v})"
        else:
            body = f"{v} := {self.stored(m, depth, True).s}"
            s = f"({mode(m)} {v} := {start}; int {i} := 0; while {i} < {n} do {i} +:= 1; {body} od; {v})"
        self.mult = mult
        del self.scope[n0:]
        return s

    # -- declarations

    def locals(self, depth):
        """Some declarations and assignments in front of the unit of a clause."""
        s, inner, self.inner = "", self.inner, True
        for _ in range(self.r.randint(0, 2)):
            s += self.declaration(min(depth, 2)) + "; "
            if self.chance(0.4):
                a = self.assignment(min(depth, 2))
                s += a + "; " if a else ""
        self.inner = inner
        return s

    def declaration(self, depth):
        m = self.some_mode()
        if self.chance(0.12):
            m = Matrix(self.r.randint(1, 3), self.r.randint(2, 3))
        x, variable = self.name("v"), self.chance(0.55)
        if isinstance(m, Matrix):
            rows = [", ".join(self.stored(INT, depth - 1, True).s for _ in range(m.cols)) for _ in range(m.rows)]
            if m.rows == 1:
                s = f"[1:1, 1:{m.cols}] int {x}; {x}[1, ] := ({rows[0]})"
                variable = True
            else:
                display = "(" + ", ".join(f"({r})" for r in rows) + ")"
                s = (f"[1:{m.rows}, 1:{m.cols}] int {x} := {display}" if variable else f"[,] int {x} = {display}")
        elif isinstance(m, Row) and variable:
            s = f"[1:{m.size}] {mode(m.elem)} {x} := {self.stored(m, depth, True).s}"
        else:
            s = f"{mode(m)} {x} {':=' if variable else '='} {self.stored(m, depth, True).s}"
            if variable and self.chance(0.15):
                s = f"ref {mode(m)} {x} = {self.r.choice(['loc', 'heap'])} {s.replace(' ' + x, '', 1)}"
        self.scope.append(Item(x, m, variable))
        return s

    def routine_text(self, m, depth, rec=None):
        """A routine text of the mode M and its cost.  REC is the name of the
        procedure if it may call itself: the first parameter counts down."""
        names = [self.name("p") for _ in m.params]
        cost, mult, inner = self.cost, self.mult, self.inner
        self.cost, self.mult, self.inner = 0, 1, True

        def body():
            self.scope += [Item(x, p if not isinstance(p, Row) else Row(p.elem)) for x, p in zip(names, m.params)]
            if rec:
                self.mult = 5
                stop = self.stored(m.result, 1, True).s
                args = [f"{names[0]} - 1"] + [self.stored(p, 1, True).s for p in m.params[1:]]
                x = self.name("v")
                call = f"{mode(m.result)} {x} = {rec} ({', '.join(args)}); "
                self.scope.append(Item(x, m.result))
                return f"if {names[0]} <= 0 then {stop} else {call}{self.stored(m.result, depth, True).s} fi"
            if self.chance(0.5):
                s = self.locals(depth) + self.stored(m.result, depth, True).s
                return f"begin {s} end" if self.chance(0.5) else f"({s})"
            return self.stored(m.result, depth, True).s

        s = self.scoped(body)
        result, self.cost, self.mult, self.inner = self.cost, cost, mult, inner
        params = f"({', '.join(mode(p) + ' ' + x for p, x in zip(m.params, names))}) " if names else ""
        return f"{params}{mode(m.result)}: {s}", result

    def procedure(self):
        result = self.some_mode()
        if isinstance(result, Row):
            result = Row(result.elem)
        params = [self.some_mode() for _ in range(self.r.randint(0, 3))]
        params = [Row(p.elem) if isinstance(p, Row) else p for p in params]
        if self.chance(0.2):
            params.append(Proc([self.r.choice(SIMPLE)], self.r.choice(SIMPLE)))
        rec = self.chance(0.25)
        if rec:
            params.insert(0, INT)
        m, x = Proc(params, result), self.name("f")
        text, cost = self.routine_text(m, 2, x if rec else None)
        cost += 30 if params and isinstance(params[-1], Proc) else 0
        if rec:
            # Callers go through a procedure that limits the depth.
            names = [self.name("p") for _ in params]
            head = ", ".join(f"{mode(p)} {n}" for p, n in zip(params, names))
            y = self.name("f")
            s = (f"proc {x} = {text};\nproc {y} = ({head}) {mode(result)}: "
                 f"{x} ({', '.join([names[0] + ' %* 5'] + names[1:])})")
            self.scope.append(Item(y, m, cost=cost))
            return s
        self.scope.append(Item(x, m, cost=cost))
        if self.chance(0.2) and params:
            return f"{mode(m)} {x} = {text}"
        return f"proc {x} = {text}"

    def operator(self):
        m = self.r.choice(self.structs)
        name = self.r.choice(["+", "*", "-", "MIN", "OVER", "<>", "MIX"])
        if any(o.name == name and o.mode is m for o in self.operators):
            return None
        text, cost = self.routine_text(Proc([m, m], m), 2)
        prio = f"prio {name} = 6; " if name in ("<>", "MIN", "MIX") and not any(
            o.name == name for o in self.operators) else ""
        self.operators.append(Item(name, m, cost=cost))
        return f"{prio}op {name} = {text}"

    # -- statements

    def assignment(self, depth):
        """An assignment to a variable that may be changed here, or None."""
        found = [x for x in self.scope[self.own:] if x.variable]
        if not found:
            return None
        x = self.r.choice(found)
        m = x.mode
        if isinstance(m, Matrix):
            return (f"{x.name}[{self.subscript(m.rows, 1)}, {self.subscript(m.cols, 1)}] := "
                    f"{self.stored(INT, depth, True).s}")
        if isinstance(m, Row) and self.chance(0.6):
            return f"{x.name}[{self.subscript(m.size, 1)}] := {self.stored(m.elem, depth, True).s}"
        if isinstance(m, Struct) and self.chance(0.6):
            f, fm = self.r.choice(m.fields)
            return f"{f}'{x.name} := {self.stored(fm, depth, True).s}"
        if m == INT and self.chance(0.3):
            op = self.r.choice(["+:=", "-:=", "*:=", "PLUSAB"])
            return f"{x.name} {op} {self.small(self.int(depth)).at(MUL)}; {x.name} %*:= {self.r.choice([97, 997])}"
        if m == STRING and self.chance(0.3):
            return f"{x.name} +:= {self.stored(STRING, depth, False).at(MUL)}; {x.name} := cut_string ({x.name})"
        return f"{x.name} := {self.stored(m, depth, True).s}"

    def show(self, m, s, depth=0):
        """Statements that print the value S, a primary, of the mode M."""
        if isinstance(m, str):
            return f"show_{m.replace(' ', '_')} ({s})"
        if isinstance(m, Row):
            i = self.name("i")
            return f"for {i} to UPB {s} do {self.show(m.elem, f'{s}[{i}]', depth)} od"
        if isinstance(m, Matrix):
            i, j = self.name("i"), self.name("j")
            return f"for {i} to {m.rows} do for {j} to {m.cols} do show_int ({s}[{i}, {j}]) od od"
        if isinstance(m, Struct):
            return "(" + "; ".join(self.show(fm, f"({f}'{s})", depth) for f, fm in m.fields) + ")"
        parts = []
        for member in m.members:
            x = self.name("u")
            parts.append(f"({mode(member)} {x}): {self.show(member, x, depth)}")
        return f"case {s} in {', '.join(parts)} esac"

    def list(self):
        """A linked list that is built, changed and read in loops."""
        h, p, i, n = self.name("h"), self.name("p"), self.name("i"), self.r.randint(1, 12)
        s = f"ref Node {h} := nil;\n"
        self.scope.append(Item(i, INT))
        self.mult = n
        s += (f"for {i} to {n} do {h} := heap Node := ({self.stored(INT, 2, True).s}, "
              f"{self.stored(STRING, 1, True).s}, {h}) od;\n")
        self.scope.pop()
        self.mult = 1
        s += (f"begin ref Node {p} := {h}; while ref Node ({p}) :/=: nil do show_int (value'{p}); "
              f"show_string (text'{p}); {p} := next'{p} od end")
        return s

    def statement(self, depth=3):
        self.cost, self.mult = 0, 1

        def declare():
            s = self.declaration(depth)
            x = self.scope[-1]
            return s + ";\n" + self.show(x.mode, x.name)

        def assign():
            return self.assignment(depth) or declare()

        def value():
            m = self.some_mode()
            x = self.name("v")
            s = f"begin {mode(m)} {x} = {self.stored(m, depth, True).s}; {self.show(m, x)} end"
            return s

        def loop():
            i, n = self.name("i"), self.r.randint(1, 4)

            def body():
                self.scope.append(Item(i, INT))
                self.mult = n
                return "; ".join(self.assignment(2) or self.show(INT, i) for _ in range(self.r.randint(1, 3)))
            s = f"for {i} to {n} do {self.scoped(body)} od"
            self.mult = 1
            return s

        def condition():
            a = self.scoped(lambda: self.locals(1) + (self.assignment(2) or "skip"))
            b = self.scoped(lambda: self.assignment(2) or "skip")
            return f"if {self.bool(2).s} then {a} else {b} fi"

        def show():
            found = self.find(lambda x: not isinstance(x.mode, Proc))
            if not found:
                return declare()
            x = self.r.choice(found)
            return self.show(x.mode, x.name)

        return self.pick([(5, declare), (3, assign), (4, value), (2, loop), (1, condition), (2, show),
                          (3, self.procedure), (1, self.list)] +
                         ([(1, lambda: self.operator() or show())] if self.structs else []))

    def program(self):
        lines = []
        for _ in range(self.r.randint(1, 3)):
            fields = [(self.name("s"), self.r.choice(SIMPLE + [INT]) if self.chance(0.85) or not self.structs
                       else self.r.choice(self.structs)) for _ in range(self.r.randint(2, 4))]
            m = Struct(self.name("S"), fields)
            lines.append(f"mode {m.name} = struct (" + ", ".join(f"{mode(f)} {x}" for x, f in fields) + ")")
            self.structs.append(m)
        for _ in range(self.r.randint(0, 2)):
            members = self.r.sample([INT, REAL, BOOL, STRING] + self.structs, self.r.randint(2, 4))
            m = Union(self.name("U"), members)
            lines.append(f"mode {m.name} = union (" + ", ".join(mode(x) for x in members) + ")")
            self.unions.append(m)
        self.inner = False
        for _ in range(self.size):
            lines.append(self.statement())
        for x in self.scope:
            if not isinstance(x.mode, Proc):
                lines.append(self.show(x.mode, x.name))
        body = ";\n".join(lines).replace("\n", "\n   ")
        if self.rounds > 1:
            body = f"for i to {self.rounds} do quiet := i < {self.rounds};\n   {body}\n   od"
        return PRELUDE + "   " + body + "\nend\n"


PRELUDE = """{ Written by tools/generate_programs.py. }
begin
   mode Node = struct (int value, string text, ref Node next);
   proc cut_real = (real x) real: (ENTIER (x * 4 - ENTIER (x / 1000) * 4000.0)) / 4;
   proc cut_compl = (compl z) compl: (cut_real (re'z), cut_real (im'z));
   proc cut_string = (string s) string: if UPB s > 24 then s[1:24] else s fi;
   bool quiet := false;
   proc write = (string s) void: if NOT quiet then puts (s) fi;
   proc show_int = (int n) void: write (whole (n, 0) + "'n");
   proc show_real = (real x) void: write (fixed (x, 0, 3) + "'n");
   proc show_bool = (bool b) void: write ((b | "true" | "false") + "'n");
   proc show_char = (char c) void: write ("<" + c + ">'n");
   proc show_string = (string s) void: write ("<" + s + ">'n");
   proc show_bits = (bits b) void:
      (string s := ""; for i to bits_width do s +:= (i ELEM b | "1" | "0") od; write (s + "'n"));
   proc show_long_int = (long int n) void: show_int (SHORTEN n);
   proc show_compl = (compl z) void: (show_real (re'z); show_real (im'z));
"""


def main():
    if len(sys.argv) not in (4, 5, 6):
        sys.exit(__doc__)
    seed, count, outdir = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
    size = int(sys.argv[4]) if len(sys.argv) > 4 else 25
    rounds = int(sys.argv[5]) if len(sys.argv) > 5 else 1
    os.makedirs(outdir, exist_ok=True)
    for n in range(count):
        text = Generator(f"{seed}-{n}", size, rounds).program()
        with open(os.path.join(outdir, f"gen{seed}-{n:04d}.a68"), "w", encoding="latin-1", newline="\n") as f:
            f.write(text)


if __name__ == "__main__":
    main()
