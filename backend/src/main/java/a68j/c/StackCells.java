// a68c C backend: variables whose locations are on the C stack.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Collections;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Tag;
import a68j.jvm.Facts;
import a68j.jvm.JType;

/**
 * Locations on the C stack: no object in the heap may refer to the stack,
 * so the location of a variable can be there only if its name is never
 * stored. That holds for a variable that no inner routine uses, if every
 * applied occurrence of it is
 * <ul>
 * <li>dereferenced;
 * <li>the destination of a voided assignation;
 * <li>the left operand of a standard assigning operator that is voided or
 *     dereferenced;
 * <li>an argument or operand, without a coercion, of a procedure or operator
 *     that cannot change ({@link Facts#staticProc}), if the same holds for
 *     the parameter.
 * </ul>
 * Only variables for values of primitive modes, names and procedures are
 * considered. Those that are never arguments need no location at all
 * ({@link Facts#isDirect}).
 */
final class StackCells {
    private final CGen g;
    private final Set<Tag> variables = Collections.newSetFromMap(new IdentityHashMap<>());
    private final Set<Tag> parameters = Collections.newSetFromMap(new IdentityHashMap<>());
    /** The variables and parameters whose names may be stored. */
    private final Set<Tag> held = Collections.newSetFromMap(new IdentityHashMap<>());
    /** For a parameter: the variables and parameters that are arguments for it. */
    private final Map<Tag, List<Tag>> arguments = new IdentityHashMap<>();

    StackCells(CGen g) {
        this.g = g;
    }

    /** Whether the location of the variable T can be on the stack. */
    boolean contains(Tag t) {
        return variables.contains(t) && !held.contains(t);
    }

    /** Whether T is a parameter that may be the name of a location on the stack. */
    boolean isPlace(Tag t) {
        return parameters.contains(t) && !held.contains(t);
    }

    /** Analyse the program or module TOP. */
    void analyse(Node top) {
        walk(top);
        ArrayDeque<Tag> work = new ArrayDeque<>(held);
        for (Set<Tag> tags : List.of(variables, parameters, arguments.keySet())) {
            for (Tag t : tags) {
                if (g.facts.frameSlot(t) >= 0 && held.add(t)) {
                    work.add(t);
                }
            }
        }
        while (!work.isEmpty()) {
            for (Tag t : arguments.getOrDefault(work.poll(), List.of())) {
                if (held.add(t)) {
                    work.add(t);
                }
            }
        }
    }

    private void walk(Node p) {
        for (; p != null; p = p.next) {
            visit(p);
        }
    }

    private void visit(Node p) {
        switch (p.attribute) {
            case VARIABLE_DECLARATION, PROCEDURE_VARIABLE_DECLARATION -> {
                List<Node> defs = new ArrayList<>();
                Facts.definitions(p, defs);
                for (Node d : defs) {
                    if (isSimpleName(d.tag.type) && d.tag.heap != Attribute.STATIC_SYMBOL && Facts.cellAtEntry(d.tag)) {
                        variables.add(d.tag);
                    }
                }
                walk(p.sub);
            }
            case ROUTINE_TEXT -> {
                for (Tag t : Facts.parameters(p)) {
                    if (isSimpleName(t.type)) {
                        parameters.add(t);
                    }
                }
                walk(p.sub);
            }
            case DEREFERENCING -> {
                Node s = Facts.strip(p.sub);
                if (isAssigning(s)) {
                    place(s);
                } else if (s.attribute != Attribute.IDENTIFIER) {
                    walk(p.sub);
                }
            }
            case VOIDING -> {
                Node s = Facts.strip(p.sub);
                if (s.attribute == Attribute.ASSIGNATION || isAssigning(s)) {
                    place(s);
                } else {
                    walk(p.sub);
                }
            }
            case CALL -> {
                Node primary = Facts.strip(p.sub);
                List<Node> args = new ArrayList<>();
                Facts.arguments(p.sub.next, args);
                if (primary.attribute != Attribute.IDENTIFIER || !passed(primary.tag, args)) {
                    walk(p.sub);
                }
            }
            case FORMULA -> {
                Node op = p.sub.next;
                if (op == null || !passed(op.tag, List.of(p.sub, op.next))) {
                    walk(p.sub);
                }
            }
            case MONADIC_FORMULA -> {
                if (p.sub.next == null || !passed(p.sub.tag, List.of(p.sub.next))) {
                    walk(p.sub);
                }
            }
            case IDENTIFIER -> {
                // The node of a parameter is its declaration.
                if (p.tag != null && p.tag.node != p) {
                    held.add(p.tag);
                }
                walk(p.sub);
            }
            default -> walk(p.sub);
        }
    }

    private boolean isAssigning(Node p) {
        return p.attribute == Attribute.FORMULA && g.facts.assigningOperator(p) != null;
    }

    /** The ASSIGNATION or assigning FORMULA P, whose value is not used as a name. */
    private void place(Node p) {
        if (Facts.strip(p.sub).attribute != Attribute.IDENTIFIER) {
            visit(p.sub);
        }
        walk(p.sub.next.next);
    }

    /** Visit the ARGS for the procedure or operator T, if its parameters are known. */
    private boolean passed(Tag t, List<Node> args) {
        Node text = g.facts.staticProc(t);
        if (text == null) {
            return false;
        }
        List<Tag> params = Facts.parameters(text);
        if (params.size() != args.size()) {
            return false;
        }
        for (int i = 0; i < args.size(); i++) {
            Node s = Facts.strip(args.get(i));
            if (s.attribute == Attribute.IDENTIFIER && s.tag != null) {
                arguments.computeIfAbsent(params.get(i), k -> new ArrayList<>()).add(s.tag);
            } else {
                visit(args.get(i));
            }
        }
        return true;
    }

    /** Whether M is REF to a primitive mode, a name or a procedure. */
    private boolean isSimpleName(Moid m) {
        m = JType.base(m);
        if (m == null || m.attribute != Attribute.REF_SYMBOL) {
            return false;
        }
        JType t = JType.of(g.a68, m.sub);
        return t.isPrimitive() || t == JType.REF || t == JType.PROC;
    }
}
