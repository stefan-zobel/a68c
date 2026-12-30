// a68c C backend: modules.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.HexFormat;
import java.util.Set;
import java.util.TreeSet;

import a68j.front.Attribute;
import a68j.front.Node;
import a68j.front.Pack;
import a68j.front.Tag;
import a68j.jvm.Facts;
import a68j.jvm.Gen.Routine;
import a68j.jvm.Gen.Unsupported;
import a68j.jvm.JType;

/**
 * A module is a C file of its own. Its declarations live in one frame, which
 * is made when a program first uses the module. For every public procedure
 * and operator the file has a function with the same parameters, and for every
 * public tag a function that yields its value. Their names consist of the
 * module, the tag and a digest of its mode, so that a program knows them
 * without the module's source.
 */
final class Modules {
    /** The modules that the C back end can compile. */
    private static final Set<String> KNOWN = Set.of("STANDARD");

    private final CGen g;
    private final Set<String> used = new TreeSet<>();

    Modules(CGen g) {
        this.g = g;
    }

    /** The names of the modules whose functions the generated code calls, in alphabetical order. */
    Set<String> used() {
        return used;
    }

    /** Check that the back end has the modules that are named below P. */
    void check(Node p) {
        for (; p != null; p = p.next) {
            if (p.attribute == Attribute.MODULE_DECLARATION && (g.facts.moduleHas(Attribute.POSTLUDE_PART)
                    || g.facts.moduleHas(Attribute.REVELATION_PART))) {
                throw new Unsupported(p, "module with a revelation or a postlude");
            }
            if (p.attribute == Attribute.DEF_PART) {
                continue;
            }
            if (p.attribute == Attribute.MODULE_INDICANT && !p.symbol().equalsIgnoreCase("POSIX")
                    && !KNOWN.contains(p.symbol().toUpperCase(java.util.Locale.ROOT))) {
                throw new Unsupported(p, "module " + p.symbol());
            }
            check(p.sub);
        }
    }

    // ------------------------------------------------------------------
    // Programs that use a module.
    // ------------------------------------------------------------------

    /** The C function of the public procedure or operator T, which is declared if it is not yet. */
    String function(Tag t, Node at) {
        use(t, at);
        g.external(signature(t, t.moif.name, at));
        return name(t, t.moif.name);
    }

    /** The C function that yields the value of the public tag T, which is declared if it is not yet. */
    String value(Tag t, Node at) {
        use(t, at);
        g.external(valueSignature(t, t.moif.name, at));
        return name(t, t.moif.name) + "_v";
    }

    private void use(Tag t, Node at) {
        if (!KNOWN.contains(t.moif.name)) {
            throw new Unsupported(at, "module " + t.moif.name);
        }
        used.add(t.moif.name);
    }

    private String name(Tag t, String module) {
        String key = g.facts.moduleKey(t);
        try {
            byte[] sha = MessageDigest.getInstance("SHA-256").digest(key.getBytes(StandardCharsets.UTF_8));
            return "a68m_" + module + "_" + Facts.mangle(Facts.name(t)).replaceAll("[^A-Za-z0-9]", "_") + "_"
                    + HexFormat.of().formatHex(sha, 0, 8);
        } catch (NoSuchAlgorithmException e) {
            throw new IllegalStateException(e);
        }
    }

    private String signature(Tag t, String module, Node at) {
        StringBuilder sb = new StringBuilder(CGen.declarator(g.type(JType.base(t.type).sub, at), name(t, module)))
                .append("(a68_mut *mut");
        int i = 0;
        for (Pack z = JType.base(t.type).pack; z != null; z = z.next) {
            sb.append(", ").append(CGen.declarator(g.type(z.type, at), "p" + i++));
        }
        return sb.append(')').toString();
    }

    private String valueSignature(Tag t, String module, Node at) {
        return CGen.declarator(g.type(t.type, at), name(t, module) + "_v") + "(a68_mut *mut)";
    }

    // ------------------------------------------------------------------
    // The module itself.
    // ------------------------------------------------------------------

    /** The function with the text BODY that elaborates the module, and the one that yields its frame. */
    String elaboration(CharSequence body) {
        return """
                static a68_obj *elaborate(a68_mut *mut) {
                """ + body + """
                }

                /* The collector finds the frame here and does not move it. */
                static a68_obj *module_frame;

                static a68_obj *module(a68_mut *mut) {
                  if (A68_UNLIKELY(!module_frame))
                    module_frame = elaborate(mut);
                  return module_frame;
                }
                """;
    }

    /** The functions for the public tag T of the module that is being compiled. */
    String entries(Tag t, Node at) {
        String module = moduleName(g.a68.job.topNode);
        JType type = g.type(t.type, at);
        Node text = g.facts.staticProc(t);
        Routine r = text == null ? null : g.routineFor(text);
        StringBuilder sb = new StringBuilder("\n").append(valueSignature(t, module, at)).append(" {\n  ");
        if (r != null) {
            sb.append("return a68_proc(mut, (void *)").append(CGen.function(r)).append(", module(mut));\n}\n");
        } else {
            sb.append("return module(mut)->s[").append(g.facts.frameSlot(t) + 1).append("].")
                    .append(CGen.member(type)).append(";\n}\n");
        }
        if (type != JType.PROC) {
            return sb.toString();
        }
        JType result = g.type(JType.base(t.type).sub, at);
        StringBuilder values = new StringBuilder();
        StringBuilder types = new StringBuilder(CGen.ctype(result)).append(" (*)(a68_mut *, a68_obj *");
        int i = 0;
        for (Pack z = JType.base(t.type).pack; z != null; z = z.next) {
            values.append(", p").append(i++);
            types.append(", ").append(CGen.ctype(g.type(z.type, at)));
        }
        sb.append('\n').append(signature(t, module, at)).append(" {\n");
        String call;
        if (r != null) {
            call = CGen.function(r) + "(mut, module(mut)" + values + ")";
        } else {
            sb.append("  a68_obj *proc = a68_callee(").append(name(t, module)).append("_v(mut));\n");
            call = "((" + types + "))proc->s[0].p)(mut, proc->s[1].p" + values + ")";
        }
        return sb.append(result == JType.VOID ? "  " : "  return ").append(call).append(";\n}\n").toString();
    }

    private static String moduleName(Node p) {
        for (; p != null; p = p.next) {
            if (p.attribute == Attribute.DEFINING_MODULE_INDICANT) {
                return p.symbol().toUpperCase(java.util.Locale.ROOT);
            }
            String n = p.attribute == Attribute.DEF_PART ? null : moduleName(p.sub);
            if (n != null) {
                return n;
            }
        }
        return null;
    }
}
