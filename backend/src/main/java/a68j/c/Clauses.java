// a68c C backend: clauses.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Pack;
import a68j.front.Tag;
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

    /**
     * The mode of the value of P. As an operand of UPB, for example, a clause
     * can yield rows of several modes; then the mode of one of them.
     */
    Moid mode(Node p) {
        Moid m = Gen.mode(p);
        if (m == null ? p.attribute != Attribute.SERIAL_CLAUSE
                : m.attribute != Attribute.SERIES_MODE && m.attribute != Attribute.STOWED_MODE) {
            return m;
        }
        Node q = p.sub;
        switch (p.attribute) {
            case SERIAL_CLAUSE -> {
                List<Node> phrases = new ArrayList<>();
                Facts.phrases(p, phrases);
                q = phrases.get(phrases.size() - 1);
            }
            case CLOSED_CLAUSE, THEN_PART, CHOICE -> q = Gen.son(p, Attribute.SERIAL_CLAUSE);
            case CONDITIONAL_CLAUSE, CASE_CLAUSE, CONFORMITY_CLAUSE -> {
                q = p.sub.next;
                if (p.attribute != Attribute.CONDITIONAL_CLAUSE) {
                    List<Node> units = new ArrayList<>();
                    if (p.attribute == Attribute.CASE_CLAUSE) {
                        Facts.arguments(q.sub.next, units);
                    } else {
                        List<Node[]> specified = new ArrayList<>();
                        Facts.specifiedUnits(q.sub.next, specified);
                        units.add(specified.get(0)[1]);
                    }
                    q = units.get(0);
                } else {
                    q = Gen.son(q, Attribute.SERIAL_CLAUSE);
                }
            }
            default -> { }
        }
        return q == null ? m : mode(q);
    }

    String closed(Node p) {
        return serial(Gen.son(p, Attribute.SERIAL_CLAUSE), mode(p));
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
        Gen.Routine own = g.facts.routineOf(p);
        if (own != null && own != g.cur) {
            // With labels, in the middle of a formula, for example: a function of its own.
            yields.put(p, want);
            g.routineFor(p);
            String call = CGen.function(own) + "(mut, " + g.frame(own.parent) + ")";
            JType t = g.type(want, p);
            if (t == JType.VOID) {
                g.line(call + ";");
                return null;
            }
            return g.temp(t, call);
        }
        List<Node> phrases = new ArrayList<>();
        Facts.phrases(p, phrases);
        if (clauseNumbers.containsKey(p)) {
            return labeled(p, phrases, want);
        }
        for (Node q : phrases) {
            if (Facts.isDeclaration(q)) {
                g.decls.prologue(q, false);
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

    // ------------------------------------------------------------------
    // Labels and jumps.
    // ------------------------------------------------------------------

    /** A label: the K-th one (from 1) of the clause with the number CLAUSE. */
    private record Target(int clause, int k) {
        String name() {
            return "label_" + clause + "_" + k;
        }
    }

    /** The modes of the clauses with labels that are functions of their own. */
    final Map<Node, Moid> yields = new IdentityHashMap<>();
    private final Map<Node, Integer> clauseNumbers = new IdentityHashMap<>();
    private final Map<Tag, Target> targets = new IdentityHashMap<>();
    /** The clauses to which other functions jump, and the routines that they are in. */
    private final Set<Integer> caught = new HashSet<>();
    private final Set<Gen.Routine> catching = new HashSet<>();
    /** The clauses of CAUGHT that enclose the current place in the current function, the outermost first. */
    private final List<Integer> active = new ArrayList<>();
    /** The number of them at the labels of a clause. */
    private final Map<Integer, Integer> depths = new HashMap<>();

    /** At the start of a function. */
    void start() {
        active.clear();
    }

    /** Whether other functions jump into the function of R. */
    boolean catches(Gen.Routine r) {
        return catching.contains(r);
    }

    boolean catchesHere() {
        return catches(g.cur);
    }

    /** Find the labels and the jumps between functions in P, which is in the routine IN. */
    void findJumps(Node p, Gen.Routine in) {
        findLabels(p);
        findJumps(p, in, false);
    }

    private void findLabels(Node p) {
        for (; p != null; p = p.next) {
            if (p.attribute == Attribute.SERIAL_CLAUSE) {
                List<Node> phrases = new ArrayList<>();
                Facts.phrases(p, phrases);
                int k = 0;
                for (Node q : phrases) {
                    // The parts of a clause are again clauses in the tree: the whole one comes first.
                    if (q.attribute == Attribute.LABELED_UNIT && !inPostlude(q)
                            && !targets.containsKey(Facts.labels(q.sub).get(0))) {
                        int clause = clauseNumbers.computeIfAbsent(p, x -> clauseNumbers.size());
                        k++;
                        for (Tag t : Facts.labels(q.sub)) {
                            targets.put(t, new Target(clause, k));
                        }
                    }
                }
            }
            findLabels(p.sub);
        }
    }

    private void findJumps(Node p, Gen.Routine in, boolean procedure) {
        for (; p != null; p = p.next) {
            Gen.Routine own = g.facts.routineOf(p);
            Gen.Routine r = own == null ? in : own;
            if (p.attribute == Attribute.JUMP) {
                Tag t = Gen.son(p, Attribute.IDENTIFIER).tag;
                Gen.Routine owner = g.facts.owner(t);
                if (targets.containsKey(t) && (procedure || owner != r)) {
                    caught.add(targets.get(t).clause());
                    catching.add(owner);
                }
            }
            findJumps(p.sub, r, p.attribute == Attribute.PROCEDURING);
        }
    }

    /**
     * The serial clause P with labels. A label is one of C, and a jump in the
     * same function a goto. For a jump from another function the clause is
     * entered in a list, from which a68_jump comes back with longjmp.
     */
    private String labeled(Node p, List<Node> phrases, Moid want) {
        int clause = clauseNumbers.get(p);
        String r = g.result(want, p);
        String end = "end_" + clause;
        boolean outer = caught.contains(clause);
        if (outer) {
            String c = "catch_" + clause;
            g.line("a68_catch " + c + ";");
            g.line(c + ".frame = fr;");
            g.line(c + ".clause = " + clause + ";");
            g.open("switch (a68_setjmp(" + c + ".state)) {");
            int k = 0;
            for (Node q : phrases) {
                if (q.attribute == Attribute.LABELED_UNIT) {
                    k++;
                    g.line("case " + k + ": goto " + new Target(clause, k).name() + ";");
                }
            }
            g.close("}");
            g.line("a68_catch_ready(&" + c + ");");
            active.add(clause);
        }
        depths.put(clause, active.size());
        for (Node q : phrases) {
            if (Facts.isDeclaration(q)) {
                g.decls.prologue(q, true);
            }
        }
        int k = 0;
        for (int i = 0; i < phrases.size(); i++) {
            Node q = phrases.get(i);
            if (q.attribute == Attribute.EXIT_SYMBOL) {
                continue;
            }
            if (q.attribute == Attribute.LABELED_UNIT) {
                g.line(new Target(clause, ++k).name() + ":;");
                q = Gen.son(q, Attribute.UNIT);
            }
            String value = g.unit(q);
            if (i == phrases.size() - 1 || phrases.get(i + 1).attribute == Attribute.EXIT_SYMBOL) {
                g.set(r, g.adjust(value, Facts.isDeclaration(q) ? null : Gen.mode(q), want, q));
                g.line("goto " + end + ";");
            }
        }
        g.line(end + ":;");
        if (outer) {
            active.remove(active.size() - 1);
            g.line("a68_catches = catch_" + clause + ".up;");
        }
        return r;
    }

    String jump(Node p) {
        Tag t = Gen.son(p, Attribute.IDENTIFIER).tag;
        Target to = targets.get(t);
        if (to == null) {
            // To the label stop of the standard postlude, which ends the program.
            if (!inPostlude(t.node)) {
                throw new Unsupported(p, "jump");
            }
            g.line("a68_exit(0);");
        } else {
            // The jump can make a loop.
            g.line("a68_safepoint(mut);");
            Gen.Routine owner = g.facts.owner(t);
            if (owner == g.cur) {
                int depth = depths.get(to.clause());
                if (active.size() > depth) {
                    g.line("a68_catches = catch_" + active.get(depth) + ".up;");
                }
                g.line("goto " + to.name() + ";");
            } else {
                g.line("a68_jump(" + g.frame(owner) + ", " + to.clause() + ", " + to.k() + ");");
            }
        }
        // Never reached.
        JType type = g.type(p.type, p);
        return type == JType.VOID ? null : g.temp(type, "0");
    }

    /** A jump as a procedure. */
    String proceduring(Node p) {
        Node j = p.sub;
        while (j.attribute != Attribute.JUMP) {
            j = j.sub;
            if (j == null) {
                throw new Unsupported(p, "proceduring");
            }
        }
        Tag t = Gen.son(j, Attribute.IDENTIFIER).tag;
        Target to = targets.get(t);
        String function = "a68_stop";
        if (to != null) {
            function = "jump_" + to.clause() + "_" + to.k();
            g.define(function, "void " + function + "(a68_mut *mut, a68_obj *env) {\n  a68_jump(env, "
                    + to.clause() + ", " + to.k() + ");\n}\n");
        }
        String frame = to == null ? "0" : g.frame(g.facts.owner(t));
        return g.temp(JType.PROC, "a68_proc(mut, (void *)" + function + ", " + frame + ")");
    }

    private String enquiry(Node part, Moid mode) {
        return phrases(Gen.son(part, Attribute.ENQUIRY_CLAUSE), mode);
    }

    // ------------------------------------------------------------------
    // Choices.
    // ------------------------------------------------------------------

    String conditional(Node p) {
        String r = g.result(mode(p), p);
        conditional(p.sub, mode(p), r);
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
        String r = g.result(mode(p), p);
        integerCase(p.sub, mode(p), r);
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
        String r = g.result(mode(p), p);
        conformity(p.sub, mode(p), r);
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
        List<Tag> kept = g.rows.keep(p);
        String i = null;
        String by = "1";
        String to = null;
        if (counts) {
            String from = fromPart == null ? "1" : g.unit(fromPart.sub.next);
            by = byPart == null ? "1" : g.unit(byPart.sub.next);
            to = toPart == null ? null : g.unit(toPart.sub.next);
            i = g.temp(JType.INT, from);
        }
        // With step 1 and an upper bound the counter cannot overflow, as it is
        // compared before it is increased: a counted loop for the C compiler.
        boolean counted = to != null && by.equals("1");
        g.open(counted ? "if (" + i + " <= " + to + ") for (;; " + i + "++) {" : "for (;;) {");
        if (to != null && !counted) {
            g.line("if (" + by + " >= 0 ? " + i + " > " + to + " : " + i + " < " + to + ") break;");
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
        if (counted) {
            g.line("if (" + i + " >= " + to + ") break;");
        } else if (counts) {
            // The loop also ends when the counter would overflow.
            g.line("if (__builtin_add_overflow(" + i + ", " + by + ", &" + i + ")) break;");
        }
        g.line("a68_safepoint(mut);");
        g.close("}");
        g.close("}");
        g.rows.forget(kept);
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

    /**
     * A parallel clause. With -fpar-threads every unit is a function that the
     * runtime calls in a thread of its own; otherwise the units are
     * elaborated one after the other.
     */
    String parallel(Node p) {
        if (!g.a68.options().parThreads) {
            g.unit(p.sub.next);
            return null;
        }
        List<String> functions = new ArrayList<>();
        Gen.Routine parent = g.cur;
        for (Node u : Facts.parallelUnits(p)) {
            Gen.Routine r = g.routineFor(u);
            parent = r.parent;
            functions.add(CGen.function(r));
        }
        g.open("{");
        g.line("static a68_unit_code *const units[] = {" + String.join(", ", functions) + "};");
        g.line("a68_parallel(mut, " + g.frame(parent) + ", units, " + functions.size() + ");");
        g.close("}");
        return null;
    }

    /** ACCESS_CLAUSE: a revelation and the controlled clause. */
    String access(Node p) {
        g.modules.ludes(p.sub, true);
        Node e = p.sub.next;
        String value = g.adjust(g.unit(e), Gen.mode(e), p.type, p);
        g.modules.ludes(p.sub, false);
        return value;
    }

    String assertion(Node p) {
        if (g.a68.options().assertions) {
            g.line("if (!" + g.unit(p.sub.next) + ") a68_assert_failure(" + g.where(p) + ");");
        }
        return null;
    }
}
