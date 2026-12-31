// a68c C backend: units and coercions.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.ArrayList;
import java.util.List;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Pack;
import a68j.front.Tag;
import a68j.jvm.Facts;
import a68j.jvm.Gen;
import a68j.jvm.Gen.Routine;
import a68j.jvm.Gen.Unsupported;
import a68j.jvm.JType;

/** Units and coercions. */
final class Units {
    private final CGen g;

    Units(CGen g) {
        this.g = g;
    }

    String denotation(Node p) {
        Object v = g.facts.denotationValue(p);
        if (JType.of(g.a68, p.type) == JType.ROW) {
            return g.rows.string((String) v);
        }
        return v == null ? null : CGen.constant(v);
    }

    String identifier(Node p) {
        Tag t = p.tag;
        String v = g.facts.isIntrinsic(t) ? g.operators.identifier(p) : g.load(t, p);
        return g.adjust(v, t.type, p.type, p);
    }

    // ------------------------------------------------------------------
    // Calls.
    // ------------------------------------------------------------------

    String formula(Node p) {
        Node lhs = p.sub;
        Node op = lhs.next;
        if (op == null) {
            return g.adjust(g.unit(lhs), Gen.mode(lhs), p.type, p);
        }
        String v = g.facts.isIntrinsic(op.tag) ? g.operators.dyadic(op, lhs, op.next, p)
                : callTag(op, List.of(lhs, op.next), p);
        return g.adjust(v, op.tag.type.sub, p.type, p);
    }

    String monadicFormula(Node p) {
        Node op = p.sub;
        String v = g.facts.isIntrinsic(op.tag) ? g.operators.monadic(op, op.next, p)
                : callTag(op, List.of(op.next), p);
        return g.adjust(v, op.tag.type.sub, p.type, p);
    }

    String call(Node p) {
        Node primary = p.sub;
        List<Node> args = new ArrayList<>();
        Facts.arguments(primary.next, args);
        int params = 0;
        for (Pack z = JType.base(primary.type).pack; z != null; z = z.next) {
            params++;
        }
        if (args.size() < params) {
            return g.partialCalls.call(primary, p);
        }
        return g.adjust(callUnit(primary, args, p), JType.base(primary.type).sub, p.type, p);
    }

    /** The call without arguments of the procedure that the coerced unit yields. */
    String deproceduring(Node p) {
        return g.adjust(callUnit(p.sub, List.of(), p), JType.base(Gen.mode(p.sub)).sub, p.type, p);
    }

    private String callUnit(Node primary, List<Node> args, Node at) {
        Node id = Facts.strip(primary);
        if (id.attribute == Attribute.IDENTIFIER) {
            return g.facts.isIntrinsic(id.tag) ? g.operators.call(id, args, at) : callTag(id, args, at);
        }
        return callValue(g.unit(primary), JType.base(Gen.mode(primary)), args, at);
    }

    /** Call the procedure or operator that ID denotes: directly, if it is one with a routine text. */
    private String callTag(Node id, List<Node> args, Node at) {
        Node hole = g.facts.foreignProc(id.tag);
        if (hole != null) {
            Moid mode = JType.base(id.tag.type);
            return invoke(g.foreignC.caller(hole) + "(mut, 0" + arguments(args, mode) + ")", mode.sub, at);
        }
        hole = g.facts.javaProc(id.tag);
        if (hole != null) {
            Moid mode = JType.base(id.tag.type);
            String math = g.runtimeCalls.mathCaller(hole);
            if (math != null) {
                return invoke(math + "(mut, 0" + arguments(args, mode) + ")", mode.sub, at);
            }
            return invoke(g.runtimeCalls.function(hole) + "(mut" + arguments(args, mode) + ", " + g.runtimeCalls.position(at) + ")",
                    mode.sub, at);
        }
        Node text = g.facts.staticProc(id.tag);
        Routine r = text == null ? null : g.facts.routineOf(text);
        if (r == null || !g.encloses(r.parent)) {
            return callValue(g.load(id.tag, id), JType.base(id.tag.type), args, at);
        }
        g.routineFor(text);
        String values = arguments(args, JType.base(id.tag.type));
        if (g.modules.takesPosition(r)) {
            values += ", " + g.runtimeCalls.position(at);
        }
        return invoke(CGen.function(r) + "(mut, " + g.frame(r.parent) + values + ")", text.type.sub, at);
    }

