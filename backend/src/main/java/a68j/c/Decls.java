// a68c C backend: declarations.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.ArrayList;
import java.util.List;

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
                    } else if (Facts.cellAtEntry(t)) {
                        g.ownLocations.add(t);
                        g.declare(t, g.skipLocation(JType.base(t.type).sub, q), q);
                    } else {
                        g.declare(t, "0", q);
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
        if (!direct && !Facts.cellAtEntry(t)) {
            g.store(t, g.generate(JType.base(t.type).sub, bounds, q), q);
        }
        if (q.next == null || q.next.attribute != Attribute.ASSIGN_SYMBOL) {
            return;
        }
        Node source = q.next.next;
        if (direct) {
            g.store(t, g.unit(source), q);
        } else {
            String name = g.load(t, q);
            g.units.assignUnit(name, true, source, JType.base(t.type).sub, q);
        }
    }
}
