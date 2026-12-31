// a68c C backend: formal holes that name C functions and variables.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.IdentityHashMap;
import java.util.Map;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Pack;
import a68j.jvm.Facts;
import a68j.jvm.Gen.Fatal;
import a68j.jvm.Gen.Unsupported;
import a68j.jvm.JType;

/**
 * {@code nest C "name"}: the C function or variable with that name, and with
 * {@code "&name"} the name of a C variable (docs/nest-c.md). A function is
 * called by a static C function that converts the arguments and the result,
 * and whose parameters are those of an Algol 68 procedure.
 *
 * <p>The C symbol is declared under another name: the headers of the runtime
 * may declare it with other types.
 */
final class ForeignC {
    private final CGen g;
    /** The C functions for the formal holes of procedure modes. */
    private final Map<Node, String> callers = new IdentityHashMap<>();
    private int symbols;

    ForeignC(CGen g) {
        this.g = g;
    }

    /** The value of the formal hole P. */
    String hole(Node p) {
        Moid m = JType.base(p.type);
        if (m.attribute == Attribute.PROC_SYMBOL) {
            return g.temp(JType.PROC, "a68_proc(mut, (void *)" + caller(p) + ", 0)");
        }
        String symbol = Facts.holeText(p);
        if (symbol.startsWith("&")) {
            return name(m.sub, "&" + variable(ctype(m.sub, p) + " ", symbol.substring(1), p), p);
        }
        if (m.attribute == Attribute.REF_SYMBOL) {
            return name(m.sub, variable(pointer(m, p), symbol, p), p);
        }
        return g.temp(g.type(m, p), result(m, variable(ctype(m, p) + " ", symbol, p)));
    }

    /** The name of the C object of mode M at the address POINTER. */
    private String name(Moid m, String pointer, Node at) {
        return g.temp(JType.REF, foreignName(m, pointer, at));
    }

    private String foreignName(Moid m, String pointer, Node at) {
        return "a68_foreign_name(mut, " + pointer + ", " + size(m, at) + ")";
    }

    private String variable(String type, String symbol, Node at) {
        return declare(type, symbol, "", at);
    }

    /** Declare the C SYMBOL; yields the name for it in the generated code. */
    private String declare(String type, String symbol, String parameters, Node at) {
        if (!symbol.matches("[A-Za-z_][A-Za-z0-9_]*")) {
            throw new Fatal(at, "'" + symbol + "' is not the name of a C function or variable");
        }
        String name = "c_" + symbols++;
        g.external("extern " + type + name + parameters + " __asm__(A68_C_SYMBOL(\"" + symbol + "\"))");
        return name;
    }

