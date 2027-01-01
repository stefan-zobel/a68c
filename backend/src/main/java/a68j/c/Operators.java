// a68c C backend: operators and standard procedures.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.HashMap;
import java.util.List;
import java.util.Map;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Pack;
import a68j.front.Tag;
import a68j.jvm.Facts;
import a68j.jvm.Gen;
import a68j.jvm.Gen.Unsupported;
import a68j.jvm.JType;

/** The operators, procedures and constants of the standard environment. */
final class Operators {
    private final CGen g;

    Operators(CGen g) {
        this.g = g;
    }

    /**
     * C expressions for operators by the names of {@link Facts#method}:
     * {@code $1} and {@code $2} are the operands, {@code $W} the position for
     * a runtime error, {@code $D} the descriptor of the result. The operators on two operands of the same mode in
     * {@link #common} are not in here.
     */
    private static final Map<String, String> C = new HashMap<>();

    static {
        String[] ints = {"ssi", "si", "i", "li", "lli"};
        int[] intBits = {8, 16, 32, 64, 64};
        for (int k = 0; k < ints.length; k++) {
            String m = ints[k];
            boolean l = intBits[k] == 64;
            String narrow = intBits[k] < 32 ? "(int" + intBits[k] + "_t)" : "";
            C.put("op$plus_" + m, "$1");
            C.put("op$minus_" + m, narrow + (l ? "a68_sub_l(0, $1)" : "a68_sub_i(0, $1)"));
            C.put("opabs_" + m, narrow + (l ? "a68_abs_l($1)" : "a68_abs_i($1)"));
            C.put("opsign_" + m, "($1 > 0) - ($1 < 0)");
            C.put("opodd_" + m, "$1 & 1");
            C.put("opleng_" + m, "$1");
            C.put("opbin_" + m, intBits[k] < 32 ? "$1 & " + ((1 << intBits[k]) - 1) : "$1");
            for (String up : new String[] {"$times$times_", "$up_", "up_"}) {
                C.put(up + m + "_i", (l ? "" : "(int" + intBits[k] + "_t)") + "a68_pow_l($1, $2)");
            }
        }
        C.put("opshorten_i", "a68_clamp($1, INT16_MIN, INT16_MAX)");
        C.put("opshorten_si", "a68_clamp($1, INT8_MIN, INT8_MAX)");
        C.put("opshorten_li", "a68_clamp($1, INT32_MIN, INT32_MAX)");
        C.put("opshorten_lli", "$1");
        C.put("oprepr_i", "a68_repr($1, $W)");
        C.put("$over_i_i", "(float)$1 / (float)$2");
        C.put("$over_li_li", "(double)$1 / (double)$2");
        C.put("$over_lli_lli", "(double)$1 / (double)$2");

        C.put("opabs_c", "$1");
        C.put("opabs_b", "$1");
        C.put("opnot_b", "!$1");
        C.put("op$not_b", "!$1");

        String[] bits = {"ssbi", "sbi", "bi", "lbi", "llbi"};
        for (int k = 0; k < bits.length; k++) {
            String m = bits[k];
            int w = intBits[k];
            // The bits of the operand without sign extension, and the result
            // in the representation of its mode.
            String u = w == 64 ? "(uint64_t)" : "(uint32_t)";
            String mask = w < 32 ? " & " + ((1 << w) - 1) : "";
            C.put("opabs_" + m, w < 32 ? "(int" + w + "_t)$1" : "$1");
            C.put("opnot_" + m, "~$1" + mask);
            C.put("op$not_" + m, "~$1" + mask);
            for (String left : new String[] {"shl_", "up_", "$up_"}) {
                C.put(left + m + "_i", "a68_shift(" + u + "$1, $2, " + w + ")");
            }
            for (String right : new String[] {"shr_", "down_", "$down_"}) {
                C.put(right + m + "_i", "a68_shift(" + u + "$1, -(int64_t)$2, " + w + ")");
            }
            C.put("elem_i_" + m, "a68_elem($1, " + u + "$2, " + w + ", $W)");
            C.put("set_" + m + "_i", "$1 | a68_bit($2, " + w + ")");
            C.put("clear_" + m + "_i", "$1 & ~a68_bit($2, " + w + ")");
            C.put("test_" + m + "_i", "(" + u + "$1 & a68_bit($2, " + w + ")) != 0");
        }
        C.put("opleng_ssbi", "$1");
        C.put("opleng_sbi", "$1");
        C.put("opleng_bi", "(uint32_t)$1");
        C.put("opleng_lbi", "$1");
        C.put("opshorten_sbi", "$1 & 0xff");
        C.put("opshorten_bi", "$1 & 0xffff");
        C.put("opshorten_lbi", "$1");
        C.put("opshorten_llbi", "$1");

        for (String m : new String[] {"r", "lr", "llr"}) {
            C.put("op$plus_" + m, "$1");
            C.put("op$minus_" + m, "-$1");
            C.put("opabs_" + m, m.equals("r") ? "fabsf($1)" : "fabs($1)");
            C.put("opsign_" + m, "$1 == 0 ? 0 : $1 > 0 ? 1 : -1");
            C.put("opleng_" + m, "$1");
            boolean single = m.equals("r");
            for (String floor : new String[] {"opentier_", "opfloor_"}) {
                C.put(floor + m, single ? "a68_to_i(floor($1))" : "a68_to_l(floor($1))");
            }
            C.put("opround_" + m, (single ? "(int32_t)" : "") + "a68_round($1)");
            for (String up : new String[] {"$times$times_", "$up_", "up_"}) {
                String pow = (single ? "(float)" : "") + "pow($1, $2)";
                C.put(up + m + "_i", (single ? "(float)" : "") + "a68_power($1, $2)");
                C.put(up + m + "_" + m, pow);
            }
        }
        // Complex numbers. The other operators on them come from the module
        // STANDARD, except for those on WORD COMPL.
        complex("cx", "f", "i", "r");
        complex("lcx", "d", "li", "lr");
        complex("llcx", "d", "lli", "llr");
        C.put("opshorten_cx", "$1");
        C.put("opshorten_lcx", "a68_new_cx_f(mut, $D, a68_cx_d($1))");
        C.put("opshorten_llcx", "$1");
        C.put("opleng_cx", "a68_new_cx_d(mut, $D, a68_cx_f($1))");
        C.put("opleng_lcx", "$1");
        C.put("opleng_llcx", "$1");
        C.put("opabs_lcx", "a68_cx_abs(a68_cx_d($1))");
        C.put("oparg_lcx", "a68_cx_arg(a68_cx_d($1))");
        C.put("op$minus_lcx", "a68_new_cx_d(mut, $D, a68_cx_make(-$1->s[0].d, -$1->s[1].d))");
        C.put("opconj_lcx", "a68_new_cx_d(mut, $D, a68_cx_make($1->s[0].d, -$1->s[1].d))");
        C.put("op$plus_lcx", "$1");
        String[][] functions = {{"$plus", "add"}, {"$minus", "sub"}, {"$times", "mul"}, {"$over", "div"}};
        for (String[] f : functions) {
            C.put(f[0] + "_lcx_lcx", "a68_new_cx_d(mut, $D, a68_cx_" + f[1] + "(a68_cx_d($1), a68_cx_d($2)))");
        }
        C.put("$eq_lcx_lcx", "a68_cx_eq(a68_cx_d($1), a68_cx_d($2))");
        C.put("eq_lcx_lcx", "a68_cx_eq(a68_cx_d($1), a68_cx_d($2))");
        C.put("$over$eq_lcx_lcx", "!a68_cx_eq(a68_cx_d($1), a68_cx_d($2))");
        C.put("ne_lcx_lcx", "!a68_cx_eq(a68_cx_d($1), a68_cx_d($2))");
        C.put("opshorten_lr", "(float)$1");
        C.put("opshorten_llr", "$1");

        C.put("$plus_s_s", "a68_concat(mut, $1, $2)");
        C.put("$plus_s_c", "a68_concat_sc(mut, $1, $2)");
        C.put("$plus_c_s", "a68_concat_cs(mut, $1, $2)");
        C.put("$plus_c_c", "a68_concat_cc(mut, $1, $2)");
        C.put("$times_s_i", "a68_repeat(mut, $1, $2)");
        C.put("$times_i_s", "a68_repeat(mut, $2, $1)");
        C.put("$times_c_i", "a68_repeat_c(mut, $1, $2)");
        C.put("$times_i_c", "a68_repeat_c(mut, $2, $1)");
        String[][] relations = {{"$eq", "eq", "=="}, {"$over$eq", "ne", "!="}, {"$lt", "lt", "<"},
            {"$lt$eq", "le", "<="}, {"$gt", "gt", ">"}, {"$gt$eq", "ge", ">="}};
        for (String[] r : relations) {
            for (int k = 0; k < 2; k++) {
                C.put(r[k] + "_s_s", "a68_compare($1, $2) " + r[2] + " 0");
            }
        }
        C.put("oplwb_rows", "(int32_t)a68_first_dimension($1)->lwb");
        C.put("opupb_rows", "(int32_t)a68_first_dimension($1)->upb");
        C.put("opelems_rows", "a68_elems($1)");
        C.put("elems_i_rows", "a68_length(a68_dimension($2, $1, $W))");
        C.put("lwb_i_rows", "(int32_t)a68_dimension($2, $1, $W)->lwb");
        C.put("upb_i_rows", "(int32_t)a68_dimension($2, $1, $W)->upb");
    }

