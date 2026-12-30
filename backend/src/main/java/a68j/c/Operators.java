// a68j C backend: operators and standard procedures.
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
     * a runtime error. The operators on two operands of the same mode in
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
            C.put("opentier_" + m, m.equals("r") ? "a68_to_i(floor($1))" : "a68_to_l(floor($1))");
        }
        C.put("opshorten_lr", "(float)$1");
        C.put("opshorten_llr", "$1");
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
        return g.temp(g.type(result, at), fill(c, a, b, at));
    }

    // ------------------------------------------------------------------
    // Operators.
    // ------------------------------------------------------------------

    String monadic(Node op, Node arg, Node p) {
        checkModule(op.tag, p);
        Moid proc = JType.base(op.tag.type);
        Moid m = proc.pack.type;
        String method = g.facts.method("op", Facts.name(op.tag), proc);
        if (!C.containsKey(method)) {
            throw new Unsupported(p, "operator " + method);
        }
        String a = g.adjust(g.unit(arg), Gen.mode(arg), m, arg);
        return standard(method, a, null, proc.sub, p);
    }

    String dyadic(Node op, Node lhs, Node rhs, Node p) {
        checkModule(op.tag, p);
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
            g.units.assign(name, g.units.isOwnLocation(lhs), v, m, p);
            return name;
        }
        g.type(lm, p);
        g.type(rm, p);
        String a = g.adjust(g.unit(lhs), Gen.mode(lhs), lm, lhs);
        String b = g.adjust(g.unit(rhs), Gen.mode(rhs), rm, rhs);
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

    private String apply(String n, String a, Moid am, String b, Moid bm, Moid result, Node at) {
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

    private static void checkModule(Tag t, Node at) {
        if (Facts.isModuleTag(t)) {
            throw new Unsupported(at, "module " + t.moif.name);
        }
    }

    /** A constant. The runtime of the JVM back end has their values. */
    String identifier(Node p) {
        Tag t = p.tag;
        checkModule(t, p);
        String name = Facts.mangle(Facts.name(t));
        if (g.type(t.type, p) == JType.PROC) {
            throw new Unsupported(p, "the standard procedure " + name + " as a value");
        }
        if (t.moif == null) {
            try {
                return CGen.constant(a68j.rt.Std.class.getMethod(name).invoke(null));
            } catch (ReflectiveOperationException | IllegalArgumentException e) {
                // Not a constant of a primitive mode.
            }
        }
        throw new Unsupported(p, "the standard identifier " + name);
    }

    String call(Node id, List<Node> args, Node p) {
        checkModule(id.tag, p);
        String name = Facts.mangle(Facts.name(id.tag));
        if (id.tag.moif != null) {
            switch (name) {
                case "puts" -> {
                    puts(args.get(0));
                    return null;
                }
                case "putchar" -> {
                    return g.temp(JType.INT, "a68_putchar(" + value(id, args, 0) + ")");
                }
                case "posixexit" -> {
                    g.line("a68_exit(" + value(id, args, 0) + ");");
                    return null;
                }
                default -> { }
            }
        }
        throw new Unsupported(p, "the standard procedure " + name);
    }

    private String value(Node id, List<Node> args, int i) {
        Pack z = JType.base(id.tag.type).pack;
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
                    g.line("a68_putchar(" + g.unit(s) + ");");
                    return;
                }
            }
        }
        Object v = switch (s.attribute) {
            case DENOTATION, ROW_CHAR_DENOTATION -> g.facts.denotationValue(s);
            default -> null;
        };
        boolean character = JType.base(Gen.mode(s)) == g.a68.modes.CHAR;
        byte[] text = switch (v) {
            case String t -> t.getBytes(java.nio.charset.StandardCharsets.UTF_8);
            case Integer c when character ->
                Character.toString(c).getBytes(java.nio.charset.StandardCharsets.UTF_8);
            case null, default -> throw new Unsupported(arg, "row");
        };
        g.line("a68_puts(" + CGen.quote(text) + ", " + text.length + ");");
    }
}
