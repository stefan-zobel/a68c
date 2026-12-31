// a68c C backend: rows and strings.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.ArrayList;
import java.util.IdentityHashMap;
import java.util.Iterator;
import java.util.List;
import java.util.Map;
import java.util.stream.Collectors;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Pack;
import a68j.front.Tag;
import a68j.jvm.Facts;
import a68j.jvm.Gen;
import a68j.jvm.Gen.Unsupported;
import a68j.jvm.JType;

/** Rows: generators, displays, slices and selections. */
final class Rows {
    /** A68_MAX_DIMS in the runtime. */
    static final int MAX_DIMS = 8;

    private final CGen g;
    /** The C variables with the place and the bounds of the rows that the current loops keep. */
    private final Map<Tag, String> kept = new IdentityHashMap<>();
    /** The rows on the stack whose bounds the compiler knows. */
    private final Map<Tag, Fixed> fixed = new IdentityHashMap<>();

    /** The C variable with the place of the first element, and the bounds. */
    private record Fixed(String first, String lwb, String upb) { }

    Rows(CGen g) {
        this.g = g;
    }

    // ------------------------------------------------------------------
    // Modes.
    // ------------------------------------------------------------------

    /** The row mode M without FLEX; null for STRING. */
    private Moid rigid(Moid m) {
        m = JType.base(m);
        if (m == g.a68.modes.STRING) {
            return null;
        }
        return m.attribute == Attribute.FLEX_SYMBOL ? JType.base(m.sub) : m;
    }

    int dims(Moid m) {
        Moid r = rigid(m);
        return r == null ? 1 : r.dim;
    }

    Moid elementMode(Moid m) {
        Moid r = rigid(m);
        return r == null ? g.a68.modes.CHAR : JType.base(r.sub);
    }

    boolean isFlexible(Moid m) {
        m = JType.base(m);
        return m == g.a68.modes.STRING || m.attribute == Attribute.FLEX_SYMBOL;
    }

    // ------------------------------------------------------------------
    // Generators.
    // ------------------------------------------------------------------

    /**
     * Elaborate the bounds in DECLARER (null for none) for a value of mode
     * M: pairs of C values in the order in which {@link #initial} takes them.
     */
    List<String[]> bounds(Node declarer, Moid m, Node at) {
        if (declarer == null || !JType.base(m).hasRows) {
            return List.of();
        }
        List<Node[]> nodes = g.facts.declarerBounds(declarer, m);
        if (nodes == null) {
            throw new Unsupported(at, "bounds of this declarer");
        }
        List<String[]> out = new ArrayList<>();
        Map<Node[], String[]> known = new IdentityHashMap<>();
        for (Node[] b : nodes) {
            // A declarer that several fields share is elaborated once.
            String[] pair = known.get(b);
            if (pair == null) {
                pair = new String[] {b[0] == null ? "1" : g.unit(b[0]), b[1] == null ? "0" : g.unit(b[1])};
                known.put(b, pair);
            }
            out.add(pair);
        }
        return out;
    }

    /** Check that the row V has the BOUNDS of a declarer. */
    void checkBounds(String v, List<String[]> bounds, Node at) {
        g.line("a68_check_bounds(" + v + ", (const int64_t[]){" + bounds.stream()
                .map(b -> b[0] + ", " + b[1]).collect(Collectors.joining(", ")) + "}, " + g.where(at) + ");");
    }

    private static final String[] EMPTY = {"1", "0"};

    /** The initial value of a location of mode M whose rows have BOUNDS, or are empty when there are no more. */
    String initial(Moid m, Iterator<String[]> bounds, Node at) {
        JType t = g.type(m, at);
        if (t == JType.ROW) {
            List<String> pairs = new ArrayList<>();
            for (int k = 0; k < dims(m); k++) {
                String[] b = bounds.hasNext() ? bounds.next() : EMPTY;
                pairs.add(b[0] + ", " + b[1]);
            }
            String r = g.temp(t, "a68_make_row(mut, &" + g.elements(m, at) + ", " + dims(m) + ", (const int64_t[]){"
                    + String.join(", ", pairs) + "})");
            Moid e = elementMode(m);
            if (CGen.isPart(g.type(e, at))) {
                String i = g.name();
                g.open("for (int64_t " + i + " = 0; " + i + " < a68_elems(" + r + "); " + i + "++) {");
                String v = initial(e, bounds, at);
                g.line("a68_elem_store(mut, " + r + ", " + i + ", " + v + ");");
                g.close("}");
            }
            return r;
        }
        if (t == JType.UNION && JType.base(m).hasRows) {
            return g.temp(t, "a68_new(mut, &a68_no_value)");
        }
        if (!JType.base(m).hasRows && (t == JType.STRUCT || t == JType.UNION)) {
            return g.zero(m, at);
        }
        if (t != JType.STRUCT) {
            return g.skip(m, at);
        }
        String s = g.skip(m, at);
        int i = 0;
        for (Pack f = JType.base(m).pack; f != null; f = f.next, i++) {
            if (CGen.isPart(g.type(f.type, at))) {
                String v = initial(f.type, bounds, at);
                g.line("a68_store(mut, " + s + ", &" + s + "->s[" + i + "], " + v + ");");
            }
        }
        return s;
    }

