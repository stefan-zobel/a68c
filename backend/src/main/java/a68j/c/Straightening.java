// a68c C backend: structures and rows of rows as items of the transput.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.Collections;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Pack;
import a68j.jvm.Facts;
import a68j.jvm.Gen.Unsupported;
import a68j.jvm.JType;

/**
 * With -fformats a structure or a row of rows can be an item of print and
 * printf, and the name of one an item of read and readf. Its parts, the
 * fields and the elements in the order of their subscripts, become items of
 * their own, as in the JVM back end (GenCoercions#uniting).
 *
 * <p>For each mode there is a C function that stores the parts, united, in a
 * row of items, and yields their number. It is called twice: first without a
 * row, to count them. The parts are taken when the item is evaluated, before
 * the items that follow it.
 */
final class Straightening {
    private final CGen g;
    /** The functions by the union of the items and the mode of the item. */
    private final Map<Moid, Map<Moid, String>> functions = new IdentityHashMap<>();
    private final Set<Node> expected = Collections.newSetFromMap(new IdentityHashMap<>());
    private int count;

    Straightening(CGen g) {
        this.g = g;
    }

    /**
     * Whether the item U can be one whose parts are items. It may be a clause,
     * as in {@code print ((b | point | 0))}; then the program finds out when it
     * runs.
     */
    boolean expect(Node u) {
        List<Node> found = g.facts.spreads(u);
        expected.addAll(found);
        return !found.isEmpty();
    }

    /** The item V, for which {@link #expect} holds, for a new row of items. */
    String own(String v) {
        return g.temp(JType.UNION, "a68_own_item(mut, " + v + ")");
    }

    /** The row, of mode M, of the ITEMS and the parts of those that are straightened. */
    String join(List<String> items, Moid m, Node at) {
        return g.temp(JType.ROW, "a68_join_items(mut, &" + g.elements(m, at) + ", " + items.size()
                + ", (a68_obj *[]){" + String.join(", ", items) + "})");
    }

    /** The parts of the item P, a UNITING for which {@link Facts#isSpread} holds. */
    String item(Node p) {
        if (!expected.contains(p)) {
            throw new Unsupported(p, "straightening of a value that is no item");
        }
        Moid union = JType.base(p.type);
        Moid m = JType.base(p.sub.type);
        String v = g.unit(p.sub);
        String f = functions.computeIfAbsent(union, k -> new IdentityHashMap<>()).get(m);
        if (f == null) {
            f = "straighten_" + count++;
            functions.get(union).put(m, f);
            StringBuilder b = new StringBuilder();
            if (m.attribute == Attribute.REF_SYMBOL) {
                name(b, "v", JType.base(m.sub), union, p, "  ");
            } else {
                value(b, "v", m, union, p, "  ");
            }
            g.define(f, "int64_t " + f + "(a68_mut *mut, a68_obj *items, a68_obj *v, const char *file, int line) {\n"
                    + "  int64_t n = 0;\n" + b + "  return n;\n}\n");
        }
        String n = g.int64(f + "(mut, 0, " + v + ", " + g.where(p) + ")");
        String r = g.temp(JType.ROW, "a68_make_row(mut, &a68_pointers, 1, (const int64_t[]){1, " + n + "})");
        g.line(f + "(mut, " + r + ", " + v + ", " + g.where(p) + ");");
        String item = g.temp(JType.UNION, "a68_new(mut, &a68_parts)");
        // Nothing was allocated since the object: no write barrier.
        g.line(item + "->s[0].p = " + r + ";");
        return item;
    }