    private String callValue(String proc, Moid mode, List<Node> args, Node at) {
        String values = arguments(args, mode);
        StringBuilder type = new StringBuilder(CGen.ctype(g.type(mode.sub, at))).append(" (*)(a68_mut *, a68_obj *");
        for (Pack z = mode.pack; z != null; z = z.next) {
            type.append(", ").append(CGen.ctype(g.type(z.type, at)));
        }
        return invoke("((" + type + "))a68_callee(" + proc + ")->s[0].p)(mut, " + proc + "->s[1].p" + values + ")",
                mode.sub, at);
    }

    /** Call the procedure or operator ID of a module. */
    String callModule(Node id, List<Node> args, Node at) {
        Moid mode = JType.base(id.tag.type);
        String function = g.modules.function(id.tag, at);
        String values = arguments(args, mode);
        if (Modules.takesPosition(id.tag.moif.name)) {
            values += ", " + g.where(at);
        }
        return invoke(function + "(mut" + values + ")", mode.sub, at);
    }

    /** The values of ARGS, each after a comma. */
    private String arguments(List<Node> args, Moid proc) {
        StringBuilder sb = new StringBuilder();
        Pack z = proc.pack;
        for (Node a : args) {
            sb.append(", ").append(g.copy(g.adjust(g.unit(a), Gen.mode(a), z.type, a), a, z.type));
            z = z.next;
        }
        return sb.toString();
    }

    private String invoke(String call, Moid result, Node at) {
        JType t = g.type(result, at);
        if (t == JType.VOID) {
            g.line(call + ";");
            return null;
        }
        return g.temp(t, call);
    }

    // ------------------------------------------------------------------
    // Names.
    // ------------------------------------------------------------------

    /** What the C value of a unit that yields a name is. */
    enum Holder {
        /** Any name, which must be checked. */
        NAME,
        /** The location of a variable, which needs no checks. */
        LOCATION,
        /** The same on the stack, which needs no write barrier either. */
        CELL,
        /** A parameter, which must be checked and may be the name of a location on the stack. */
        PLACE,
        /** The row itself, in the C variable of a row variable without a location; 0 before its declaration. */
        ROW
    }

    Holder holder(Node p) {
        Node s = Facts.strip(p);
        return s.attribute != Attribute.IDENTIFIER ? Holder.NAME : holder(s.tag);
    }

    Holder holder(Tag t) {
        return g.ownLocations.contains(t) ? Holder.LOCATION
                : g.ownCells.contains(t) ? Holder.CELL
                : g.stackCells.isPlace(t) ? Holder.PLACE
                : g.facts.isDirectRow(t) ? Holder.ROW : Holder.NAME;
    }

    private boolean isOwnLocation(Node p) {
        return holder(p) == Holder.LOCATION;
    }

    /** The place that NAME, of a mode REF M with values of the type T, refers to, as a C lvalue. */
    private String slot(String name, Holder holder, JType t, Node at) {
        return switch (holder) {
            case LOCATION, CELL -> name + "->s[0]." + CGen.member(t);
            case NAME, PLACE -> CGen.place(t, "a68_at(" + name + ", " + g.where(at) + ")");
            case ROW -> checked(name, at);
        };
    }

    /** Store the value of the unit SOURCE in the location NAME for values of mode M. */
    void assignUnit(String name, Holder holder, Node source, Moid m, Node at) {
        Moid sm = Gen.mode(source);
        String v = g.unit(source);
        if (g.type(sm, at) == JType.ROW || g.type(sm, at) == JType.UNION) {
            if (g.type(sm, at) == JType.ROW && !g.rows.isFlexible(m)) {
                g.rows.assign(value(name, holder, m, at), v, source, m, at);
                return;
            }
            v = g.own(v, source, sm);
        }
        assign(name, holder, v, sm, at);
    }