    /** I, RE and IM of the complex mode M with parts in the member PART, made of the modes INTEGER and REAL. */
    private static void complex(String m, String part, String integer, String real) {
        for (String t : new String[] {integer, real}) {
            for (String i : new String[] {"i_", "$plus$times_"}) {
                C.put(i + t + "_" + t, "a68_new_cx_" + part + "(mut, $D, a68_cx_make($1, $2))");
            }
        }
        C.put("opre_" + m, "$1->s[0]." + part);
        C.put("opim_" + m, "$1->s[1]." + part);
    }

    /** Whether the standard dyadic operator OP makes a new string or complex number. */
    boolean makesValue(Node op) {
        if (Facts.isModuleTag(op.tag)) {
            return false;
        }
        Pack a = JType.base(op.tag.type).pack;
        String c = C.get(Facts.mangle(Facts.name(op.tag)) + "_" + g.facts.code(a.type) + "_" + g.facts.code(a.next.type));
        return c != null && (c.startsWith("a68_concat") || c.startsWith("a68_repeat") || c.startsWith("a68_new_cx"));
    }

    private String fill(String template, String a, String b, Node at) {
        String s = template.replace("$1", a);
        s = b == null ? s : s.replace("$2", b);
        return s.contains("$W") ? s.replace("$W", g.where(at)) : s;
    }

