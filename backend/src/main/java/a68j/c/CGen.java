// a68j C backend: modes, frames, identifiers and dispatch.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

import a68j.front.A68;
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

/**
 * Generates C from the tree of a particular program, for the runtime in the
 * directory runtime (see runtime/a68.h and runtime/a68_object.h). The
 * semantics are those of the JVM back end (a68j.jvm.Gen), whose analyses are
 * shared through {@link Facts}.
 *
 * <p>The methods for units emit statements and return an operand: a constant
 * or the name of a C variable that nothing changes afterwards, or null for a
 * value of mode VOID. So every intermediate value has a variable of its own,
 * and the units are elaborated from left to right, an order that C leaves
 * open within an expression.
 *
 * <p>Every routine text becomes a C function with the parameters {@code mut}
 * (the connection of the thread to the heap), {@code env} (the frame of the
 * enclosing routine) and those of the routine text. Its variable {@code fr}
 * is its frame, or {@code env} if it needs none ({@link Facts#hasFrame}).
 */
public final class CGen {
    final A68 a68;
    final Facts facts;
    final Units units = new Units(this);
    final Clauses clauses = new Clauses(this);
    final Decls decls = new Decls(this);
    final Operators operators = new Operators(this);

    /** The routine that is being generated. */
    Routine cur;

    private final StringBuilder types = new StringBuilder();
    private final StringBuilder prototypes = new StringBuilder();
    private final StringBuilder functions = new StringBuilder();
    private StringBuilder body = new StringBuilder();
    private int indent;
    private int temps;

    private final ArrayDeque<Routine> work = new ArrayDeque<>();
    private final Set<Routine> scheduled = new HashSet<>();
    /** The C variables of the tags that live in one. */
    private final Map<Tag, String> variables = new IdentityHashMap<>();
    /** The variables (of a mode REF M) whose name is their own location, never NIL. */
    final Set<Tag> ownLocations = java.util.Collections.newSetFromMap(new IdentityHashMap<>());
    private final Map<Moid, String> descriptors = new IdentityHashMap<>();
    private final Map<String, String> files = new java.util.LinkedHashMap<>();

    private final Map<Node, Integer> order = new IdentityHashMap<>();
    private final Map<Tag, Integer> firstUse = new IdentityHashMap<>();

    public CGen(A68 a68, String sourceFile) {
        this.a68 = a68;
        this.facts = new Facts(a68, sourceFile);
    }

    /** The C source of the program. */
    public String compile() {
        Node top = a68.job.topNode;
        number(top);
        Routine program = facts.program();
        cur = program;
        indent = 1;
        line("a68_obj *env = 0;");
        makeFrame(program);
        unit(top);
        functions.append("void a68_program(a68_mut *mut) {\n").append(body).append("}\n");
        while (!work.isEmpty()) {
            routine(work.poll());
        }
        StringBuilder out = new StringBuilder("/* Generated from Algol 68 by a68c. */\n\n#include \"a68.h\"\n\n");
        files.forEach((name, id) -> out.append("static const char ").append(id).append("[] = ")
                .append(quote(name.getBytes(java.nio.charset.StandardCharsets.ISO_8859_1))).append(";\n"));
        return out.append(types).append('\n').append(prototypes).append('\n').append(functions).toString();
    }

    private void number(Node p) {
        for (; p != null; p = p.next) {
            order.put(p, order.size());
            if (p.tag != null && p.attribute != Attribute.DEFINING_IDENTIFIER
                    && p.attribute != Attribute.DEFINING_OPERATOR) {
                firstUse.putIfAbsent(p.tag, order.size());
            }
            number(p.sub);
        }
    }

    /** Whether the identifier defined at DEF can be seen before its declaration is elaborated. */
    boolean visibleBefore(Node def) {
        Integer use = firstUse.get(def.tag);
        return facts.frameSlot(def.tag) >= 0 || use != null && use < order.get(def);
    }

