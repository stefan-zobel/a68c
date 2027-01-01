// a68c C backend: the functions of the runtime for the bundled modules.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.Map;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Pack;
import a68j.jvm.Facts;
import a68j.jvm.Gen.Unsupported;
import a68j.jvm.JType;

/**
 * The bundled modules Lists, Hashmaps and Files bind the Java methods of a68j with
 * {@code nest Java "a68j.jlib.CLASS.METHOD"}. For the C back end the runtime
 * has functions {@code a68_jlib_CLASS_METHOD} that do the same. They have the
 * parameters of the Algol 68 procedure and get the position for an error:
 * that of the call of the module's procedure ({@link Modules#takesPosition}).
 *
 * <p>The module Math binds methods of java.lang.Math and of
 * a68j.jlib.MathFunctions; they are functions of the C library and of the
 * runtime, which compute in double precision as those of Java do.
 */
final class RuntimeCalls {
    private static final Pattern METHOD = Pattern.compile("a68j\\.jlib\\.(\\w+(?:List|Map)|Filesystem)\\.(\\w+)");

    private static final Map<String, String> MATH = Map.ofEntries(
            Map.entry("java.lang.Math.atan2", "atan2"),
            Map.entry("java.lang.Math.cbrt", "cbrt"),
            Map.entry("java.lang.Math.cosh", "cosh"),
            Map.entry("java.lang.Math.hypot", "hypot"),
            Map.entry("java.lang.Math.sinh", "sinh"),
            Map.entry("java.lang.Math.tanh", "tanh"),
            Map.entry("a68j.jlib.MathFunctions.acosh", "a68_math_acosh"),
            Map.entry("a68j.jlib.MathFunctions.asinh", "a68_math_asinh"),
            Map.entry("a68j.jlib.MathFunctions.atanh", "a68_math_atanh"),
            Map.entry("a68j.jlib.MathFunctions.gamma", "a68_math_gamma"),
            Map.entry("a68j.jlib.MathFunctions.lgamma", "a68_math_lgamma"),
            Map.entry("a68j.jlib.MathFunctions.lnGamma", "a68_math_ln_gamma"));

    private final CGen g;

    RuntimeCalls(CGen g) {
        this.g = g;
    }

    /**
     * The C function (mut, env, arguments) for the formal hole P if it names
     * a mathematical function, otherwise null. Arguments and result are of
     * type float or double, as the mode of P has it.
     */
    String mathCaller(Node p) {
        String function = MATH.get(Facts.holeText(p));
        if (function == null) {
            return null;
        }
        Moid mode = JType.base(p.type);
        JType result = real(mode.sub, p);
        StringBuilder name = new StringBuilder("call_").append(function).append('_').append(CGen.ctype(result).charAt(0));
        StringBuilder parameters = new StringBuilder();
        StringBuilder values = new StringBuilder();
        int i = 0;
        for (Pack z = mode.pack; z != null; z = z.next, i++) {
            JType t = real(z.type, p);
            name.append(CGen.ctype(t).charAt(0));
            parameters.append(", ").append(CGen.declarator(t, "x" + i));
            values.append(i == 0 ? "" : ", ").append("(double)x").append(i);
        }
        if (i != (function.equals("atan2") || function.equals("hypot") ? 2 : 1)) {
            throw new Unsupported(p, "nest Java");
        }
        g.define(name.toString(), CGen.declarator(result, name.toString()) + "(a68_mut *mut, a68_obj *env" + parameters + ") {\n  return ("
                + CGen.ctype(result) + ")" + function + "(" + values + ");\n}\n");
        return name.toString();
    }

    private JType real(Moid m, Node p) {
        JType t = g.type(m, p);
        if (t != JType.FLOAT && t != JType.DOUBLE) {
            throw new Unsupported(p, "nest Java");
        }
        return t;
    }

    /** The function for the formal hole P of a procedure mode, which is declared if it is not yet. */
    String function(Node p) {
        Matcher m = METHOD.matcher(Facts.holeText(p));
        if (!m.matches()) {
            throw new Unsupported(p, "nest Java");
        }
        String name = "a68_jlib_" + m.group(1) + "_" + m.group(2);
        Moid mode = JType.base(p.type);
        StringBuilder sb = new StringBuilder(CGen.declarator(g.type(mode.sub, p), name)).append("(a68_mut *mut");
        int i = 0;
        for (Pack z = mode.pack; z != null; z = z.next) {
            sb.append(", ").append(CGen.declarator(g.type(z.type, p), "p" + i++));
        }
        g.external(sb.append(", const char *file, int line)").toString());
        return name;
    }

    /**
     * Whether M is the mode that the names of lists and maps seem to refer to:
     * a structure with the only field ..._java_object. Those objects are no
     * structures of the program.
     */
    boolean isOpaque(Moid m) {
        Moid s = JType.base(m);
        return s != null && s.attribute == Attribute.STRUCT_SYMBOL && s.pack != null && s.pack.next == null && s.pack.text != null
                && s.pack.text.replace("_", "").toLowerCase(java.util.Locale.ROOT).endsWith("javaobject");
    }

    /** The error for the attempt to use the object that a list or map is at P. */
    void opaque(Node p) {
        g.line("a68_error(" + g.where(p) + ", \"attempt to dereference a list or map\");");
    }

    /** The arguments for the position of the call at P. */
    String position(Node p) {
        return g.modules.takesPosition(g.cur) ? "file, line" : g.where(p);
    }
}