    private String standard(String method, String a, String b, Moid result, Node at) {
        String c = C.get(method);
        if (method.startsWith("opbin_") && g.a68.options().strict) {
            c = "0";  // as ga68
        }
        if (c == null) {
            throw new Unsupported(at, "operator " + method);
        }
        if (c.contains("$D")) {
            c = c.replace("$D", "&" + g.descriptor(result, at));
        }
        return g.temp(g.type(result, at), fill(c, a, b, at));
    }

    // ------------------------------------------------------------------
    // Operators.
    // ------------------------------------------------------------------

    String monadic(Node op, Node arg, Node p) {
        if (Facts.isModuleTag(op.tag)) {
            return g.units.callModule(op, java.util.List.of(arg), p);
        }
        Moid proc = JType.base(op.tag.type);
        Moid m = proc.pack.type;
        Moid sema = JType.base(g.a68.modes.SEMA);
        if (JType.base(m) == sema) {
            return semaphore(Facts.name(op.tag), g.unit(arg), p);
        }
        if (JType.base(proc.sub) == sema) {
            return g.temp(g.type(proc.sub, p), "a68_new_sema(mut, &" + g.descriptor(proc.sub, p) + ", "
                    + operand(arg, m) + ")");
        }
        String method = g.facts.method("op", Facts.name(op.tag), proc);
        if (!C.containsKey(method)) {
            throw new Unsupported(p, "operator " + method);
        }
        String bound = m == g.a68.modes.ROWS ? g.rows.knownBound(Facts.name(op.tag), arg) : null;
        if (bound != null) {
            return bound;
        }
        return standard(method, operand(arg, m), null, proc.sub, p);
    }