    // ------------------------------------------------------------------
    // Output.
    // ------------------------------------------------------------------

    void line(String s) {
        body.append("  ".repeat(indent)).append(s).append('\n');
    }

    /** A line that ends with an opening brace. */
    void open(String s) {
        line(s);
        indent++;
    }

    void close(String s) {
        indent--;
        line(s);
    }

    /** A line between two parts of a block, such as "} else {". */
    void middle(String s) {
        close(s);
        indent++;
    }

    /** A new variable for the value EXPR of the type T. */
    String temp(JType t, String expr) {
        String v = "t" + temps++;
        line(declarator(t, v) + " = " + expr + ";");
        return v;
    }

    /** A new variable that the branches of a clause set to its value of mode M; null for VOID. */
    String result(Moid m, Node at) {
        JType t = type(m, at);
        return t == JType.VOID ? null : temp(t, "0");
    }

    void set(String result, String value) {
        if (result != null) {
            line(result + " = " + value + ";");
        }
    }

    // ------------------------------------------------------------------
    // Modes.
    // ------------------------------------------------------------------

    /** The representation of the mode M, if the C back end has it. */
    JType type(Moid m, Node at) {
        JType t = JType.of(a68, m);
        switch (t) {
            case ROW -> throw new Unsupported(at, "row");
            case UNION -> throw new Unsupported(at, "union");
            case OBJECT -> throw new Unsupported(at, "mode " + JType.base(m).attribute);
            default -> {
                return t;
            }
        }
    }

    static String ctype(JType t) {
        return switch (t) {
            case VOID -> "void";
            case BOOL, INT -> "int32_t";
            case LONG -> "int64_t";
            case FLOAT -> "float";
            case DOUBLE -> "double";
            default -> "a68_obj *";
        };
    }

    static String declarator(JType t, String name) {
        String c = ctype(t);
        return c.endsWith("*") ? c + name : c + " " + name;
    }

    /** The member of a68_slot for values of the type T. */
    static String member(JType t) {
        return switch (t) {
            case BOOL, INT -> "i";
            case LONG -> "l";
            case FLOAT -> "f";
            case DOUBLE -> "d";
            default -> "p";
        };
    }

    /** The descriptor of the structures of mode M. */
    String descriptor(Moid m, Node at) {
        Moid s = JType.base(m);
        String known = descriptors.get(s);
        if (known != null) {
            return known;
        }
        List<Integer> pointers = new ArrayList<>();
        List<Integer> chars = new ArrayList<>();
        List<String> parts = new ArrayList<>();
        int n = 0;
        for (Pack f = s.pack; f != null; f = f.next, n++) {
            JType t = type(f.type, at);
            if (!t.isPrimitive()) {
                pointers.add(n);
            }
            if (t == JType.STRUCT) {
                parts.add("{" + n + ", &" + descriptor(f.type, at) + "}");
            }
            if (JType.base(f.type) == a68.modes.CHAR) {
                chars.add(n);
            }
        }
        String name = "struct_" + descriptors.size();
        describe(name, n, pointers, parts, chars);
        descriptors.put(s, name);
        return name;
    }

    private void describe(String name, int slots, List<Integer> pointers, List<String> parts, List<Integer> chars) {
        types.append("static const a68_desc ").append(name).append(" = {A68_SIZE(").append(slots).append("), ")
                .append(slots).append(", ").append(pointers.size()).append(", ").append(parts.size()).append(", ")
                .append(chars.size()).append(",\n  ")
                .append(array("uint16_t", pointers)).append(", ")
                .append(array("a68_part", parts)).append(", ")
                .append(array("uint16_t", chars)).append("};\n");
    }

    private static String array(String type, List<?> elements) {
        if (elements.isEmpty()) {
            return "0";
        }
        return "(const " + type + "[]){"
                + String.join(", ", elements.stream().map(Object::toString).toList()) + "}";
    }

    // ------------------------------------------------------------------
    // Constants.
    // ------------------------------------------------------------------

