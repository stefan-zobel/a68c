// a68c C backend: clauses.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.ArrayList;
import java.util.List;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Pack;
import a68j.jvm.Facts;
import a68j.jvm.Gen;
import a68j.jvm.Gen.Unsupported;
import a68j.jvm.JType;

/** Clauses. A range becomes a block, so that the C compiler knows how long its values are needed. */
final class Clauses {
    private final CGen g;

    Clauses(CGen g) {
        this.g = g;
    }

    String closed(Node p) {
        return serial(Gen.son(p, Attribute.SERIAL_CLAUSE), p.type);
    }

    /** The serial clause P with a value of mode WANT, in a block of its own. */
    String serial(Node p, Moid want) {
        String r = g.result(want, p);
        g.open("{");
        g.set(r, phrases(p, want));
        g.close("}");
        return r;
    }

    /**
     * The phrases of a serial or enquiry clause, in the current block: what
     * an enquiry clause declares is visible in the parts that follow it.
     */
    private String phrases(Node p, Moid want) {
        List<Node> phrases = new ArrayList<>();
        Facts.phrases(p, phrases);
        for (Node q : phrases) {
            if (q.attribute == Attribute.LABELED_UNIT && !inPostlude(q) || q.attribute == Attribute.EXIT_SYMBOL) {
                throw new Unsupported(q, "label");
            }
        }
        for (Node q : phrases) {
            if (Facts.isDeclaration(q)) {
                g.decls.prologue(q);
            }
        }
        String value = null;
        for (int i = 0; i < phrases.size(); i++) {
            Node q = phrases.get(i);
            value = g.unit(q);
            if (i == phrases.size() - 1) {
                value = g.adjust(value, Facts.isDeclaration(q) ? null : Gen.mode(q), want, q);
            }
        }
        return value;
    }

    /** Whether P is in the standard postlude, whose only unit is {@code stop: SKIP}. */
    private static boolean inPostlude(Node p) {
        return p != null && p.info != null && p.info.line != null && "postlude".equals(p.info.line.filename);
    }

    /** A jump, only supported to the label {@code stop}, which ends the program. */
    String jump(Node p) {
        if (!inPostlude(Gen.son(p, Attribute.IDENTIFIER).tag.node)) {
            throw new Unsupported(p, "jump");
        }
        g.line("a68_exit(0);");
        return g.skip(p.type, p);
    }

    private String enquiry(Node part, Moid mode) {
        return phrases(Gen.son(part, Attribute.ENQUIRY_CLAUSE), mode);
    }

    // ------------------------------------------------------------------
    // Choices.
    // ------------------------------------------------------------------

    String conditional(Node p) {
        String r = g.result(p.type, p);
        conditional(p.sub, p.type, r);
        return r;
    }

    /** IF_PART, THEN_PART and an optional ELSE_PART or ELIF_PART, or their brief forms. */
    private void conditional(Node ifPart, Moid want, String r) {
        g.open("{");
        String c = enquiry(ifPart, g.a68.modes.BOOL);
        g.open("if (" + c + ") {");
        Node thenPart = ifPart.next;
        g.set(r, phrases(Gen.son(thenPart, Attribute.SERIAL_CLAUSE), want));
        g.middle("} else {");
        Node rest = thenPart.next;
        if (rest != null && (rest.attribute == Attribute.ELSE_PART || rest.attribute == Attribute.CHOICE)) {
            g.set(r, phrases(Gen.son(rest, Attribute.SERIAL_CLAUSE), want));
        } else if (rest != null
                && (rest.attribute == Attribute.ELIF_PART || rest.attribute == Attribute.BRIEF_ELIF_PART)) {
            conditional(rest.sub, want, r);
        } else {
            g.set(r, g.skip(want, ifPart));
        }
        g.close("}");
        g.close("}");
    }

    String integerCase(Node p) {
        String r = g.result(p.type, p);
        integerCase(p.sub, p.type, r);
        return r;
    }