    /**
     * The row of the variable T with values of mode M, the bounds B and ROOM
     * for its elements on the stack (see {@link StackRows}). If its first
     * value SOURCE is a display, the values of the units become the
     * elements; returns whether the variable has its first value.
     */
    boolean onStack(Tag t, Moid m, String[] b, int room, Node source, Node at) {
        Moid e = elementMode(m);
        JType et = g.type(e, at);
        List<String> values = null;
        if (source != null && Facts.isFresh(source) && isDisplay(source)) {
            values = new ArrayList<>();
            List<Node> units = new ArrayList<>();
            Facts.arguments(collateral(source).sub, units);
            for (Node u : units) {
                values.add(g.adjust(g.unit(u), Gen.mode(u), e, u));
            }
            g.line("a68_check_count(" + b[0] + ", " + b[1] + ", " + values.size() + ", " + g.where(at) + ");");
        }
        int size = g.stackRows.size(m);
        String place = g.name();
        g.line("_Alignas(16) char " + place + "[A68_ROW_PLACE(" + room + ", " + size + ")];");
        g.store(t, "a68_row_at(mut, " + place + ", " + room + ", &" + g.elements(m, at) + ", " + size + ", "
                + b[0] + ", " + b[1] + ")", at);
        if (g.stackRows.isFixed(t, b)) {
            fixed.put(t, new Fixed(g.name(), b[0], b[1]));
            g.line("char *const " + fixed.get(t).first + " = A68_ROW_FIRST(" + place + ");");
        }
        if (values == null) {
            return source == null && (at.next == null || at.next.attribute != Attribute.ASSIGN_SYMBOL);
        }
        for (int i = 0; i < values.size(); i++) {
            g.line(elementPlace(g.variable(t), String.valueOf(i), et) + " = " + values.get(i) + ";");
        }
        return true;
    }

    /** The COLLATERAL_CLAUSE that the unit P is, or null. */
    private static Node collateral(Node p) {
        while (p.attribute != Attribute.COLLATERAL_CLAUSE) {
            if (p.sub == null || p.sub.next != null) {
                return null;
            }
            p = p.sub;
        }
        return p;
    }

    private boolean isDisplay(Node p) {
        Node c = collateral(p);
        if (c == null || JType.of(g.a68, c.type) != JType.ROW || dims(c.type) != 1) {
            return false;
        }
        List<Node> units = new ArrayList<>();
        Facts.arguments(c.sub, units);
        return !units.isEmpty();
    }

    // ------------------------------------------------------------------
    // Displays.
    // ------------------------------------------------------------------

    String string(String text) {
        int[] c = text.codePoints().toArray();
        return g.temp(JType.ROW, c.length == 0 ? "a68_string(mut, 0, 0)"
                : "a68_string(mut, (const int32_t[]){" + java.util.Arrays.stream(c).mapToObj(Integer::toString)
                        .collect(Collectors.joining(", ")) + "}, " + c.length + ")");
    }

    /** The row of the values of UNITS. */
    String display(Node p, List<Node> units) {
        Moid m = p.type;
        if (units.isEmpty()) {
            return g.skip(m, p);
        }
        if (dims(m) > 1) {
            // Rows with one dimension less, whose elements are copied.
            List<String> rows = new ArrayList<>();
            for (Node u : units) {
                rows.add(g.unit(u));
            }
            return g.temp(JType.ROW, "a68_row_of_rows(mut, &" + g.elements(m, p) + ", " + rows.size()
                    + ", (a68_obj *[]){" + String.join(", ", rows) + "}, " + g.where(p) + ")");
        }
        Moid e = elementMode(m);
        List<String> values = new ArrayList<>();
        boolean straightened = false;
        for (Node u : units) {
            if (g.straightening.expect(u)) {
                straightened = true;
                values.add(g.straightening.own(g.unit(u)));
            } else {
                values.add(g.own(g.adjust(g.unit(u), Gen.mode(u), e, u), u, e));
            }
        }
        return straightened ? g.straightening.join(values, m, p) : vector(m, values, p);
    }