    static String constant(Object v) {
        return switch (v) {
            case Boolean b -> b ? "1" : "0";
            case Integer i -> i == Integer.MIN_VALUE ? "INT32_MIN" : i < 0 ? "(" + i + ")" : i.toString();
            case Long l -> l == Long.MIN_VALUE ? "INT64_MIN" : "INT64_C(" + l + ")";
            case Float f -> f.isNaN() ? "NAN" : f.isInfinite() ? f > 0 ? "INFINITY" : "(-INFINITY)"
                    : "(" + Float.toHexString(f) + "f)";
            case Double d -> d.isNaN() ? "(double)NAN" : d.isInfinite() ? d > 0 ? "(double)INFINITY" : "(-(double)INFINITY)"
                    : "(" + Double.toHexString(d) + ")";
            default -> throw new IllegalArgumentException(v.getClass().getName());
        };
    }

    static String quote(byte[] text) {
        StringBuilder sb = new StringBuilder("\"");
        for (byte b : text) {
            int c = b & 0xff;
            if (c < ' ' || c > '~' || c == '"' || c == '\\' || c == '?') {
                sb.append(String.format("\\%03o", c));
            } else {
                sb.append((char) c);
            }
        }
        return sb.append('"').toString();
    }

    /** The arguments "file, line" for a runtime error at P. */
    String where(Node p) {
        String file = "a68c";
        int number = 0;
        if (p != null && p.info != null && p.info.line != null) {
            file = p.info.line.filename;
            number = p.info.line.number;
        }
        return files.computeIfAbsent(file, k -> "file_" + files.size()) + ", " + number;
    }

    // ------------------------------------------------------------------
    // Routines and frames.
    // ------------------------------------------------------------------

    static String function(Routine r) {
        return r.method;
    }

    /** The C function of the routine text TEXT, which is generated if it is not yet. */
    Routine routineFor(Node text) {
        Routine r = facts.routineOf(text);
        if (scheduled.add(r)) {
            prototypes.append(signature(r)).append(";\n");
            work.add(r);
        }
        return r;
    }

    private String signature(Routine r) {
        StringBuilder sb = new StringBuilder("static ")
                .append(declarator(type(r.node.type.sub, r.node), function(r))).append("(a68_mut *mut, a68_obj *env");
        for (Tag t : Facts.parameters(r.node)) {
            sb.append(", ").append(declarator(type(t.type, r.node), variable(t)));
        }
        return sb.append(')').toString();
    }

    private void routine(Routine r) {
        cur = r;
        body = new StringBuilder();
        indent = 1;
        temps = 0;
        if (facts.hasFrame(r)) {
            makeFrame(r);
        } else {
            line("a68_obj *fr = env;");
        }
        for (Tag t : Facts.parameters(r.node)) {
            int slot = facts.frameSlot(t);
            if (slot >= 0) {
                // Nothing was allocated since the frame: no write barrier.
                line("fr->s[" + (slot + 1) + "]." + member(type(t.type, r.node)) + " = " + variable(t) + ";");
            }
        }
        Node unit = r.node.sub;
        while (unit.next != null) {
            unit = unit.next;
        }
        Moid ret = r.node.type.sub;
        String v = adjust(unit(unit), unit.type, ret, unit);
        line(v == null ? "return;" : "return " + v + ";");
        functions.append('\n').append(signature(r)).append(" {\n").append(body).append("}\n");
    }

    private void makeFrame(Routine r) {
        List<Integer> pointers = new ArrayList<>(List.of(0));
        r.frameSlots.forEach((t, slot) -> {
            if (!JType.of(a68, t.type).isPrimitive()) {
                pointers.add(slot + 1);
            }
        });
        java.util.Collections.sort(pointers);
        String name = "frame_" + function(r);
        describe(name, r.frameSlots.size() + 1, pointers, List.of(), List.of());
        line("a68_obj *fr = a68_new(mut, &" + name + ");");
        line("fr->s[0].p = env;");
    }