    /** LEVEL, UP or DOWN of the semaphore S. */
    private String semaphore(String operator, String s, Node p) {
        String arguments = s + ", " + g.where(p) + ")";
        switch (operator) {
            case "LEVEL" -> {
                return g.temp(JType.INT, "a68_level(" + arguments);
            }
            case "UP" -> g.line("a68_up(" + arguments + ";");
            case "DOWN" -> g.line("a68_down(mut, " + arguments + ";");
            default -> throw new Unsupported(p, "operator " + operator + " on a semaphore");
        }
        return null;
    }

    /** The value of the operand ARG of mode M; for ROWS the row that is united. */
    private String operand(Node arg, Moid m) {
        if (m == g.a68.modes.ROWS) {
            Node s = arg;
            while (s.attribute != Attribute.UNITING && s.sub != null && s.sub.next == null) {
                s = s.sub;
            }
            if (s.attribute != Attribute.UNITING && g.type(g.clauses.mode(s), arg) == JType.ROW) {
                return g.unit(arg);  // the parts of a clause with rows of several modes
            }
            if (s.attribute != Attribute.UNITING || g.type(s.sub.type, arg) != JType.ROW) {
                return g.temp(JType.ROW, g.unit(arg) + "->s[0].p");
            }
            return g.unit(s.sub);
        }
        g.type(m, arg);
        return g.adjust(g.unit(arg), Gen.mode(arg), m, arg);
    }

    String dyadic(Node op, Node lhs, Node rhs, Node p) {
        if (Facts.isModuleTag(op.tag)) {
            return g.units.callModule(op, java.util.List.of(lhs, rhs), p);
        }
        Moid proc = JType.base(op.tag.type);
        Moid lm = proc.pack.type;
        Moid rm = proc.pack.next.type;
        String n = Facts.name(op.tag);
        String assigning = Facts.assigningName(n);
        if (assigning != null && JType.of(g.a68, lm) == JType.REF) {
            Moid m = JType.base(lm).sub;
            g.type(m, p);
            String name = g.unit(lhs);
            String old = g.units.value(name, lhs, m, p);
            String v = apply(assigning, old, m, g.adjust(g.unit(rhs), Gen.mode(rhs), rm, rhs), rm, m, p);
            g.units.assign(name, g.units.holder(lhs), v, m, p);
            return name;
        }
        if ((n.equals("+=:") || n.equals("PLUSTO")) && JType.of(g.a68, rm) == JType.REF) {
            // s +=: t means t := s + t.
            Moid m = JType.base(rm).sub;
            String a = operand(lhs, lm);
            String name = g.unit(rhs);
            String sum = apply("+", a, lm, g.units.value(name, rhs, m, p), m, m, p);
            g.units.assign(name, g.units.holder(rhs), sum, m, p);
            return name;
        }
        String method = Facts.mangle(n) + "_" + g.facts.code(lm) + "_" + g.facts.code(rm);
        if (rm == g.a68.modes.ROWS && !C.containsKey(method)) {
            throw new Unsupported(p, "operator " + method);
        }
        String a = operand(lhs, lm);
        String b = operand(rhs, rm);
        return apply(n, a, lm, b, rm, proc.sub, p);
    }

