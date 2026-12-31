// a68c C backend: units that yield a new value.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.ArrayList;
import java.util.Collections;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

import a68j.front.Attribute;
import a68j.front.Node;
import a68j.front.Tag;
import a68j.jvm.Facts;
import a68j.jvm.Gen;
import a68j.jvm.JType;

/**
 * Finds the units whose value nothing else holds, so that it can be taken
 * over instead of copied: besides displays and denotations
 * ({@link Facts#isFresh}) these are
 * <ul>
 * <li>the results of the standard operators that make a string or a complex
 *     number, and the strings of standard procedures;
 * <li>the row of a direct row variable ({@link Facts#isDirectRow}) that a
 *     clause or a routine yields, if the variable is declared in it: its
 *     name is never a value, so the row has no other holder afterwards;
 * <li>likewise the structure of a variable of {@link OwnStructs};
 * <li>clauses all of whose parts yield such values;
 * <li>calls of routines that are known and yield such values.
 * </ul>
 */
final class NewValues {
    /** Chains of calls longer than this are not followed. */
    private static final int DEPTH = 6;

    private final CGen g;
    private final Map<Node, Boolean> routines = new IdentityHashMap<>();
    private final Set<Node> active = Collections.newSetFromMap(new IdentityHashMap<>());

    NewValues(CGen g) {
        this.g = g;
    }

    /** Whether the value of the unit P is new. */
    boolean isNew(Node p) {
        return isNew(p, p);
    }

    /** Whether P, whose value is that of the clause or routine text WHOLE, yields a new value. */
    private boolean isNew(Node p, Node whole) {
        if (p == null) {
            return false;
        }
        if (Facts.isFresh(p)) {
            return true;
        }
        switch (p.attribute) {
            case UNIT, TERTIARY, SECONDARY, PRIMARY, ENCLOSED_CLAUSE -> {
                return p.sub != null && p.sub.next == null && isNew(p.sub, whole);
            }
            case SKIP, JUMP -> {
                return true;
            }
            case CLOSED_CLAUSE -> {
                return serial(Gen.son(p, Attribute.SERIAL_CLAUSE), whole);
            }
            case CONDITIONAL_CLAUSE -> {
                return conditional(p.sub, whole);
            }
            case CASE_CLAUSE, CONFORMITY_CLAUSE -> {
                return choice(p.sub, whole);
            }
            case CAST -> {
                return isNew(p.sub.next, whole);
            }
            case UNITING -> {
                JType t = JType.of(g.a68, p.sub.type);
                return (t == JType.ROW || t == JType.STRUCT) && isNew(p.sub, whole);
            }
            case DEREFERENCING -> {
                Node s = Facts.strip(p.sub);
                return s.attribute == Attribute.IDENTIFIER && s.tag != null
                        && (g.facts.isDirectRow(s.tag) || g.ownStructs.contains(s.tag)) && declares(whole, s.tag);
            }
            case FORMULA -> {
                Node op = p.sub.next;
                return op == null ? isNew(p.sub, whole) : g.facts.isIntrinsic(op.tag) ? g.operators.makesValue(op)
                        : call(op);
            }
            case MONADIC_FORMULA -> {
                return !g.facts.isIntrinsic(p.sub.tag) && call(p.sub);
            }
            case CALL, DEPROCEDURING -> {
                Node id = Facts.strip(p.sub);
                if (id.attribute != Attribute.IDENTIFIER) {
                    return false;
                }
                // The standard procedures make their strings.
                return g.facts.isIntrinsic(id.tag)
                        ? !Facts.isModuleTag(id.tag) && JType.of(g.a68, p.type) == JType.ROW : call(id);
            }
            default -> {
                return false;
            }
        }
    }

    /** Whether the serial clause P yields a new value. */
    private boolean serial(Node p, Node whole) {
        if (p == null) {
            return false;
        }
        List<Node> phrases = new ArrayList<>();
        Facts.phrases(p, phrases);
        for (Node q : phrases) {
            if (q.attribute == Attribute.LABELED_UNIT || q.attribute == Attribute.EXIT_SYMBOL) {
                return false;
            }
        }
        return !phrases.isEmpty() && isNew(phrases.get(phrases.size() - 1), whole);
    }

    /** The IF_PART or ELIF part IFPART with the parts after it. */
    private boolean conditional(Node ifPart, Node whole) {
        Node then = ifPart.next;
        return serial(Gen.son(then, Attribute.SERIAL_CLAUSE), whole) && rest(then.next, whole, true);
    }

    /** The CASE_PART PART with the parts after it. */
    private boolean choice(Node part, Node whole) {
        Node in = part.next;
        List<Node> units = new ArrayList<>();
        List<Node[]> specified = new ArrayList<>();
        Facts.specifiedUnits(in.sub.next, specified);
        if (specified.isEmpty()) {
            Facts.arguments(in.sub.next, units);
        } else {
            specified.forEach(u -> units.add(u[1]));
        }
        return !units.isEmpty() && units.stream().allMatch(u -> isNew(u, whole)) && rest(in.next, whole, false);
    }

    /** What follows a THEN or IN part: nothing, which means SKIP, an ELSE or OUT part, or another choice. */
    private boolean rest(Node p, Node whole, boolean condition) {
        if (p == null) {
            return true;
        }
        return switch (p.attribute) {
            case FI_SYMBOL, ESAC_SYMBOL, CLOSE_SYMBOL -> true;
            case ELSE_PART, OUT_PART, CHOICE -> serial(Gen.son(p, Attribute.SERIAL_CLAUSE), whole);
            default -> p.sub != null && (condition ? conditional(p.sub, whole) : choice(p.sub, whole));
        };
    }

    /** Whether the variable T is declared in P. */
    private static boolean declares(Node p, Tag t) {
        for (Node q = p.sub; q != null; q = q.next) {
            if (q.attribute == Attribute.DEFINING_IDENTIFIER && q.tag == t || declares(q, t)) {
                return true;
            }
        }
        return false;
    }

    /** Whether the routine that ID denotes is known and yields a new value. */
    private boolean call(Node id) {
        Node text = g.facts.staticProc(id.tag);
        if (text == null || text.attribute != Attribute.ROUTINE_TEXT) {
            return false;
        }
        Boolean known = routines.get(text);
        if (known != null) {
            return known;
        }
        if (active.contains(text) || active.size() >= DEPTH) {
            return false;
        }
        active.add(text);
        Node unit = text.sub;
        while (unit.next != null) {
            unit = unit.next;
        }
        boolean result = isNew(unit, text);
        active.remove(text);
        // A false result can come from a routine that is being looked at.
        if (result || active.isEmpty()) {
            routines.put(text, result);
        }
        return result;
    }
}
