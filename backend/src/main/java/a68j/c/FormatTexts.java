// a68c C backend: format texts (-fformats).
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.List;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Tag;
import a68j.jvm.Facts;
import a68j.jvm.Gen;
import a68j.jvm.Gen.Routine;
import a68j.jvm.Gen.Unsupported;
import a68j.jvm.JType;

/**
 * Format texts, with -fformats. As in the JVM back end, a format text becomes
 * a call of {@code gfmt} or {@code gfmtd} of the module Genie_Formats, which
 * parses the text when the program runs.
 *
 * <p>Each dynamic part, such as k in {@code $n(k)d$}, is a function of its own
 * without parameters. The two procedures that {@code gfmtd} takes yield the
 * dynamic part with a given index; their environment is the frame of the
 * routine that the format text is in. So a dynamic part is elaborated each
 * time the format uses it.
 */
final class FormatTexts {
    private final CGen g;
    private int count;

    FormatTexts(CGen g) {
        this.g = g;
    }

    /** The FORMAT_TEXT P. */
    String formatText(Node p) {
        Facts.FormatParts parts = g.facts.formatParts(p);
        Tag gfmt = Facts.formatProcedure(p, parts);
        if (gfmt == null) {
            throw new Unsupported(p, "format text without access to Genie_Formats");
        }
        StringBuilder args = new StringBuilder("(mut, ").append(g.rows.string(parts.text()));
        if (parts.isDynamic()) {
            args.append(", ").append(procedure(parts.ints(), g.a68.modes.INT, p));
            args.append(", ").append(procedure(parts.formats(), g.a68.modes.FORMAT, p));
        }
        return g.temp(g.type(g.a68.modes.FORMAT, p), g.modules.function(gfmt, p) + args + ")");
    }

    /** The procedure that yields the value, of mode M, of the part with a given index from 1. */
    private String procedure(List<Node> parts, Moid m, Node at) {
        if (parts.isEmpty()) {
            return "0";  // never called
        }
        StringBuilder cases = new StringBuilder();
        Routine in = null;
        for (int i = 0; i < parts.size(); i++) {
            Routine r = g.routineFor(parts.get(i));
            in = r.parent;
            cases.append("  case ").append(i + 1).append(": return ").append(CGen.function(r)).append("(mut, env);\n");
        }
        String name = "format_parts_" + count++;
        g.define(name, CGen.declarator(g.type(m, at), name) + "(a68_mut *mut, a68_obj *env, int32_t i) {\n"
                + "  switch (i) {\n" + cases + "  }\n  return 0;\n}\n");
        return g.temp(JType.PROC, "a68_proc(mut, (void *)" + name + ", " + g.frame(in) + ")");
    }

    /**
     * The value of the function R of a dynamic part. A parameter of g that is
     * a clause yielding a row, as in {@code g(c | 6 | 7)}, is its only element.
     */
    String part(Routine r) {
        Moid m = Gen.mode(r.node);
        String v = g.unit(r.node);
        if (r.want == g.a68.modes.INT && m.attribute == Attribute.ROW_SYMBOL) {
            return g.temp(JType.INT, "a68_single_int(" + v + ", " + g.where(r.node) + ")");
        }
        return g.adjust(v, m, r.want, r.node);
    }
}
