// a68c C backend: structure variables whose names are never values.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.ArrayList;
import java.util.Collections;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Set;

import a68j.front.Attribute;
import a68j.front.Node;
import a68j.front.Tag;
import a68j.jvm.Facts;
import a68j.jvm.Gen;
import a68j.jvm.JType;

/**
 * Finds the structure variables to which nothing but their identifier
 * refers, so that a clause or a routine that declares one and yields its
 * value can yield the structure itself ({@link NewValues}). These are
 * variables that no inner routine uses and of which every applied
 * occurrence is a place: the variable, a field of a place, or an element of
 * a place that is a row, where the place is
 * <ul>
 * <li>dereferenced, which yields a value that is copied where it is kept;
 * <li>the destination of a voided assignation;
 * <li>the left operand of a standard assigning operator that is voided or
 *     dereferenced.
 * </ul>
 * Any other use may make a name of the structure or of a part of it.
 */
final class OwnStructs {
    private final CGen g;
    private final Set<Tag> variables = Collections.newSetFromMap(new IdentityHashMap<>());
    private final Set<Tag> held = Collections.newSetFromMap(new IdentityHashMap<>());

    OwnStructs(CGen g) {
        this.g = g;
    }

    boolean contains(Tag t) {
        return variables.contains(t) && !held.contains(t) && g.facts.frameSlot(t) < 0;
    }

    /** Find the variables, and the uses that can make a name, in P and the nodes after it. */
    void analyse(Node p) {
        for (; p != null; p = p.next) {
            visit(p);
        }
    }

    private void visit(Node p) {
        switch (p.attribute) {
            case VARIABLE_DECLARATION -> {
                List<Node> defs = new ArrayList<>();
                Facts.definitions(p, defs);
                for (Node d : defs) {
                    if (JType.of(g.a68, JType.base(d.tag.type).sub) == JType.STRUCT) {
                        variables.add(d.tag);
                    }
                }
                analyse(p.sub);
            }
            case DEREFERENCING -> {
                Node s = Facts.strip(p.sub);
                if (s.attribute == Attribute.FORMULA && g.facts.assigningOperator(s) != null) {
                    place(s.sub);
                    analyse(s.sub.next.next);
                } else {
                    place(p.sub);
                }
            }
            case VOIDING -> {
                Node s = Facts.strip(p.sub);
                if (s.attribute == Attribute.ASSIGNATION
                        || s.attribute == Attribute.FORMULA && g.facts.assigningOperator(s) != null) {
                    place(s.sub);
                    analyse(s.sub.next.next);
                } else {
                    analyse(p.sub);
                }
            }
            case IDENTIFIER -> {
                if (p.tag != null) {
                    held.add(p.tag);
                }
                analyse(p.sub);
            }
            default -> analyse(p.sub);
        }
    }

    /** P is used as a place only. */
    private void place(Node p) {
        Node s = Rows.inner(p);
        if (s.attribute == Attribute.SELECTION && JType.of(g.a68, Gen.mode(s.sub.next)) == JType.REF) {
            place(s.sub.next);
        } else if (s.attribute == Attribute.SLICE && g.facts.isElement(s)
                && JType.of(g.a68, Gen.mode(s.sub)) == JType.REF) {
            place(s.sub);
            analyse(s.sub.next);
        } else if (s.attribute != Attribute.IDENTIFIER) {
            visit(s);
        }
    }
}