    /** x op:= y for the direct variable X. */
    void assignDirect(Node formula, Tag x) {
        Node op = formula.sub.next;
        Moid proc = JType.base(op.tag.type);
        Moid m = JType.base(proc.pack.type).sub;
        Moid rm = proc.pack.next.type;
        Node rhs = op.next;
        String old = g.load(x, formula);
        String b = g.adjust(g.unit(rhs), Gen.mode(rhs), rm, rhs);
        g.store(x, apply(g.facts.assigningOperator(formula), old, m, b, rm, m, formula), formula);
    }

    /**
     * a[i] op:= y for an element of a primitive mode, without making the name
     * of the element; the new value.
     */
    String assignElement(Node formula) {
        Node lhs = formula.sub;
        Node op = lhs.next;
        Node rhs = op.next;
        Moid proc = JType.base(op.tag.type);
        Moid m = JType.base(proc.pack.type).sub;
        Moid rm = proc.pack.next.type;
        JType t = g.type(m, formula);
        String place = g.rows.place(Facts.strip(lhs), t);
        String old = g.temp(t, place);
        String b = g.adjust(g.unit(rhs), Gen.mode(rhs), rm, rhs);
        String v = apply(g.facts.assigningOperator(formula), old, m, b, rm, m, formula);
        g.line(place + " = " + v + ";");
        return v;
    }

    /**
     * Whether P is x OF p op:= y for a field of a primitive mode or a row
     * and a standard assigning operator.
     */
    boolean isFieldAssigning(Node p) {
        if (p.attribute != Attribute.FORMULA || g.facts.assigningOperator(p) == null
                || !g.units.isFieldOfName(Facts.strip(p.sub))) {
            return false;
        }
        JType t = JType.of(g.a68, JType.base(JType.base(p.sub.next.tag.type).pack.type).sub);
        return t.isPrimitive() || t == JType.ROW;
    }

    /** x OF p op:= y without making the name of the field; the new value. */
    String assignField(Node formula) {
        Node lhs = Facts.strip(formula.sub);
        Node op = formula.sub.next;
        Node rhs = op.next;
        Moid proc = JType.base(op.tag.type);
        Moid m = JType.base(proc.pack.type).sub;
        Moid rm = proc.pack.next.type;
        JType t = g.type(m, formula);
        String struct = g.units.structure(lhs);
        String place = struct + "->s[" + Facts.fieldIndex(lhs) + "]";
        String old = g.temp(t, place + "." + CGen.member(t));
        String b = g.adjust(g.unit(rhs), Gen.mode(rhs), rm, rhs);
        String v = apply(g.facts.assigningOperator(formula), old, m, b, rm, m, formula);
        g.line(t.isPrimitive() ? place + "." + CGen.member(t) + " = " + v + ";"
                : "a68_store(mut, " + struct + ", &" + place + ", " + v + ");");
        return v;
    }

    private String apply(String n, String a, Moid am, String b, Moid bm, Moid result, Node at) {
        if (result == am && n.equals("+") && am == g.a68.modes.STRING && at.attribute == Attribute.FORMULA
                && JType.of(g.a68, JType.base(at.sub.next.tag.type).pack.type) == JType.REF) {
            // s +:= t: the new string has room for more.
            return g.temp(JType.ROW, "a68_append" + (JType.base(bm) == g.a68.modes.CHAR ? "_c" : "")
                    + "(mut, " + a + ", " + b + ")");
        }
        if (JType.base(am) == JType.base(bm)) {
            String c = common(n, JType.of(g.a68, am), JType.base(am));
            if (c != null) {
                return g.temp(g.type(result, at), fill(c, a, b, at));
            }
        }
        return standard(Facts.mangle(n) + "_" + g.facts.code(am) + "_" + g.facts.code(bm), a, b, result, at);
    }

