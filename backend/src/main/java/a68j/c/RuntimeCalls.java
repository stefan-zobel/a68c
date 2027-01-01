// a68c C backend: the functions of the runtime for the bundled modules.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Pack;
import a68j.front.Tag;
import a68j.jvm.Facts;
import a68j.jvm.Gen.Fatal;
import a68j.jvm.Gen.Unsupported;
import a68j.jvm.JType;

/**
 * The bundled modules Lists, Hashmaps, Files, Regex and Times bind functions of
 * the runtime with {@code nest Runtime "GROUP.NAME"}. In the C runtime these are the
 * functions {@code a68_jlib_GROUP_NAME}; for the JVM back end they are methods
 * of the classes in a68j.jlib. They have the parameters of the Algol 68
 * procedure and get the position for an error: that of the call of the
 * module's procedure ({@link Modules#takesPosition}).
 *
 * <p>The functions of the module Math, in the groups Math and MathFunctions,
 * are those of the C library and of the runtime, which compute in double
 * precision as those of Java do.
 *
 * <p>Of the module Times the runtime has only the procedures of Algol 68
 * Genie. A program that uses another one is not compiled.
 */
final class RuntimeCalls {
    private static final Pattern METHOD = Pattern.compile("(\\w+(?:List|Map)|Filesystem|PosixRegex|Times)\\.(\\w+)");

    private static final Pattern NAME = Pattern.compile("(\\w+)\\.(\\w+)");

    /** The functions behind the modes of the module Times, which the runtime does not have. */
    private static final Pattern MISSING = Pattern.compile("(?:Date|Datetime|Duration|Period)Value\\.\\w+|Times\\.localZone");

    /** The public procedures of the module Times that the runtime has, without underscores. */
    private static final Set<String> TIMES = Set.of("localtime", "utctime", "cputime", "clock", "seconds",
            "walltime", "wallclock", "wallseconds", "sleep");

    private static final Map<String, String> MATH = Map.ofEntries(
            Map.entry("Math.atan2", "atan2"),
            Map.entry("Math.cbrt", "cbrt"),
            Map.entry("Math.cosh", "cosh"),
            Map.entry("Math.hypot", "hypot"),
            Map.entry("Math.sinh", "sinh"),
            Map.entry("Math.tanh", "tanh"),
            Map.entry("MathFunctions.acosh", "a68_math_acosh"),
            Map.entry("MathFunctions.asinh", "a68_math_asinh"),
            Map.entry("MathFunctions.atanh", "a68_math_atanh"),
            Map.entry("MathFunctions.gamma", "a68_math_gamma"),
            Map.entry("MathFunctions.lgamma", "a68_math_lgamma"),
            Map.entry("MathFunctions.lnGamma", "a68_math_ln_gamma"));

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
            throw new Unsupported(p, "nest Runtime");
        }
        g.define(name.toString(), CGen.declarator(result, name.toString()) + "(a68_mut *mut, a68_obj *env" + parameters + ") {\n  return ("
                + CGen.ctype(result) + ")" + function + "(" + values + ");\n}\n");
        return name.toString();
    }

    private JType real(Moid m, Node p) {
        JType t = g.type(m, p);
        if (t != JType.FLOAT && t != JType.DOUBLE) {
            throw new Unsupported(p, "nest Runtime");
        }
        return t;
    }

    /** Report the use of the public tag T at AT if it belongs to a part of a module that the runtime does not have. */
    void checkAvailable(Tag t, Node at) {
        if (t.moif.name.equals("TIMES") && !TIMES.contains(Facts.name(t).replace("_", "").toLowerCase(Locale.ROOT))) {
            throw new Unsupported(at, "'" + Facts.name(t) + "' of the module Times");
        }
    }

    /** The function for the formal hole P of a procedure mode, which is declared if it is not yet. */
    String function(Node p) {
        String hole = Facts.holeText(p);
        boolean missing = MISSING.matcher(hole).matches();
        Matcher m = (missing ? NAME : METHOD).matcher(hole);
        if (!m.matches()) {
            throw new Fatal(p, "the runtime has no function '" + hole + "'");
        }
        String name = "a68_jlib_" + m.group(1) + "_" + m.group(2);
        Moid mode = JType.base(p.type);
        StringBuilder sb = new StringBuilder(CGen.declarator(g.type(mode.sub, p), name)).append("(a68_mut *mut");
        int i = 0;
        for (Pack z = mode.pack; z != null; z = z.next) {
            sb.append(", ").append(CGen.declarator(g.type(z.type, p), "p" + i++));
        }
        sb.append(", const char *file, int line)");
        if (missing) {
            // No program gets here (checkAvailable), but the module has to be complete.
            g.define(name, sb + " {\n  a68_error(file, line, \"this part of the module is not available\");\n}\n");
        } else {
            g.external(sb.toString());
        }
        return name;
    }

    /**
     * Whether M is the mode that the names of lists and maps seem to refer to:
     * a structure with the only field ..._runtime_object. Those objects are no
     * structures of the program.
     */
    boolean isOpaque(Moid m) {
        Moid s = JType.base(m);
        return s != null && s.attribute == Attribute.STRUCT_SYMBOL && s.pack != null && s.pack.next == null && s.pack.text != null
                && s.pack.text.replace("_", "").toLowerCase(Locale.ROOT).endsWith("runtimeobject");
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