    /**
     * The C function (mut, env, arguments) that calls the function named by
     * the formal hole P.
     */
    String caller(Node p) {
        String known = callers.get(p);
        if (known != null) {
            return known;
        }
        Moid m = JType.base(p.type);
        Moid yield = JType.base(m.sub);
        String symbol = Facts.holeText(p);
        StringBuilder types = new StringBuilder();
        StringBuilder parameters = new StringBuilder();
        StringBuilder before = new StringBuilder();
        StringBuilder values = new StringBuilder();
        int n = 0;
        for (Pack z = m.pack; z != null; z = z.next, n++) {
            Moid t = JType.base(z.type);
            String x = "x" + n;
            parameters.append(", ").append(CGen.declarator(g.type(t, p), x));
            String separator = n == 0 ? "" : ", ";
            if (t == g.a68.modes.STRING) {
                types.append(separator).append("uint32_t *, size_t, size_t");
                before.append("  ").append(x).append(" = a68_foreign_text(mut, ").append(x).append(");\n");
                values.append(separator).append("(uint32_t *)a68_elem_at(").append(x)
                        .append(", 0, 4), (size_t)a68_length(a68_first_dimension(").append(x)
                        .append(")), (size_t)((int64_t)a68_first_dimension(").append(x).append(")->stride * 4)");
            } else if (t.attribute == Attribute.REF_SYMBOL) {
                types.append(separator).append(pointer(t, p));
                values.append(separator).append(x).append(" ? (").append(pointer(t, p)).append(")a68_at(")
                        .append(x).append(", ").append(g.where(p)).append(") : 0");
            } else {
                types.append(separator).append(ctype(t, p));
                values.append(separator).append('(').append(ctype(t, p)).append(')').append(x);
            }
        }
        boolean text = yield == g.a68.modes.STRING;
        if (text) {
            types.append(n == 0 ? "" : ", ").append("uint32_t **, size_t *");
            values.append(n == 0 ? "" : ", ").append("&text, &length");
            before.append("  uint32_t *text = 0;\n  size_t length = 0;\n");
        }
        boolean ref = yield.attribute == Attribute.REF_SYMBOL;
        String type = text ? "void " : ref ? pointer(yield, p) : ctype(yield, p) + " ";
        String c = declare(type, symbol, "(" + (types.isEmpty() ? "void" : types) + ")", p);
        String call = c + "(" + values + ")";
        JType t = g.type(yield, p);
        String name = "foreign_" + callers.size();
        StringBuilder sb = new StringBuilder(CGen.declarator(t, name)).append("(a68_mut *mut, a68_obj *env")
                .append(parameters).append(") {\n").append(before).append("  ");
        if (text) {
            sb.append(call).append(";\n  return a68_string(mut, (int32_t *)text, (int64_t)length)");
        } else if (ref) {
            sb.append("return ").append(foreignName(yield.sub, call, p));
        } else {
            sb.append(t == JType.VOID ? "" : "return ").append(t == JType.VOID ? call : result(yield, call));
        }
        g.define(name, sb.append(";\n}\n").toString());
        callers.put(p, name);
        return name;
    }

    /** The C value EXPR as a value of mode M. */
    private String result(Moid m, String expr) {
        return "(" + CGen.ctype(JType.of(g.a68, m)) + ")" + expr;
    }

    /** The C type of a pointer for names of the mode M. */
    private String pointer(Moid m, Node at) {
        size(m.sub, at);
        return ctype(m.sub, at) + " *";
    }

    /** The size of the C objects that names of the mode REF M can refer to. */
    private int size(Moid m, Node at) {
        Moid b = JType.base(m);
        var modes = g.a68.modes;
        if (b == modes.INT || b == modes.BITS || b == modes.CHAR || b == modes.REAL) {
            return 4;
        }
        if (b == modes.LONG_INT || b == modes.LONG_LONG_INT || b == modes.LONG_BITS || b == modes.LONG_LONG_BITS
                || b == modes.LONG_REAL) {
            return 8;
        }
        throw new Unsupported(at, "a name of this mode in a formal hole for C");
    }

    /** The C type for values of the mode M, which is neither a name nor a string. */
    private String ctype(Moid m, Node at) {
        Moid b = JType.base(m);
        var modes = g.a68.modes;
        if (b == modes.VOID) {
            return "void";
        } else if (b == modes.BOOL) {
            return "_Bool";
        } else if (b == modes.INT) {
            return "int32_t";
        } else if (b == modes.SHORT_INT) {
            return "int16_t";
        } else if (b == modes.SHORT_SHORT_INT) {
            return "int8_t";
        } else if (b == modes.LONG_INT || b == modes.LONG_LONG_INT) {
            return "int64_t";
        } else if (b == modes.CHAR || b == modes.BITS) {
            return "uint32_t";
        } else if (b == modes.SHORT_BITS) {
            return "uint16_t";
        } else if (b == modes.SHORT_SHORT_BITS) {
            return "uint8_t";
        } else if (b == modes.LONG_BITS || b == modes.LONG_LONG_BITS) {
            return "uint64_t";
        } else if (b == modes.REAL) {
            return "float";
        } else if (b == modes.LONG_REAL) {
            return "double";
        }
        throw new Unsupported(at, "this mode in a formal hole for C");
    }
}