    /** A new row [1 : n] of mode M with the n VALUES, which nothing else holds. */
    private String vector(Moid m, List<String> values, Node at) {
        JType t = g.type(elementMode(m), at);
        String r = g.temp(JType.ROW, "a68_make_row(mut, &" + g.elements(m, at) + ", 1, (const int64_t[]){1, "
                + values.size() + "})");
        for (int i = 0; i < values.size(); i++) {
            g.line(t.isPrimitive() ? elementPlace(r, String.valueOf(i), t) + " = " + values.get(i) + ";"
                    : "a68_elem_store(mut, " + r + ", " + i + ", " + values.get(i) + ");");
        }
        return r;
    }

    // ------------------------------------------------------------------
    // Slices.
    // ------------------------------------------------------------------

    /**
     * On entry of the loop clause LOOP: keep the place and the bounds of the
     * rows that it subscripts and cannot change in C variables, which the C
     * compiler need not load again in each round. Returns the rows for
     * {@link #forget}.
     */
    List<Tag> keep(Node loop) {
        List<Tag> rows = new ArrayList<>();
        for (Tag t : g.facts.unchangedRows(loop)) {
            if (kept.containsKey(t) || fixed.containsKey(t) || !g.isLocal(t)) {
                continue;
            }
            String v = g.name();
            Moid m = JType.base(t.type);
            g.line("const a68_kept_row " + v + " = a68_keep(" + g.load(t, loop) + ");");
            g.type(elementMode(t.variable ? JType.base(m.sub) : m), loop);
            kept.put(t, v);
            rows.add(t);
        }
        return rows;
    }

    /** At the end of the loop clause. */
    void forget(List<Tag> rows) {
        rows.forEach(kept::remove);
    }

    /**
     * The bound LWB or UPB, or the number of elements for ELEMS, of the row
     * that is the operand ARG, or null if the compiler does not know it.
     */
    String knownBound(String operator, Node arg) {
        Node s = arg;
        while (s.attribute != Attribute.UNITING && s.sub != null && s.sub.next == null) {
            s = s.sub;
        }
        if (s.attribute != Attribute.UNITING || Facts.strip(s.sub).attribute != Attribute.DEREFERENCING) {
            return null;
        }
        Fixed f = fixed.get(Facts.strip(Facts.strip(s.sub).sub).tag);
        if (f == null) {
            return null;
        }
        return switch (operator) {
            case "LWB" -> f.lwb;
            case "UPB" -> f.upb;
            case "ELEMS" -> String.valueOf(Math.max(0, Long.parseLong(f.upb) - Long.parseLong(f.lwb) + 1));
            default -> null;
        };
    }

    /**
     * The place of the element, of type T, that the SLICE P selects from a
     * row that is fixed or that a loop keeps, or null for any other row. The
     * subscript is evaluated and checked here.
     */
    private String keptPlace(Node p, JType t) {
        Node primary = Facts.strip(p.sub);
        boolean identifier = primary.attribute == Attribute.IDENTIFIER;
        Fixed f = identifier ? fixed.get(primary.tag) : null;
        String row = identifier ? kept.get(primary.tag) : null;
        if (f == null && row == null) {
            return null;
        }
        List<Node> subs = new ArrayList<>();
        Facts.subscripts(p.sub.next, subs);
        String sub = g.unit(subs.get(0));
        String place = g.name();
        String c = CGen.ctype(t);
        if (f != null) {
            g.line(c + " *" + place + " = (" + c + " *)a68_fixed_elem(" + f.first + ", " + f.lwb + ", " + f.upb + ", "
                    + sub + ", sizeof(" + c + "), " + g.where(p) + ");");
            return "*" + place;
        }
        g.line(c + " *" + place + " = (" + c + " *)a68_kept_elem(" + row + ", " + g.load(primary.tag, p) + ", " + sub + ", sizeof(" + c + "), " + g.where(p) + ");");
        return "*" + place;
    }

    static String elementPlace(String row, String index, JType t) {
        int size = t == JType.LONG || t == JType.DOUBLE || !t.isPrimitive() ? 8 : 4;
        return CGen.place(t, "a68_elem_at(" + row + ", " + index + ", " + size + ")");
    }

