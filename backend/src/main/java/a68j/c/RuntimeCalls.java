// a68c C backend: the functions of the runtime for the bundled modules.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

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
 * The bundled modules Lists and Hashmaps bind the Java methods of a68j with
 * {@code nest Java "a68j.jlib.CLASS.METHOD"}. For the C back end the runtime
 * has functions {@code a68_jlib_CLASS_METHOD} that do the same. They have the
 * parameters of the Algol 68 procedure and get the position for an error:
 * that of the call of the module's procedure ({@link Modules#takesPosition}).
 */
final class RuntimeCalls {
    private static final Pattern METHOD = Pattern.compile("a68j\\.jlib\\.(\\w+(?:List|Map))\\.(\\w+)");

    private final CGen g;

    RuntimeCalls(CGen g) {
        this.g = g;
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