    /** The operator N on two operands of the primitive mode M, or null. */
    private String common(String n, JType t, Moid m) {
        if (!t.isPrimitive()) {
            return null;
        }
        boolean bits = g.facts.isBits(m);
        boolean real = t == JType.FLOAT || t == JType.DOUBLE;
        String relation = switch (n) {
            case "=", "EQ" -> "==";
            case "/=", "NE" -> "!=";
            case "<", "LT" -> "<";
            case "<=", "LE" -> "<=";
            case ">", "GT" -> ">";
            case ">=", "GE" -> ">=";
            default -> null;
        };
        if (relation != null) {
            if (t == JType.BOOL && !relation.equals("==") && !relation.equals("!=")) {
                return null;
            }
            if (bits && relation.equals("<=")) {
                return "($1 | $2) == $2";  // a subset
            }
            if (bits && relation.equals(">=")) {
                return "($1 | $2) == $1";
            }
            String u = !bits ? "" : t == JType.LONG ? "(uint64_t)" : "(uint32_t)";
            return u + "$1 " + relation + " " + u + "$2";
        }
        if (bits || t == JType.BOOL) {
            return switch (n) {
                case "AND", "&" -> "$1 & $2";
                case "OR" -> "$1 | $2";
                case "XOR" -> "$1 ^ $2";
                default -> null;
            };
        }
        if (real) {
            return switch (n) {
                case "+", "-", "*", "/" -> "$1 " + n + " $2";
                default -> null;
            };
        }
        if (m == g.a68.modes.CHAR) {
            return null;
        }
        String function = switch (n) {
            case "+" -> "add";
            case "-" -> "sub";
            case "*" -> "mul";
            case "%", "OVER" -> "over";
            case "%*", "MOD" -> "mod";
            default -> null;
        };
        if (function == null) {
            return null;
        }
        String narrow = m == g.a68.modes.SHORT_INT ? "(int16_t)" : m == g.a68.modes.SHORT_SHORT_INT ? "(int8_t)" : "";
        return narrow + "a68_" + function + (t == JType.LONG ? "_l" : "_i") + "($1, $2)";
    }

    // ------------------------------------------------------------------
    // Constants and procedures.
    // ------------------------------------------------------------------

    /** The procedures of the module POSIX in the runtime. */
    private static final java.util.Set<String> POSIX = java.util.Set.of("argc", "argv", "errno", "fclose", "fconnect",
            "fcreate", "fgetc", "fgets", "fopen", "fputc", "fputs", "fsize", "getchar", "getenv", "gets", "lseek",
            "perror", "posixexit", "putchar", "puts", "strerror");

    private static void checkPosix(String name, Node at) {
        if (!POSIX.contains(name)) {
            throw new Unsupported(at, "the standard procedure " + name);
        }
    }

    /** A constant. The runtime of the JVM back end has their values. */
    String identifier(Node p) {
        Tag t = p.tag;
        if (Facts.isModuleTag(t)) {
            return g.temp(g.type(t.type, p), g.modules.value(t, p) + "(mut)");
        }
        String name = Facts.mangle(Facts.name(t));
        if (g.type(t.type, p) == JType.PROC) {
            return procedure(t, name, p);
        }
        if (t.moif == null || !POSIX.contains(name)) {
            Class<?> constants = t.moif == null ? a68j.rt.Std.class : a68j.rt.Posix.class;
            try {
                return CGen.constant(constants.getMethod(name).invoke(null));
            } catch (ReflectiveOperationException | IllegalArgumentException e) {
                // Not a constant of a primitive mode.
            }
        }
        throw new Unsupported(p, "the standard identifier " + name);
    }

    String call(Node id, List<Node> args, Node p) {
        if (Facts.isModuleTag(id.tag)) {
            return g.units.callModule(id, args, p);
        }
        String name = Facts.mangle(Facts.name(id.tag));
        if (id.tag.moif != null) {
            if (name.equals("puts")) {
                puts(args.get(0));
                return null;
            }
            checkPosix(name, p);
            StringBuilder call = new StringBuilder("a68_posix_").append(name).append("(mut");
            for (int i = 0; i < args.size(); i++) {
                call.append(", ").append(value(id, args, i));
            }
            call.append(')');
            JType result = g.type(JType.base(id.tag.type).sub, p);
            if (result == JType.VOID) {
                g.line(call + ";");
                return null;
            }
            return g.temp(result, call.toString());
        }
        JType t = g.type(JType.base(id.tag.type).sub, p);
        String f = function(name, t, args.isEmpty() ? null : value(id, args, 0));
        if (f == null) {
            throw new Unsupported(p, "the standard procedure " + name);
        }
        return g.temp(t, f);
    }

