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
 * is made when a program accesses the module ({@link #elaboration}). For every public procedure
 * and operator the file has a function with the same parameters, and for every
 * public tag a function that yields its value. Their names consist of the
 * module, the tag and a digest of its mode, so that a program knows them
 * without the module's source.
 */
final class Modules {
    /**
     * The modules whose public procedures and operators get the position of
     * their call, for the errors that the functions of the runtime report.
     */
    private static final Set<String> WITH_POSITION = Set.of("LISTS", "HASHMAPS", "FILES", "REGEX", "TIMES");

    private final CGen g;
    private final Set<String> used = new TreeSet<>();

    Modules(CGen g) {
        this.g = g;
    }

    /** The names of the modules whose functions the generated code calls, in alphabetical order. */
    Set<String> used() {
        return used;
    }

    static boolean takesPosition(String module) {
        return WITH_POSITION.contains(module);
    }

    /** Whether the function of R has parameters for the position of the call. */
    boolean takesPosition(Routine r) {
        if (r.node.attribute != Attribute.ROUTINE_TEXT || g.facts.moduleClause() == null) {
            return false;
        }
        if (!takesPosition(moduleName(g.a68.job.topNode))) {
            return false;
        }
        if (r.parent != g.facts.program()) {
            throw new Unsupported(r.node, "an inner procedure in this module");
        }
        return true;
    }

    // ------------------------------------------------------------------
    // Programs that use a module.
    // ------------------------------------------------------------------

    /** The C function of the public procedure or operator T, which is declared if it is not yet. */
    String function(Tag t, Node at) {
        g.runtimeCalls.checkAvailable(t, at);
        used.add(t.moif.name);
        g.external(signature(t, t.moif.name, at));
        return name(t, t.moif.name);
    }

    /** The C function that yields the value of the public tag T, which is declared if it is not yet. */
    String value(Tag t, Node at) {
        g.runtimeCalls.checkAvailable(t, at);
        used.add(t.moif.name);
        g.external(valueSignature(t, t.moif.name, at));
        return name(t, t.moif.name) + "_v";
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
        return sb.append(takesPosition(module) ? ", const char *file, int line)" : ")").toString();
    }

    private String valueSignature(Tag t, String module, Node at) {
        return CGen.declarator(g.type(t.type, at), name(t, module) + "_v") + "(a68_mut *mut)";
    }

    // ------------------------------------------------------------------
    // The module itself.
    // ------------------------------------------------------------------

    /**
     * The functions that every module has, for one whose declarations are
     * elaborated by the text BODY. The prelude, called where the module is
     * accessed, elaborates it for the first of the accesses that are active,
     * after the text BEFORE, the preludes of the modules that it accesses.
     * The postlude, called when an access ends, executes the text AFTER for
     * the last of them. The declarations can be used after that too; a module
     * that is used without an access is elaborated then.
     */
    String elaboration(String module, CharSequence body, CharSequence before, CharSequence after) {
        return """
                static a68_obj *elaborate(a68_mut *mut) {
                %s}

                /* The collector finds the frame here and does not move it. */
                static a68_obj *module_frame;
                static int64_t accesses;

                %s {
                  a68_enter_module(mut);
                  if (++accesses == 1) {
                %s    module_frame = elaborate(mut);
                  }
                  a68_leave_module();
                }

                %s {
                  a68_enter_module(mut);
                  if (--accesses == 0) {
                %s  }
                  a68_leave_module();
                }

                static a68_obj *module(a68_mut *mut) {
                  if (A68_UNLIKELY(!module_frame))
                    a68m_%s_prelude(mut);
                  return module_frame;
                }
                """.formatted(body, lude(module, true), before, lude(module, false), after, module);
    }

    private static String lude(String module, boolean prelude) {
        return "void a68m_" + module + (prelude ? "_prelude" : "_postlude") + "(a68_mut *mut)";
    }

    /**
     * Call the preludes or the postludes of the modules named in P and its
     * siblings, as GenClauses#revelationLudes: those of access clauses in the
     * controlled clause too.
     */
    void ludes(Node p, boolean prelude) {
        for (; p != null; p = p.next) {
            if (p.attribute != Attribute.MODULE_INDICANT) {
                ludes(p.sub, prelude);
                continue;
            }
            String module = g.facts.moduleOf(p);
            if (module != null) {
                used.add(module);
                g.external(lude(module, prelude));
                g.line("a68m_" + module + (prelude ? "_prelude" : "_postlude") + "(mut);");
            }
        }
    }

    /** The functions for the public tag T of the module that is being compiled. */
    String entries(Tag t, Node at) {
        String module = moduleName(g.a68.job.topNode);
        JType type = g.type(t.type, at);
        Node text = g.facts.staticProc(t);
        Routine r = text == null ? null : g.routineFor(text);
        StringBuilder sb = new StringBuilder("\n").append(valueSignature(t, module, at)).append(" {\n  ");
        boolean position = r != null && takesPosition(r);
        Node hole = g.facts.javaProc(t);
        String math = hole == null ? null : g.runtimeCalls.mathCaller(hole);
        String runtime = hole == null || math != null ? null : g.runtimeCalls.function(hole);
        if (math != null) {
            sb.append("return a68_proc(mut, (void *)").append(math).append(", 0);\n}\n");
        } else if (runtime != null) {
            sb.append("return a68_proc(mut, (void *)").append(name(t, module)).append("_f, 0);\n}\n");
        } else if (r != null) {
            sb.append("return a68_proc(mut, (void *)").append(CGen.function(r)).append(position ? "_v" : "")
                    .append(", module(mut));\n}\n");
        } else {
            sb.append("return module(mut)->s[").append(g.facts.frameSlot(t) + 1).append("].")
                    .append(CGen.member(type)).append(";\n}\n");
        }
        if (type != JType.PROC) {
            return sb.toString();
        }
        JType result = g.type(JType.base(t.type).sub, at);
        StringBuilder values = new StringBuilder();
        StringBuilder parameters = new StringBuilder();
        StringBuilder types = new StringBuilder(CGen.ctype(result)).append(" (*)(a68_mut *, a68_obj *");
        int i = 0;
        for (Pack z = JType.base(t.type).pack; z != null; z = z.next) {
            parameters.append(", ").append(CGen.declarator(g.type(z.type, at), "p" + i));
            values.append(", p").append(i++);
            types.append(", ").append(CGen.ctype(g.type(z.type, at)));
        }
        if (position) {
            // As a value it cannot know the position of its calls.
            String f = CGen.function(r);
            sb.insert(0, "\nstatic " + CGen.declarator(result, f + "_v") + "(a68_mut *mut, a68_obj *env" + parameters + ") {\n  "
                    + (result == JType.VOID ? "" : "return ") + f + "(mut, env" + values + ", " + g.where(text) + ");\n}\n");
            values.append(", file, line");
        }
        if (runtime != null) {
            sb.insert(0, "\nstatic " + CGen.declarator(result, name(t, module) + "_f") + "(a68_mut *mut, a68_obj *env" + parameters + ") {\n  "
                    + (result == JType.VOID ? "" : "return ") + runtime + "(mut" + values + ", " + g.where(hole) + ");\n}\n");
        }
        sb.append('\n').append(signature(t, module, at)).append(" {\n");
        String call;
        if (math != null) {
            call = math + "(mut, 0" + values + ")";
        } else if (runtime != null) {
            call = runtime + "(mut" + values + (takesPosition(module) ? ", file, line)" : ", " + g.where(hole) + ")");
        } else if (r != null) {
            call = CGen.function(r) + "(mut, module(mut)" + values + ")";
        } else {
            sb.append("  a68_obj *proc = a68_callee(").append(name(t, module)).append("_v(mut));\n");
            call = "((" + types + "))proc->s[0].p)(mut, proc->s[1].p" + values + ")";
        }
        return sb.append(result == JType.VOID ? "  " : "  return ").append(call).append(";\n}\n").toString();
    }

    /** The name of the module that is defined below P. */
    static String moduleName(Node p) {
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