    private boolean isName(Node p) {
        return JType.of(g.a68, Gen.mode(p)) == JType.REF;
    }

    /**
     * Whether P selects an element through the name of a row, so that it yields
     * the name of the element. An element of a row that is a value can be a
     * name as well, but that one is stored in the row.
     */
    boolean isElementOfName(Node p) {
        return p.attribute == Attribute.SLICE && isName(p.sub) && g.facts.isElement(p);
    }

    /** The mode of the row that PRIMARY yields or refers to. */
    private Moid rowMode(Node primary) {
        Moid m = JType.base(Gen.mode(primary));
        return m.attribute == Attribute.REF_SYMBOL ? JType.base(m.sub) : m;
    }

    /** P without wrappers and parentheses around a unit of the same mode, as in (x OF p)[i]. */
    static Node inner(Node p) {
        Node s = Facts.strip(p);
        while (s.attribute == Attribute.ENCLOSED_CLAUSE || s.attribute == Attribute.CLOSED_CLAUSE) {
            Node unit = s.sub;
            if (s.attribute == Attribute.CLOSED_CLAUSE) {
                List<Node> phrases = new ArrayList<>();
                Facts.phrases(Gen.son(s, Attribute.SERIAL_CLAUSE), phrases);
                unit = phrases.get(0);
                if (phrases.size() != 1 || unit.attribute != Attribute.UNIT) {
                    return s;
                }
            }
            if (JType.base(Gen.mode(unit)) != JType.base(Gen.mode(p))) {
                return s;
            }
            s = Facts.strip(unit);
        }
        return s;
    }

    /** The row that PRIMARY yields or refers to. */
    private String row(Node primary, Node at) {
        if (isName(primary)) {
            // A field or an element that is a row needs no name of its own.
            Node s = inner(primary);
            if (g.units.isFieldOfName(s)) {
                return g.units.field(s, rowMode(primary));
            }
            if (isElementOfName(s)) {
                return element(s, rowMode(primary));
            }
        }
        String v = g.unit(primary);
        g.type(rowMode(primary), at);
        return isName(primary) ? g.units.value(v, primary, rowMode(primary), at) : v;
    }

    /** The index of the element that the SLICE P selects from ROW. */
    private String index(Node p, String row) {
        List<Node> subs = new ArrayList<>();
        Facts.subscripts(p.sub.next, subs);
        List<String> parts = new ArrayList<>();
        for (int k = 0; k < subs.size(); k++) {
            String sub = g.unit(subs.get(k));
            parts.add(g.int64("a68_index(" + row + ", " + k + ", " + sub + ", " + g.where(p) + ")"));
        }
        return parts.size() == 1 ? parts.get(0) : g.int64(String.join(" + ", parts));
    }

    /** The value of the element, of mode M, that the SLICE P selects. */
    String element(Node p, Moid m) {
        JType t = g.type(m, p);
        String place = keptPlace(p, t);
        if (place != null) {
            return g.temp(t, place);
        }
        String r = row(p.sub, p);
        return g.temp(t, elementPlace(r, index(p, r), t));
    }

    /** The place of the element, of type T, that the SLICE P selects; the row and the index are evaluated here. */
    String place(Node p, JType t) {
        String place = keptPlace(p, t);
        if (place != null) {
            return place;
        }
        String r = row(p.sub, p);
        return elementPlace(r, index(p, r), t);
    }

    /** a[i] := e without making the name of the element. */
    void assignElement(Node p, Node source, Node at) {
        Moid e = elementMode(rowMode(p.sub));
        JType t = g.type(e, at);
        String place = keptPlace(p, t);
        if (place != null) {
            g.line(place + " = " + g.unit(source) + ";");
            return;
        }
        String r = row(p.sub, p);
        String i = index(p, r);
        String v = g.unit(source);
        switch (t) {
            case STRUCT -> g.line("a68_assign_struct(mut, " + elementPlace(r, i, t) + ", " + v + ");");
            case ROW -> {
                if (isFlexible(e)) {
                    v = g.own(v, source, Gen.mode(source));
                    g.line("a68_elem_store(mut, " + r + ", " + i + ", " + v + ");");
                } else {
                    assign(g.temp(t, elementPlace(r, i, t)), v, source, e, at);
                }
            }
            case BOOL, INT, LONG, FLOAT, DOUBLE -> g.line(elementPlace(r, i, t) + " = " + v + ";");
            default -> g.line("a68_elem_store(mut, " + r + ", " + i + ", "
                    + g.own(v, source, Gen.mode(source)) + ");");
        }
    }

