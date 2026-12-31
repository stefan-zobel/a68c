// a68c C backend: declarations.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.ArrayList;
import java.util.Collections;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Set;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Tag;
import a68j.jvm.Facts;
import a68j.jvm.Gen;
import a68j.jvm.Gen.Unsupported;
import a68j.jvm.JType;

/** Declarations. */
final class Decls {
    private final CGen g;
    /** The variables that get their location from their declaration, see {@link #takesFirst}. */
    private final Set<Tag> taking = Collections.newSetFromMap(new IdentityHashMap<>());

    Decls(CGen g) {
        this.g = g;
    }

    private static List<Node> definitions(Node p) {
        List<Node> defs = new ArrayList<>();
        Facts.definitions(p, defs);
        return defs;
    }

    /**
     * At the start of a range, for its declaration D: the identifiers get
     * the values they have before their declarations are elaborated, SKIP
     * for identities and the variables that exist in the whole range, NIL
     * for other variables. Procedures can be called from here on.
     * LABELS: the range has labels, so that a jump can skip the declaration.
     */
    void prologue(Node d, boolean labels) {
        switch (d.attribute) {
            case DECLARATION_LIST -> {
                for (Node q = d.sub; q != null; q = q.next) {
                    if (Facts.isDeclaration(q)) {
                        prologue(q, labels);
                    }
                }
            }
            case IDENTITY_DECLARATION, OPERATOR_DECLARATION -> {
                for (Node q : definitions(d)) {
                    boolean part = CGen.isPart(g.type(q.tag.type, q));
                    g.declare(q.tag, part && !labels && !g.visibleBefore(q) ? "0" : g.skip(q.tag.type, q), q);
                }
            }
            case VARIABLE_DECLARATION, PROCEDURE_VARIABLE_DECLARATION -> {
                for (Node q : definitions(d)) {
                    Tag t = q.tag;
                    if (g.facts.isDirect(t)) {
                        g.declare(t, g.skip(JType.base(t.type).sub, q), q);
                    } else if (g.stackCells.contains(t) && !g.clauses.catchesHere()) {
                        g.ownCells.add(t);
                        g.declare(t, g.stackLocation(JType.base(t.type).sub), q);
                    } else if (Facts.cellAtEntry(t)) {
                        g.ownLocations.add(t);
                        if (!labels && takesFirst(q)) {
                            taking.add(t);
                            g.declare(t, "0", q);
                        } else {
                            g.declare(t, g.skipLocation(JType.base(t.type).sub, q), q);
                        }
                    } else {
                        g.declare(t, "0", q);
                        g.stackRows.declared(t, labels);
                    }
                }
            }
            case PROCEDURE_DECLARATION, BRIEF_OPERATOR_DECLARATION -> {
                for (Node q : definitions(d)) {
                    // The value of one with a routine text is made where it is used.
                    if (g.facts.staticProc(q.tag) == null) {
                        g.declare(q.tag, g.unit(q.next.next), q);
                    }
                }
            }
            default -> { }
        }
    }

    void declaration(Node p) {
        switch (p.attribute) {
            case DECLARATION_LIST -> {
                for (Node q = p.sub; q != null; q = q.next) {
                    if (q.attribute != Attribute.COMMA_SYMBOL) {
                        declaration(q);
                    }
                }
            }
            case MODE_DECLARATION, PRIORITY_DECLARATION, PROCEDURE_DECLARATION, BRIEF_OPERATOR_DECLARATION -> { }
            case IDENTITY_DECLARATION, OPERATOR_DECLARATION -> {
                for (Node q : definitions(p)) {
                    if (g.facts.javaProc(q.tag) != null) {
                        continue;  // only called, see RuntimeCalls
                    }
                    Node unit = q.next.next;
                    String v = g.adjust(g.unit(unit), Gen.mode(unit), q.tag.type, unit);
                    g.store(q.tag, g.copy(v, unit, unit.type), q);
                }
            }
            case VARIABLE_DECLARATION, PROCEDURE_VARIABLE_DECLARATION -> {
                // The bounds are elaborated once for all variables of the declaration.
                List<String[]> bounds = null;
                for (Node q : definitions(p)) {
                    Moid m = JType.base(q.tag.type).sub;
                    if (bounds == null && !Facts.cellAtEntry(q.tag)) {
                        bounds = g.rows.bounds(p.attribute == Attribute.VARIABLE_DECLARATION ? declarer(p) : null, m, q);
                    }
                    variable(q, bounds);
                }
            }
            default -> throw new Unsupported(p, p.attribute.name());
        }
    }