    /** The frame of the routine OWNER, which encloses the current one. */
    String frame(Routine owner) {
        String f = "fr";
        for (Routine x = cur; x != owner; x = x.parent) {
            if (x == null) {
                throw new IllegalStateException("routine not enclosing");
            }
            if (facts.hasFrame(x)) {
                f = "((a68_obj *)" + f + "->s[0].p)";
            }
        }
        return f;
    }

    boolean encloses(Routine r) {
        for (Routine x = cur; x != null; x = x.parent) {
            if (x == r) {
                return true;
            }
        }
        return false;
    }

    // ------------------------------------------------------------------
    // Identifiers.
    // ------------------------------------------------------------------

    private String variable(Tag t) {
        return variables.computeIfAbsent(t, k -> "v" + variables.size());
    }

    /** The type of the C variable (or slot) of T: a direct variable holds the value itself. */
    private JType holder(Tag t, Node at) {
        return type(facts.isDirect(t) ? JType.base(t.type).sub : t.type, at);
    }

    /** The value of T; that of the variable itself if it is direct. */
    String load(Tag t, Node at) {
        Node text = facts.staticProc(t);
        if (text != null) {
            Routine r = routineFor(text);
            return temp(JType.PROC, "a68_proc(mut, (void *)" + function(r) + ", " + frame(r.parent) + ")");
        }
        JType jt = holder(t, at);
        int slot = facts.frameSlot(t);
        if (slot >= 0) {
            return temp(jt, frame(facts.owner(t)) + "->s[" + (slot + 1) + "]." + member(jt));
        }
        if (!variables.containsKey(t)) {
            throw new Unsupported(at, "use of identifier before its declaration was compiled");
        }
        return facts.isDirect(t) ? temp(jt, variable(t)) : variable(t);
    }

    /** At the start of the range of T: its C variable with an initial value. */
    void declare(Tag t, String value, Node at) {
        if (facts.frameSlot(t) >= 0) {
            store(t, value, at);
        } else {
            line(declarator(holder(t, at), variable(t)) + " = " + value + ";");
        }
    }

    void store(Tag t, String value, Node at) {
        int slot = facts.frameSlot(t);
        if (slot < 0) {
            line(variable(t) + " = " + value + ";");
            return;
        }
        String f = frame(facts.owner(t));
        String s = f + "->s[" + (slot + 1) + "]";
        JType jt = holder(t, at);
        if (jt.isPrimitive()) {
            line(s + "." + member(jt) + " = " + value + ";");
        } else {
            line("a68_store(mut, " + f + ", &" + s + ", " + value + ");");
        }
    }

    // ------------------------------------------------------------------
    // Values.
    // ------------------------------------------------------------------

    /** VALUE of mode FROM where a value of mode TO is needed. */
    String adjust(String value, Moid from, Moid to, Node at) {
        JType f = JType.of(a68, from);
        JType t = JType.of(a68, to);
        if (t == JType.VOID) {
            return null;
        }
        if (f != t) {
            throw new Unsupported(at, "conversion " + f + " -> " + t);
        }
        return value;
    }

    /** The value SKIP of mode M. */
    String skip(Moid m, Node at) {
        JType t = type(m, at);
        if (JType.base(m) == a68.modes.CHAR) {
            return "32";
        }
        return switch (t) {
            case VOID -> null;
            case STRUCT -> temp(t, "a68_skip_struct(mut, &" + descriptor(m, at) + ")");
            default -> "0";
        };
    }

    /** A structure is copied when it gets a new holder, unless the unit P made it. */
    String copy(String value, Node p, Moid m) {
        if (JType.of(a68, m) != JType.STRUCT || facts.needsNoCopy(p)) {
            return value;
        }
        return temp(JType.STRUCT, "a68_copy_struct(mut, " + value + ")");
    }