    private void integerCase(Node part, Moid want, String r) {
        g.open("{");
        String k = enquiry(part, g.a68.modes.INT);
        Node in = part.next;
        List<Node> units = new ArrayList<>();
        Facts.arguments(in.sub.next, units);
        g.open("switch (" + k + ") {");
        for (int i = 0; i < units.size(); i++) {
            Node u = units.get(i);
            g.open("case " + (i + 1) + ": {");
            g.set(r, g.adjust(g.unit(u), Gen.mode(u), want, u));
            g.line("break;");
            g.close("}");
        }
        g.open("default: {");
        Node out = in.next;
        if (out == null || out.attribute == Attribute.ESAC_SYMBOL || out.attribute == Attribute.CLOSE_SYMBOL) {
            g.set(r, g.skip(want, part));
        } else if (out.attribute == Attribute.OUT_PART || out.attribute == Attribute.CHOICE) {
            g.set(r, phrases(Gen.son(out, Attribute.SERIAL_CLAUSE), want));
        } else {
            integerCase(out.sub, want, r);
        }
        g.close("}");
        g.close("}");
        g.close("}");
    }

    String conformity(Node p) {
        String r = g.result(p.type, p);
        conformity(p.sub, p.type, r);
        return r;
    }

    private void conformity(Node part, Moid want, String r) {
        g.open("{");
        List<Node> enquiries = new ArrayList<>();
        Facts.phrases(Gen.son(part, Attribute.ENQUIRY_CLAUSE), enquiries);
        String u = enquiry(part, Gen.mode(enquiries.get(enquiries.size() - 1)));
        String tag = g.temp(JType.INT, "a68_desc_of(" + u + ")->tag");
        Node in = part.next;
        List<Node[]> units = new ArrayList<>();
        Facts.specifiedUnits(in.sub.next, units);
        for (Node[] su : units) {
            Moid m = JType.base(su[0].sub.next.type);
            boolean union = m.attribute == Attribute.UNION_SYMBOL;
            List<String> tests = new ArrayList<>();
            if (union) {
                for (Pack q = m.pack; q != null; q = q.next) {
                    tests.add(tag + " == " + g.facts.unionTag(q.type));
                }
            } else {
                tests.add(tag + " == " + g.facts.unionTag(m));
            }
            g.open("if (" + String.join(" || ", tests) + ") {");
            Node id = su[0].sub.next.next;
            if (id != null && id.attribute == Attribute.IDENTIFIER && id.tag != null) {
                g.declare(id.tag, union ? u : u + "->s[0]." + CGen.member(g.type(m, id)), id);
            }
            g.set(r, g.adjust(g.unit(su[1]), Gen.mode(su[1]), want, su[1]));
            g.middle("} else {");
        }
        Node out = in.next;
        if (out == null || out.attribute == Attribute.ESAC_SYMBOL || out.attribute == Attribute.CLOSE_SYMBOL) {
            g.set(r, g.skip(want, part));
        } else if (out.attribute == Attribute.OUT_PART || out.attribute == Attribute.CHOICE) {
            g.set(r, phrases(Gen.son(out, Attribute.SERIAL_CLAUSE), want));
        } else {
            conformity(out.sub, want, r);
        }
        units.forEach(x -> g.close("}"));
        g.close("}");
    }

    // ------------------------------------------------------------------
    // Loops.
    // ------------------------------------------------------------------