    /**
     * Store VALUE of mode M in the location NAME. A row, which nothing else
     * may hold, replaces the old one.
     */
    void assign(String name, Holder holder, String value, Moid m, Node at) {
        JType t = g.type(m, at);
        boolean own = holder == Holder.LOCATION;
        if (holder == Holder.ROW) {
            g.line(checked(name, at) + ";");
            g.line(name + " = " + value + ";");
        } else if (t == JType.STRUCT) {
            g.line("a68_assign_struct(mut, " + (own ? name : checked(name, at)) + ", " + value + ");");
        } else if (t.isPrimitive()) {
            g.line(slot(name, holder, t, at) + " = " + value + ";");
        } else if (holder == Holder.CELL) {
            g.line(slot(name, holder, t, at) + " = " + value + ";");
        } else if (holder == Holder.PLACE) {
            g.line("a68_store_place(mut, " + name + ", " + value + ", " + g.where(at) + ");");
        } else {
            String base = own ? name : g.temp(JType.REF, "a68_base(" + name + ", " + g.where(at) + ")");
            g.line("a68_store(mut, " + base + ", " + (own ? "&" + name + "->s[0]"
                    : "(a68_slot *)a68_at(" + name + ", " + g.where(at) + ")") + ", " + value + ");");
        }
    }

    private String checked(String name, Node at) {
        return "a68_check(" + name + ", " + g.where(at) + ")";
    }

    /** The value that NAME refers to, of mode M. */
    private String value(String name, Holder holder, Moid m, Node at) {
        JType t = g.type(m, at);
        if (t == JType.STRUCT) {
            return holder == Holder.LOCATION ? name : g.temp(t, checked(name, at));
        }
        return g.temp(t, slot(name, holder, t, at));
    }

    /** destination := source; the value is the destination, if it is WANTED. */
    String assignation(Node p, boolean wanted) {
        Node destination = p.sub;
        Node source = destination.next.next;
        Node s = Facts.strip(destination);
        if (g.runtimeCalls.isOpaque(Gen.mode(source))) {
            g.runtimeCalls.opaque(p);
            return "0";
        }
        if (s.attribute == Attribute.GENERATOR) {
            String name = generated(s, source, p);
            if (name != null) {
                return name;
            }
        }
        if (!wanted && s.attribute == Attribute.SELECTION && JType.of(g.a68, Gen.mode(s.sub.next)) == JType.REF) {
            // x OF p := e: no name of the field is made.
            int i = Facts.fieldIndex(s);
            if (i >= 0) {
                String struct = structure(s);
                String field = struct + "->s[" + i + "]";
                Moid m = Gen.mode(source);
                JType t = g.type(m, p);
                String v = g.unit(source);
                if (t == JType.ROW || t == JType.UNION) {
                    Moid fm = fieldMode(s, i);
                    if (t == JType.ROW && !g.rows.isFlexible(fm)) {
                        g.rows.assign(g.temp(t, field + ".p"), v, source, fm, p);
                        return null;
                    }
                    v = g.own(v, source, m);
                }
                if (t == JType.STRUCT) {
                    g.line("a68_assign_struct(mut, " + field + ".p, " + v + ");");
                } else if (t.isPrimitive()) {
                    g.line(field + "." + CGen.member(t) + " = " + v + ";");
                } else {
                    g.line("a68_store(mut, " + struct + ", &" + field + ", " + v + ");");
                }
                return null;
            }
        }
        if (!wanted && g.rows.isElementOfName(s)) {
            g.rows.assignElement(s, source, p);
            return null;
        }
        String name = g.unit(destination);
        assignUnit(name, holder(destination), source, JType.base(Gen.mode(destination)).sub, p);
        return name;
    }