    /** Add the parts of the value V of mode M. */
    private void value(StringBuilder b, String v, Moid m, Moid union, Node at, String in) {
        m = JType.base(m);
        JType t = g.type(m, at);
        if (g.facts.isMember(m, union)) {
            leaf(b, m, switch (t) {
                case STRUCT -> "a68_copy_struct(mut, " + v + ")";
                case ROW -> "a68_copy_row(mut, " + v + ", &" + g.elements(m, at) + ")";
                case UNION -> "a68_copy_union(mut, " + v + ")";
                default -> v;
            }, at, in);
        } else if (m.attribute == Attribute.REF_SYMBOL) {
            name(b, v, JType.base(m.sub), union, at, in);
        } else if (m.attribute == Attribute.STRUCT_SYMBOL) {
            int i = 0;
            for (Pack f = m.pack; f != null; f = f.next, i++) {
                JType ft = g.type(f.type, at);
                String x = v + "->s[" + i + "]." + CGen.member(ft);
                value(b, ft == JType.STRUCT ? "((a68_obj *)" + x + ")" : x, f.type, union, at, in);
            }
        } else {
            Moid e = g.rows.elementMode(m);
            JType et = g.type(e, at);
            String i = loop(b, v, in);
            String x = g.name();
            b.append(in).append("  ").append(CGen.declarator(et, x)).append(" = ")
                    .append(Rows.elementPlace(v, i, et)).append(";\n");
            value(b, x, e, union, at, in + "  ");
            b.append(in).append("}\n");
        }
    }

    /** Add the names of the parts of what the name V refers to, a value of mode M. */
    private void name(StringBuilder b, String v, Moid m, Moid union, Node at, String in) {
        Moid member = g.facts.nameMember(m, union);
        if (member != null) {
            leaf(b, member, v, at, in);
            return;
        }
        // The expression V can make a new name: it is evaluated once.
        String x = g.name();
        if (m.attribute == Attribute.STRUCT_SYMBOL) {
            b.append(in).append("a68_obj *").append(x).append(" = a68_check(").append(v).append(", file, line);\n");
            int i = 0;
            for (Pack f = m.pack; f != null; f = f.next, i++) {
                name(b, g.type(f.type, at) == JType.STRUCT ? x + "->s[" + i + "].p"
                        : "a68_field(mut, " + x + ", " + i + ")", JType.base(f.type), union, at, in);
            }
            return;
        }
        b.append(in).append("a68_obj *").append(x).append(" = *(a68_obj **)a68_at(").append(v)
                .append(", file, line);\n");
        Moid e = g.rows.elementMode(m);
        String i = loop(b, x, in);
        name(b, g.type(e, at) == JType.STRUCT ? Rows.elementPlace(x, i, JType.STRUCT)
                : "a68_elem_ref(mut, " + x + ", " + i + ")", e, union, at, in + "  ");
        b.append(in).append("}\n");
    }

    /** Begin a loop over the elements of the row V; yields the index of the element. */
    private String loop(StringBuilder b, String v, String in) {
        String k = g.name();
        String i = g.name();
        b.append(in).append("for (int64_t ").append(k).append(" = 0; ").append(k).append(" < a68_elems(").append(v)
                .append("); ").append(k).append("++) {\n");
        b.append(in).append("  int64_t ").append(i).append(" = a68_nth_index(").append(v).append(", ").append(k)
                .append(");\n");
        return i;
    }

    /** Add the item V of mode M, a member of the union; it is only evaluated when there is a row of items. */
    private void leaf(StringBuilder b, Moid m, String v, Node at, String in) {
        JType t = g.type(m, at);
        b.append(in).append("if (items) {\n");
        String u = g.name();
        if (t == JType.UNION) {
            b.append(in).append("  a68_obj *").append(u).append(" = ").append(v).append(";\n");
        } else {
            String x = g.name();
            b.append(in).append("  ").append(CGen.declarator(t, x)).append(" = ").append(v).append(";\n");
            b.append(in).append("  a68_obj *").append(u).append(" = a68_new(mut, &").append(g.united(m, at))
                    .append(");\n");
            // Nothing was allocated since the object: no write barrier.
            b.append(in).append("  ").append(u).append("->s[0].").append(CGen.member(t)).append(" = ").append(x)
                    .append(";\n");
        }
        b.append(in).append("  a68_elem_store(mut, items, n, ").append(u).append(");\n");
        b.append(in).append("}\n").append(in).append("n++;\n");
    }
}
