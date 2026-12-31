// a68c C backend: calls that leave arguments out.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Pack;
import a68j.jvm.Facts;
import a68j.jvm.Gen;
import a68j.jvm.JType;

/**
 * Partial parametrization: a call that leaves arguments out, {@code f (3, )},
 * yields a procedure of the missing parameters. It is evaluated as by the JVM
 * back end: the procedure first, then the given arguments from left to right,
 * copied as for an ordinary call.
 *
 * <p>The environment of the new procedure is an object with the procedure f in
 * its first slot and the given arguments in the others. Its function takes the
 * missing arguments and calls f with all of them. Calls of the same shape
 * share the function and the descriptor of the environment.
 */
final class PartialCalls {
    private final CGen g;
    /** The number of the function for a shape. */
    private final Map<String, Integer> shapes = new HashMap<>();

    PartialCalls(CGen g) {
        this.g = g;
    }

    /** The CALL P of the procedure PRIMARY, with at least one empty argument. */
    String call(Node primary, Node p) {
        Moid mode = JType.base(primary.type);
        List<Node> slots = new ArrayList<>();
        Facts.argumentSlots(primary.next, slots);
        JType result = g.type(mode.sub, p);
        String proc = g.unit(primary);
        StringBuilder types = new StringBuilder();
        StringBuilder parameters = new StringBuilder();
        StringBuilder values = new StringBuilder();
        List<String> given = new ArrayList<>();
        List<Integer> pointers = new ArrayList<>(List.of(0));
        Pack z = mode.pack;
        for (int i = 0; i < slots.size(); i++, z = z.next) {
            Node a = slots.get(i);
            JType t = g.type(z.type, p);
            types.append(", ").append(CGen.ctype(t));
            if (a == null) {
                parameters.append(", ").append(CGen.declarator(t, "x" + i));
                values.append(", x").append(i);
                continue;
            }
            String v = g.copy(g.adjust(g.unit(a), Gen.mode(a), z.type, a), a, z.type);
            given.add(CGen.member(t) + " = " + v);
            if (!t.isPrimitive()) {
                pointers.add(given.size());
            }
            values.append(", env->s[").append(given.size()).append("].").append(CGen.member(t));
        }
        int n = shape(result, types.toString(), parameters.toString(), values.toString(), given.size() + 1, pointers);
        String env = g.temp(JType.PROC, "a68_new(mut, &partial_env_" + n + ")");
        // Nothing is allocated before the slots are filled: no write barrier.
        g.line(env + "->s[0].p = " + proc + ";");
        for (int i = 0; i < given.size(); i++) {
            g.line(env + "->s[" + (i + 1) + "]." + given.get(i) + ";");
        }
        return g.temp(JType.PROC, "a68_proc(mut, (void *)partial_" + n + ", " + env + ")");
    }

    private int shape(JType result, String types, String parameters, String values, int slots,
            List<Integer> pointers) {
        String text = "(a68_mut *mut, a68_obj *env" + parameters + ") {\n"
                + "  a68_obj *proc = a68_callee(env->s[0].p);\n"
                + "  " + (result == JType.VOID ? "" : "return ")
                + "((" + CGen.ctype(result) + " (*)(a68_mut *, a68_obj *" + types + "))proc->s[0].p)"
                + "(mut, proc->s[1].p" + values + ");\n}\n";
        Integer known = shapes.get(CGen.ctype(result) + text);
        if (known != null) {
            return known;
        }
        int n = shapes.size();
        shapes.put(CGen.ctype(result) + text, n);
        g.describe("partial_env_" + n, slots, pointers, List.of(), List.of());
        g.define("partial_" + n, CGen.declarator(result, "partial_" + n) + text);
        return n;
    }
}