    /**
     * The name that the GENERATOR makes, with the value of SOURCE in it: the
     * value, which is copied unless it is new, becomes the location, so that
     * no first value is made. Null if the generator has to make its value.
     */
    private String generated(Node generator, Node source, Node at) {
        Moid m = generator.type.sub;
        Moid sm = Gen.mode(source);
        JType t = g.type(m, at);
        if (t != g.type(sm, at) || t != JType.STRUCT && t != JType.UNION && t != JType.ROW) {
            return null;
        }
        boolean fixed = t == JType.ROW && !g.rows.isFlexible(m);
        if (fixed && !g.newValues.isNew(source)) {
            return null;
        }
        List<String[]> bounds = g.rows.bounds(generator.sub.next, m, generator);
        String v = g.own(g.unit(source), source, sm);
        if (t == JType.STRUCT) {
            return g.temp(JType.REF, v);
        }
        if (fixed) {
            g.rows.checkBounds(v, bounds, at);
        }
        return g.temp(JType.REF, "a68_location(mut, " + v + ")");
    }

    /** Whether P selects a field, which is not a row of fields, through the name of a structure. */
    boolean isFieldOfName(Node p) {
        return p.attribute == Attribute.SELECTION && JType.of(g.a68, Gen.mode(p.sub.next)) == JType.REF
                && Facts.fieldIndex(p) >= 0;
    }

    /** The value, of mode M, of the field that P selects ({@link #isFieldOfName}), without making its name. */
    String field(Node p, Moid m) {
        JType t = g.type(m, p);
        return g.temp(t, structure(p) + "->s[" + Facts.fieldIndex(p) + "]." + CGen.member(t));
    }

    /** The structure from which the SELECTION P selects a field through a name. */
    String structure(Node p) {
        Node secondary = p.sub.next;
        String name = g.unit(secondary);
        return isOwnLocation(secondary) ? name : g.temp(JType.STRUCT, checked(name, p));
    }

    private static Moid fieldMode(Node selection, int i) {
        Moid m = JType.base(Gen.mode(selection.sub.next));
        if (m.attribute == Attribute.REF_SYMBOL) {
            m = JType.base(m.sub);
        }
        Pack f = m.pack;
        for (; i > 0; i--) {
            f = f.next;
        }
        return f.type;
    }

    String selection(Node p) {
        int i = Facts.fieldIndex(p);
        if (i < 0) {
            return g.rows.selection(p);
        }
        Node secondary = p.sub.next;
        JType t = g.type(fieldMode(p, i), p);
        if (JType.of(g.a68, Gen.mode(secondary)) != JType.REF) {
            return g.temp(t, g.unit(secondary) + "->s[" + i + "]." + CGen.member(t));
        }
        String struct = structure(p);
        return g.temp(JType.REF, t == JType.STRUCT ? struct + "->s[" + i + "].p"
                : "a68_field(mut, " + struct + ", " + i + ")");
    }

    String identityRelation(Node p) {
        Node rel = p.sub.next;
        String a = g.unit(p.sub);
        String b = g.unit(rel.next);
        return g.temp(JType.BOOL, (rel.attribute == Attribute.ISNT_SYMBOL ? "!" : "") + "a68_is_same(" + a + ", " + b + ")");
    }

    String logicFunction(Node p) {
        Node lhs = p.sub;
        String r = g.temp(JType.BOOL, g.unit(lhs));
        g.open("if (" + (p.attribute == Attribute.AND_FUNCTION ? "" : "!") + r + ") {");
        g.set(r, g.unit(lhs.next.next));
        g.close("}");
        return r;
    }

    // ------------------------------------------------------------------
    // Coercions.
    // ------------------------------------------------------------------

