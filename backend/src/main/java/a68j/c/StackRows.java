// a68c C backend: row variables whose rows are on the C stack.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.Collections;
import java.util.IdentityHashMap;
import java.util.Map;
import java.util.Set;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Tag;
import a68j.jvm.Facts;
import a68j.jvm.JType;

/**
 * Small rows on the C stack: the row of a variable need not be on the heap
 * if nothing can refer to it or to its elements after the range of the
 * variable. That holds for a direct row variable ({@link Facts#isDirectRow}:
 * one dimension, elements of a primitive mode, not used by inner routines)
 * that is not flexible, if every applied occurrence of it is
 * <ul>
 * <li>the row of an element whose value is read, {@code a[i]};
 * <li>the row of an element that is the destination of a voided assignation,
 *     or of a standard assigning operator that is voided or dereferenced;
 * <li>the destination of a voided assignation, which copies the elements;
 * <li>the operand of LWB, UPB or ELEMS.
 * </ul>
 * Any other use, such as the value of the row or a slice, may hold the
 * elements longer, and the row stays on the heap.
 */
final class StackRows {
    /** The room for elements in bytes: with constant bounds at most this, */
    private static final int CONSTANT = 1024;
    /** and this much with other bounds; a larger row is put on the heap at run time. */
    private static final int VARIABLE = 256;

    private final CGen g;
    private final Set<Tag> held = Collections.newSetFromMap(new IdentityHashMap<>());
    /** The depth of the block with the C variable. */
    private final Map<Tag, Integer> depths = new IdentityHashMap<>();
    /** The variables of ranges with labels: a jump can skip their declarations. */
    private final Set<Tag> skippable = Collections.newSetFromMap(new IdentityHashMap<>());

    StackRows(CGen g) {
        this.g = g;
    }

    /** Find the uses that do not allow a row on the stack in P and the nodes after it. */
    void analyse(Node p) {
        for (; p != null; p = p.next) {
            visit(p);
        }
    }

    private void visit(Node p) {
        switch (p.attribute) {
            case DEREFERENCING -> {
                Node s = Facts.strip(p.sub);
                if (isElement(s)) {
                    analyse(s.sub.next);
                } else if (s.attribute == Attribute.FORMULA && g.facts.isElementAssigning(s)) {
                    assigning(s);
                } else {
                    analyse(p.sub);
                }
            }
            case VOIDING -> {
                Node s = Facts.strip(p.sub);
                if (s.attribute == Attribute.ASSIGNATION) {
                    destination(s);
                    analyse(s.sub.next.next);
                } else if (s.attribute == Attribute.FORMULA && g.facts.isElementAssigning(s)) {
                    assigning(s);
                } else {
                    analyse(p.sub);
                }
            }
            case MONADIC_FORMULA -> {
                if (!isBounds(p.sub, p.sub.next)) {
                    analyse(p.sub);
                }
            }
            case FORMULA -> {
                Node op = p.sub.next;
                if (op != null && op.next != null && isBounds(op, op.next)) {
                    analyse(p.sub.sub);
                    if (Facts.strip(p.sub).attribute == Attribute.IDENTIFIER) {
                        visit(Facts.strip(p.sub));
                    }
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

    /** a[i] op:= e. */
    private void assigning(Node formula) {
        destination(formula);
        analyse(formula.sub.next.next);
    }

    /** The destination of the ASSIGNATION or the assigning FORMULA P, whose value is not used. */
    private void destination(Node p) {
        Node d = Facts.strip(p.sub);
        if (isElement(d)) {
            analyse(d.sub.next);
        } else if (d.attribute != Attribute.IDENTIFIER) {
            visit(p.sub);
        }
    }

    /** Whether P is a[i] for an identifier a. */
    private boolean isElement(Node p) {
        return p.attribute == Attribute.SLICE && Facts.strip(p.sub).attribute == Attribute.IDENTIFIER
                && g.facts.isElement(p);
    }

    /** Whether the operator OP only reads the bounds of ARG, the value of a variable. */
    private boolean isBounds(Node op, Node arg) {
        if (op.tag == null || arg == null || !g.facts.isIntrinsic(op.tag) || Facts.isModuleTag(op.tag)) {
            return false;
        }
        switch (Facts.name(op.tag)) {
            case "LWB", "UPB", "ELEMS" -> { }
            default -> {
                return false;
            }
        }
        Node s = arg;
        while (s.attribute != Attribute.UNITING && s.sub != null && s.sub.next == null) {
            s = s.sub;
        }
        if (s.attribute != Attribute.UNITING) {
            return false;
        }
        s = Facts.strip(s.sub);
        return s.attribute == Attribute.DEREFERENCING && Facts.strip(s.sub).attribute == Attribute.IDENTIFIER;
    }

    /** The C variable of T is declared in the current block; LABELS: its range has labels. */
    void declared(Tag t, boolean labels) {
        depths.put(t, g.depth());
        if (labels) {
            skippable.add(t);
        }
    }

    /**
     * Whether the row on the stack of the variable T with the bounds B is
     * the same wherever T is used after its declaration, so that the C code
     * need not read its bounds and the place of its elements.
     */
    boolean isFixed(Tag t, String[] b) {
        return isConstant(b) && !skippable.contains(t);
    }

    private static boolean isConstant(String[] b) {
        return b[0].matches("-?[0-9]{1,9}") && b[1].matches("-?[0-9]{1,9}");
    }

    /**
     * The number of elements for which the variable T with values of mode M
     * and the bounds B gets room on the stack, or -1 if its row must be on
     * the heap. The room is declared where the declaration of T is
     * elaborated, so this must be in the block of the C variable. A jump
     * from another function could find other values in it.
     */
    int room(Tag t, Moid m, String[] b) {
        if (!g.facts.isDirectRow(t) || held.contains(t) || g.rows.isFlexible(m) || g.clauses.catchesHere()
                || !Integer.valueOf(g.depth()).equals(depths.get(t))) {
            return -1;
        }
        int size = size(m);
        if (!isConstant(b)) {
            return VARIABLE / size;
        }
        long n = Math.max(0, Long.parseLong(b[1]) - Long.parseLong(b[0]) + 1);
        return n * size <= CONSTANT ? (int) n : -1;
    }

    /** The size of the elements of a row of mode M. */
    int size(Moid m) {
        JType t = JType.of(g.a68, g.rows.elementMode(m));
        return t == JType.LONG || t == JType.DOUBLE ? 8 : 4;
    }
}