    /** [FOR i] [FROM a] [BY b] [TO c] [WHILE e] DO s OD. */
    String loop(Node p) {
        Node forPart = Gen.son(p, Attribute.FOR_PART);
        Node fromPart = Gen.son(p, Attribute.FROM_PART);
        Node byPart = Gen.son(p, Attribute.BY_PART);
        Node toPart = Gen.son(p, Attribute.TO_PART);
        Node whilePart = Gen.son(p, Attribute.WHILE_PART);
        boolean counts = forPart != null || fromPart != null || byPart != null || toPart != null;
        g.open("{");
        String i = null;
        String by = "1";
        String to = null;
        if (counts) {
            String from = fromPart == null ? "1" : g.unit(fromPart.sub.next);
            by = byPart == null ? "1" : g.unit(byPart.sub.next);
            to = toPart == null ? null : g.unit(toPart.sub.next);
            i = g.temp(JType.INT, from);
        }
        g.open("for (;;) {");
        if (to != null) {
            g.line("if (" + (by.equals("1") ? i + " > " + to
                    : by + " >= 0 ? " + i + " > " + to + " : " + i + " < " + to) + ") break;");
        }
        if (forPart != null) {
            // The counter seen by the program is a constant for each round.
            Node id = Gen.son(forPart, Attribute.DEFINING_IDENTIFIER);
            g.declare(id.tag, i, id);
        }
        if (whilePart != null) {
            g.line("if (!" + enquiry(whilePart, g.a68.modes.BOOL) + ") break;");
        }
        Node doPart = Gen.son(p, Attribute.DO_PART);
        Node body = Gen.son(doPart != null ? doPart : Gen.son(p, Attribute.ALT_DO_PART), Attribute.SERIAL_CLAUSE);
        if (body != null) {
            serial(body, g.a68.modes.VOID);
        }
        if (counts) {
            // The loop also ends when the counter would overflow.
            g.line("if (__builtin_add_overflow(" + i + ", " + by + ", &" + i + ")) break;");
        }
        g.line("a68_safepoint(mut);");
        g.close("}");
        g.close("}");
        return null;
    }

    // ------------------------------------------------------------------
    // Other clauses.
    // ------------------------------------------------------------------

    String collateral(Node p) {
        List<Node> units = new ArrayList<>();
        Facts.arguments(p.sub, units);
        JType t = g.type(p.type, p);
        if (t == JType.VOID) {
            units.forEach(g::unit);
            return null;
        }
        if (t == JType.ROW) {
            return g.rows.display(p, units);
        }
        if (t != JType.STRUCT) {
            throw new Unsupported(p, "collateral clause of mode " + t);
        }
        // The fields first: nothing is allocated between the structure and
        // the stores into it, which need no write barrier then.
        List<String> stores = new ArrayList<>();
        Pack f = JType.base(p.type).pack;
        for (Node u : units) {
            String v = g.own(g.adjust(g.unit(u), Gen.mode(u), f.type, u), u, f.type);
            stores.add("->s[" + stores.size() + "]." + CGen.member(g.type(f.type, u)) + " = " + v + ";");
            f = f.next;
        }
        String s = g.temp(t, "a68_new(mut, &" + g.descriptor(p.type, p) + ")");
        stores.forEach(x -> g.line(s + x));
        return s;
    }

    /** Without threads, the units are elaborated one after the other. */
    String parallel(Node p) {
        if (g.a68.options().parThreads) {
            throw new Unsupported(p, "parallel clause with threads");
        }
        g.unit(p.sub.next);
        return null;
    }

    /** ACCESS_CLAUSE: only the modules that are part of the runtime. */
    String access(Node p) {
        checkModules(p.sub.sub);
        Node e = p.sub.next;
        return g.adjust(g.unit(e), Gen.mode(e), p.type, p);
    }

    private static void checkModules(Node p) {
        for (; p != null; p = p.next) {
            if (p.attribute == Attribute.MODULE_INDICANT && !p.symbol().equalsIgnoreCase("POSIX")) {
                throw new Unsupported(p, "module " + p.symbol());
            }
            checkModules(p.sub);
        }
    }

    String assertion(Node p) {
        if (g.a68.options().assertions) {
            g.line("if (!" + g.unit(p.sub.next) + ") a68_assert_failure(" + g.where(p) + ");");
        }
        return null;
    }
}