    /** A call of the standard procedure NAME, which yields a real of type T, or null. */
    private static String function(String name, JType t, String x) {
        String n = name.replaceFirst("^(longlong|long|word)", "");
        boolean single = t == JType.FLOAT;
        if (x == null) {
            return !n.equals("random") ? null : single ? "(float)a68_rand() / 2147483648.0f" : "a68_rand() / 2147483648.0";
        }
        String c = switch (n) {
            case "sqrt", "exp", "sin", "cos", "tan" -> n;
            case "ln" -> "log";
            case "log" -> "log10";
            case "arcsin" -> "asin";
            case "arccos" -> "acos";
            case "arctan" -> "atan";
            default -> null;
        };
        return c == null ? null : (single ? "(float)" : "") + c + "(" + x + ")";
    }

    /** The standard procedure T as a value: a function that calls it. */
    private String procedure(Tag t, String name, Node at) {
        Moid mode = JType.base(t.type);
        JType result = g.type(mode.sub, at);
        StringBuilder parameters = new StringBuilder();
        StringBuilder names = new StringBuilder();
        int n = 0;
        for (Pack z = mode.pack; z != null; z = z.next, n++) {
            parameters.append(", ").append(CGen.declarator(g.type(z.type, at), "x" + n));
            names.append(", x").append(n);
        }
        String call;
        if (t.moif != null) {
            checkPosix(name, at);
            call = "a68_posix_" + name + "(mut" + names + ")";
        } else {
            call = n > 1 ? null : function(name, result, n == 0 ? null : "x0");
        }
        if (call == null) {
            throw new Unsupported(at, "the standard procedure " + name + " as a value");
        }
        g.define("std_" + name, CGen.declarator(result, "std_" + name) + "(a68_mut *mut, a68_obj *env"
                + parameters + ") {\n  "
                + (result == JType.VOID ? "" : "return ") + call + ";\n}\n");
        return g.temp(JType.PROC, "a68_proc(mut, (void *)std_" + name + ", 0)");
    }

    private String value(Node id, List<Node> args, int i) {
        Pack z = JType.base(id.tag.type).pack;
        for (int k = 0; k < i; k++) {
            z = z.next;
        }
        Node a = args.get(i);
        return g.adjust(g.unit(a), Gen.mode(a), z.type, a);
    }

    /** puts of a string denotation, or of a character. */
    private void puts(Node arg) {
        Node s = Facts.strip(arg);
        if (s.attribute == Attribute.ROWING) {
            s = Facts.strip(s.sub);
            if (s.attribute != Attribute.DENOTATION && s.attribute != Attribute.ROW_CHAR_DENOTATION) {
                if (JType.base(Gen.mode(s)) == g.a68.modes.CHAR) {
                    g.line("a68_puts_char(" + g.unit(s) + ");");
                    return;
                }
            }
        }
        Object v = switch (s.attribute) {
            case DENOTATION, ROW_CHAR_DENOTATION -> g.facts.denotationValue(s);
            default -> null;
        };
        boolean character = JType.base(Gen.mode(s)) == g.a68.modes.CHAR;
        if (v == null) {
            g.line("a68_posix_puts(mut, " + g.unit(arg) + ");");
            return;
        }
        byte[] text = switch (v) {
            case String t -> t.getBytes(java.nio.charset.StandardCharsets.UTF_8);
            case Integer c when character ->
                Character.toString(c).getBytes(java.nio.charset.StandardCharsets.UTF_8);
            default -> throw new IllegalStateException();
        };
        g.line("a68_puts(" + CGen.quote(text) + ", " + text.length + ");");
    }
}