    /** The declarer of the VARIABLE_DECLARATION P. */
    private static Node declarer(Node p) {
        while (p.sub.attribute == Attribute.VARIABLE_DECLARATION) {
            p = p.sub;
        }
        Node q = p.sub;
        if (q.attribute == Attribute.PUBLIC_SYMBOL) {
            q = q.next;
        }
        return q.attribute == Attribute.QUALIFIER ? q.next : q;
    }

    private void variable(Node q, List<String[]> bounds) {
        Tag t = q.tag;
        boolean direct = g.facts.isDirect(t);
        Node source = q.next == null || q.next.attribute != Attribute.ASSIGN_SYMBOL ? null : q.next.next;
        if (taking.contains(t)) {
            String v = g.own(g.unit(source), source, Gen.mode(source));
            g.store(t, JType.of(g.a68, JType.base(t.type).sub) == JType.STRUCT ? v
                    : g.temp(JType.REF, "a68_location(mut, " + v + ")"), q);
            return;
        }
        if (!direct && !Facts.cellAtEntry(t)) {
            Moid m = JType.base(t.type).sub;
            int room = JType.of(g.a68, m) == JType.ROW ? g.stackRows.room(t, m, bounds.get(0)) : -1;
            if (room >= 0) {
                if (g.rows.onStack(t, m, bounds.get(0), room, uses(source, t) ? null : source, q)) {
                    return;
                }
            } else if (source != null && takesValue(t, m, source)) {
                String v = g.own(g.unit(source), source, Gen.mode(source));
                if (!g.rows.isFlexible(m)) {
                    g.rows.checkBounds(v, bounds, q);
                }
                g.store(t, location(t, v), q);
                return;
            } else if (source != null && takesStruct(t, m, source)) {
                g.store(t, g.own(g.unit(source), source, Gen.mode(source)), q);
                return;
            } else {
                g.store(t, g.facts.isDirectRow(t) ? g.rows.initial(m, bounds.iterator(), q)
                        : g.generate(m, bounds, q), q);
            }
        }
        if (source == null) {
            return;
        }
        if (direct) {
            g.store(t, g.unit(source), q);
        } else {
            String name = g.load(t, q);
            g.units.assignUnit(name, g.facts.isDirectRow(t) ? Units.Holder.ROW
                    : g.ownCells.contains(t) ? Units.Holder.CELL : Units.Holder.LOCATION, source, JType.base(t.type).sub, q);
        }
    }

    /** What the C variable of the row variable T holds for the row V. */
    private String location(Tag t, String v) {
        return g.facts.isDirectRow(t) ? v : g.temp(JType.REF, "a68_location(mut, " + v + ")");
    }

    /**
     * Whether the row variable T of mode REF M, declared with the value of
     * SOURCE, can take the row of this value: it is new, or M is flexible
     * and the value is copied anyway. The source must not use the variable,
     * which has no row yet.
     */
    private boolean takesValue(Tag t, Moid m, Node source) {
        return JType.of(g.a68, m) == JType.ROW && JType.of(g.a68, Gen.mode(source)) == JType.ROW
                && (g.newValues.isNew(source) || g.rows.isFlexible(m)) && g.facts.frameSlot(t) < 0 && !uses(source, t);
    }

    /** Whether the variable T of mode REF M can take the structure of SOURCE, or a copy of it, as its location. */
    private boolean takesStruct(Tag t, Moid m, Node source) {
        return JType.of(g.a68, m) == JType.STRUCT && JType.of(g.a68, Gen.mode(source)) == JType.STRUCT
                && g.facts.frameSlot(t) < 0 && !uses(source, t);
    }

    /**
     * Whether the variable defined at Q, which exists in its whole range,
     * can do without a first value, because nothing sees it before its
     * declaration gives it the structure or united value of the source.
     */
    private boolean takesFirst(Node q) {
        if (q.next == null || q.next.attribute != Attribute.ASSIGN_SYMBOL || g.visibleBefore(q)) {
            return false;
        }
        Node source = q.next.next;
        JType t = JType.of(g.a68, JType.base(q.tag.type).sub);
        return (t == JType.STRUCT || t == JType.UNION) && t == JType.of(g.a68, Gen.mode(source)) && !uses(source, q.tag);
    }

    private static boolean uses(Node p, Tag t) {
        if (p == null) {
            return false;
        }
        for (Node q = p.sub; q != null; q = q.next) {
            if (q.tag == t || uses(q, t)) {
                return true;
            }
        }
        return false;
    }
}