    /** Store the elements of the row FROM, the value of SOURCE, in those of TO; both of mode M. */
    void assign(String to, String from, Node source, Moid m, Node at) {
        g.line((g.newValues.isNew(source) ? "a68_assign_row" : "a68_assign_shared_row") + "(mut, " + to + ", " + from + ", &" + g.elements(m, at) + ", " + g.where(at) + ");");
    }

    String slice(Node p) {
        Node primary = p.sub;
        if (!g.facts.isElement(p)) {
            return trimmed(p);
        }
        if (!isName(primary)) {
            return element(p, p.type);
        }
        Moid e = elementMode(rowMode(primary));
        if (g.type(e, p) == JType.STRUCT) {
            return element(p, e);
        }
        String r = row(primary, p);
        return g.temp(JType.REF, "a68_elem_ref(mut, " + r + ", " + index(p, r) + ")");
    }

    private String trimmed(Node p) {
        String r = row(p.sub, p);
        List<Node> items = new ArrayList<>();
        Facts.indexerItems(p.sub.next, items);
        String t = g.name();
        g.line("a68_trim " + t + ";");
        g.line("a68_trim_start(&" + t + ", " + r + ");");
        for (Node q : items) {
            if (q.attribute == Attribute.UNIT) {
                String sub = g.unit(q);
                g.line("a68_trim_sub(&" + t + ", " + sub + ", " + g.where(q) + ");");
            } else {
                trimmer(t, q);
            }
        }
        String v = g.temp(JType.ROW, "a68_trim_end(mut, &" + t + ")");
        return isName(p.sub) ? g.temp(JType.REF, "a68_location(mut, " + v + ")") : v;
    }

    /** [lower] : [upper] [AT at], or an empty trimmer. */
    private void trimmer(String t, Node p) {
        String lower = "0";
        String upper = "0";
        String at = "0";
        List<String> flags = new ArrayList<>();
        boolean colon = false;
        for (Node q = p.sub; q != null; q = q.next) {
            switch (q.attribute) {
                case COLON_SYMBOL -> colon = true;
                case AT_SYMBOL -> {
                    q = q.next;
                    at = g.unit(q);
                    flags.add("A68_AT");
                }
                case UNIT -> {
                    if (colon) {
                        upper = g.unit(q);
                        flags.add("A68_UPPER");
                    } else {
                        lower = g.unit(q);
                        flags.add("A68_LOWER");
                    }
                }
                default -> { }
            }
        }
        if (p.sub != null) {
            flags.add("A68_REVISED");
        }
        g.line("a68_trim_bounds(&" + t + ", " + (flags.isEmpty() ? "0" : String.join(" | ", flags)) + ", " + lower
                + ", " + upper + ", " + at + ", " + g.where(p) + ");");
    }

    // ------------------------------------------------------------------
    // Selections and coercions.
    // ------------------------------------------------------------------

    /** The row of the fields that the SELECTION P selects from a row of structures. */
    String selection(Node p) {
        Node secondary = p.sub.next;
        String field = Gen.son(p.sub, Attribute.FIELD_IDENTIFIER).info.symbol;
        int i = 0;
        for (Pack f = elementMode(rowMode(secondary)).pack; !field.equals(f.text); f = f.next) {
            i++;
        }
        String v = g.temp(JType.ROW, "a68_select_row(mut, " + row(secondary, p) + ", " + i + ")");
        return isName(secondary) ? g.temp(JType.REF, "a68_location(mut, " + v + ")") : v;
    }

    String rowing(Node p) {
        Node s = p.sub;
        boolean name = JType.of(g.a68, p.type) == JType.REF;
        Moid target = name ? JType.base(p.type).sub : p.type;
        g.type(target, p);
        if (!name && g.straightening.expect(s)) {
            return g.straightening.join(List.of(g.straightening.own(g.unit(s))), target, p);
        }
        String v = g.unit(s);
        if (dims(target) > 1) {
            return g.temp(name ? JType.REF : JType.ROW, "a68_add_dim" + (name ? "_name" : "") + "(mut, " + v + ")");
        }
        if (name) {
            boolean struct = g.type(elementMode(target), p) == JType.STRUCT;
            return g.temp(JType.REF, "a68_row_name(mut, " + v + ", " + (struct ? 1 : 0) + ")");
        }
        Moid e = elementMode(target);
        return vector(target, List.of(g.own(g.adjust(v, s.type, e, s), s, e)), p);
    }
}