    String dereferencing(Node p) {
        Tag x = g.facts.directVariable(p.sub);
        if (x != null) {
            return g.load(x, p);
        }
        Node s = Facts.strip(p.sub);
        if (s.attribute == Attribute.FORMULA && g.facts.assigningOperator(s) != null
                && (x = g.facts.directVariable(s.sub)) != null) {
            g.operators.assignDirect(s, x);
            return g.load(x, s);
        }
        if (s.attribute == Attribute.FORMULA && g.facts.isElementAssigning(s)) {
            return g.operators.assignElement(s);
        }
        if (isFieldOfName(s)) {
            return field(s, p.type);
        }
        if (g.operators.isFieldAssigning(s)) {
            return g.operators.assignField(s);
        }
        if (g.rows.isElementOfName(s)) {
            return g.rows.element(s, p.type);
        }
        if (g.runtimeCalls.isOpaque(p.type)) {
            g.unit(p.sub);
            g.runtimeCalls.opaque(p);
            return "0";
        }
        return value(g.unit(p.sub), holder(p.sub), p.type, p);
    }

    /** The value of the location NAME, for the assigning operators. */
    String value(String name, Node unit, Moid m, Node at) {
        return value(name, holder(unit), m, at);
    }

    String voiding(Node p) {
        Node s = Facts.strip(p.sub);
        Tag x = s.sub == null ? null : g.facts.directVariable(s.sub);
        if (s.attribute == Attribute.ASSIGNATION) {
            if (x != null) {
                g.store(x, g.unit(s.sub.next.next), s);
            } else {
                assignation(s, false);
            }
        } else if (s.attribute == Attribute.FORMULA && x != null && g.facts.assigningOperator(s) != null) {
            g.operators.assignDirect(s, x);
        } else if (s.attribute == Attribute.FORMULA && g.facts.isElementAssigning(s)) {
            g.operators.assignElement(s);
        } else if (g.operators.isFieldAssigning(s)) {
            g.operators.assignField(s);
        } else {
            g.unit(p.sub);
        }
        return null;
    }

    String uniting(Node p) {
        if (g.facts.isSpread(p)) {
            return g.straightening.item(p);
        }
        Moid m = p.sub.type;
        String v = g.unit(p.sub);
        JType t = g.type(m, p);
        if (t == JType.UNION) {
            return v;
        }
        String u = g.temp(JType.UNION, "a68_new(mut, &" + g.united(m, p) + ")");
        if (t != JType.VOID) {
            // Nothing was allocated since the object: no write barrier.
            g.line(u + "->s[0]." + CGen.member(t) + " = " + v + ";");
        }
        return u;
    }

    String widening(Node p) {
        Object exact = g.facts.widenedDenotation(p);
        if (exact != null) {
            return CGen.constant(exact);
        }
        JType f = g.type(p.sub.type, p);
        JType t = g.type(p.type, p);
        if (f.isPrimitive() && t == JType.ROW) {
            String code = g.facts.code(p.sub.type);
            int width = switch (code) {
                case "ssbi" -> 8;
                case "sbi" -> 16;
                case "bi" -> 32;
                case "lbi", "llbi" -> 64;
                default -> throw new Unsupported(p, "widening " + code + " -> row");
            };
            return g.temp(t, "a68_bits_row(mut, (uint64_t)" + g.unit(p.sub) + ", " + width + ")");
        }
        if (f == JType.FLOAT && t == JType.STRUCT || f == JType.DOUBLE && t == JType.STRUCT) {
            // A complex number.
            return g.temp(t, "a68_new_cx_" + CGen.member(f) + "(mut, &" + g.descriptor(p.type, p) + ", a68_cx_make("
                    + g.unit(p.sub) + ", 0))");
        }
        if (f == JType.STRUCT && t == JType.STRUCT) {
            // -fgenie: COMPL to LONG COMPL; LONG COMPL and LONG LONG COMPL are the same.
            String z = g.unit(p.sub);
            return g.facts.code(p.sub.type).equals("cx")
                    ? g.temp(t, "a68_new_cx_d(mut, &" + g.descriptor(p.type, p) + ", a68_cx_f(" + z + "))") : z;
        }
        if (!f.isPrimitive() || !t.isPrimitive()) {
            throw new Unsupported(p, "widening " + f + " -> " + t);
        }
        String v = g.unit(p.sub);
        if (f == t) {
            return v;
        }
        return g.temp(t, g.facts.isBits(p.sub.type) ? "(uint32_t)" + v : "(" + CGen.ctype(t) + ")" + v);
    }
}