    /** A new location for a value of mode M, which is SKIP at first. */
    String generate(Moid m, Node at) {
        JType t = type(m, at);
        if (t == JType.STRUCT) {
            return skip(m, at);
        }
        String v = temp(JType.REF, "a68_new(mut, &" + (t.isPrimitive() ? "a68_plain_cell" : "a68_pointer_cell") + ")");
        if (JType.base(m) == a68.modes.CHAR) {
            line(v + "->s[0].i = 32;");
        }
        return v;
    }

    // ------------------------------------------------------------------
    // Dispatch.
    // ------------------------------------------------------------------

    String unit(Node p) {
        return switch (p.attribute) {
            case PACKET, PARTICULAR_PROGRAM -> {
                Node s = p.sub;
                while (s.attribute != Attribute.ENCLOSED_CLAUSE) {
                    s = s.attribute == Attribute.PARTICULAR_PROGRAM ? s.sub : s.next;
                    if (s == null) {
                        throw new Unsupported(p, "module packet");
                    }
                }
                unit(s);
                yield null;
            }
            case ENCLOSED_CLAUSE, UNIT, TERTIARY, SECONDARY, PRIMARY -> {
                String v = unit(p.sub);
                yield p.type == null ? v : adjust(v, Gen.mode(p.sub), p.type, p);
            }
            case CLOSED_CLAUSE -> clauses.closed(p);
            case SERIAL_CLAUSE -> clauses.serial(p, p.type);
            case CONDITIONAL_CLAUSE -> clauses.conditional(p);
            case CASE_CLAUSE -> clauses.integerCase(p);
            case LOOP_CLAUSE -> clauses.loop(p);
            case COLLATERAL_CLAUSE -> clauses.collateral(p);
            case PARALLEL_CLAUSE -> clauses.parallel(p);
            case ACCESS_CLAUSE -> clauses.access(p);
            case JUMP -> clauses.jump(p);
            case LABELED_UNIT -> {
                Node u = p.sub.next;
                yield adjust(unit(u), Gen.mode(u), p.type, p);
            }
            case ASSERTION -> clauses.assertion(p);
            case DENOTATION, INT_DENOTATION, REAL_DENOTATION, BITS_DENOTATION, ROW_CHAR_DENOTATION, TRUE_SYMBOL,
                 FALSE_SYMBOL, LONGETY, SHORTETY, EMPTY_SYMBOL -> units.denotation(p);
            case SKIP -> skip(p.type, p);
            case NIHIL -> JType.of(a68, p.type) == JType.VOID ? null : "0";
            case IDENTIFIER -> units.identifier(p);
            case FORMULA -> units.formula(p);
            case MONADIC_FORMULA -> units.monadicFormula(p);
            case ASSIGNATION -> units.assignation(p, true);
            case IDENTITY_RELATION -> units.identityRelation(p);
            case AND_FUNCTION, OR_FUNCTION -> units.logicFunction(p);
            case SELECTION -> units.selection(p);
            case CAST -> {
                Node e = p.sub.next;
                yield adjust(unit(e), e.type, p.type, p);
            }
            case CALL -> units.call(p);
            case GENERATOR -> generate(p.type.sub, p);
            case ROUTINE_TEXT -> {
                Routine r = routineFor(p);
                yield temp(JType.PROC, "a68_proc(mut, (void *)" + function(r) + ", fr)");
            }
            case DEREFERENCING -> units.dereferencing(p);
            case DEPROCEDURING -> units.deproceduring(p);
            case WIDENING -> units.widening(p);
            case VOIDING -> units.voiding(p);
            case DECLARATION_LIST, IDENTITY_DECLARATION, VARIABLE_DECLARATION, PROCEDURE_DECLARATION,
                 PROCEDURE_VARIABLE_DECLARATION, OPERATOR_DECLARATION, BRIEF_OPERATOR_DECLARATION,
                 MODE_DECLARATION, PRIORITY_DECLARATION -> {
                decls.declaration(p);
                yield null;
            }
            default -> throw new Unsupported(p, p.attribute.name());
        };
    }
}
