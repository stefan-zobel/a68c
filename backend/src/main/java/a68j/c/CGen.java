// a68c C backend: modes, frames, identifiers and dispatch.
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
import a68j.front.MoidsCheck;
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
    final Rows rows = new Rows(this);
    final StackRows stackRows = new StackRows(this);
    final OwnStructs ownStructs = new OwnStructs(this);
    final StackCells stackCells = new StackCells(this);
    final Modules modules = new Modules(this);
    final NewValues newValues = new NewValues(this);
    final PartialCalls partialCalls = new PartialCalls(this);
    final FormatTexts formatTexts = new FormatTexts(this);
    final Straightening straightening = new Straightening(this);
    final ForeignC foreignC = new ForeignC(this);
    final RuntimeCalls runtimeCalls = new RuntimeCalls(this);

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
    /** The variables whose location is on the stack, see {@link StackCells}. */
    final Set<Tag> ownCells = java.util.Collections.newSetFromMap(new IdentityHashMap<>());
    private final Map<Moid, String> descriptors = new IdentityHashMap<>();
    private final Map<Moid, String> elementDescriptors = new IdentityHashMap<>();
    private final Map<Integer, String> unitedDescriptors = new java.util.HashMap<>();
    private final Set<String> helpers = new HashSet<>();
    private final Map<String, String> files = new java.util.LinkedHashMap<>();

    private final Map<Node, Integer> order = new IdentityHashMap<>();
    private final Map<Tag, Integer> firstUse = new IdentityHashMap<>();

    public CGen(A68 a68, String sourceFile) {
        this.a68 = a68;
        this.facts = new Facts(a68, sourceFile);
    }

    /** The C source of the program or module. */
    public String compile() {
        Node top = a68.job.topNode;
        number(top);
        Routine program = facts.program();
        Node module = facts.moduleClause();
        clauses.findJumps(top, program);
        stackRows.analyse(top);
        ownStructs.analyse(top);
        stackCells.analyse(top);
        cur = program;
        indent = 1;
        line("a68_obj *env = 0;");
        makeFrame(program);
        if (module != null) {
            clauses.serial(module, a68.modes.VOID);
            line("return fr;");
            CharSequence declarations = body;
            indent = 2;
            body = new StringBuilder();
            modules.ludes(facts.revelation(), true);
            CharSequence before = body;
            body = new StringBuilder();
            Node postlude = facts.postlude();
            if (postlude != null) {
                clauses.yields.put(postlude, a68.modes.VOID);
                line(function(routineFor(postlude)) + "(mut, module_frame);");
            }
            modules.ludes(facts.revelation(), false);
            functions.append(modules.elaboration(Modules.moduleName(top), declarations, before, body));
            facts.publicTags().forEach(t -> functions.append(modules.entries(t, module)));
        } else {
            unit(top);
            functions.append("void a68_program(a68_mut *mut) {\n").append(body).append("}\n");
        }
        while (!work.isEmpty()) {
            routine(work.poll());
        }
        StringBuilder out = new StringBuilder("/* Generated from Algol 68 by a68c. */\n");
        modules.used().forEach(m -> out.append("/* Uses the module ").append(m).append(". */\n"));
        out.append("\n#include \"a68.h\"\n\n");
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

    /** The number of the open blocks. */
    int depth() {
        return indent;
    }

    /** A new variable for the value EXPR of the type T. */
    String temp(JType t, String expr) {
        String v = "t" + temps++;
        line(declarator(t, v) + " = " + expr + ";");
        return v;
    }

    /** The name of a new C variable. */
    String name() {
        return "t" + temps++;
    }

    /** A new variable for an index, EXPR. */
    String int64(String expr) {
        String v = name();
        line("int64_t " + v + " = " + expr + ";");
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
            case ROW -> {
                if (rows.dims(m) > Rows.MAX_DIMS) {
                    throw new Unsupported(at, "row with more than " + Rows.MAX_DIMS + " dimensions");
                }
                return t;
            }
            case OBJECT -> {
                if (JType.base(m) == a68.modes.ROWS) {
                    return JType.UNION;  // a row of any mode
                }
                throw new Unsupported(at, "mode " + JType.base(m).attribute);
            }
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

    /** The C lvalue of type T at ADDRESS. */
    static String place(JType t, String address) {
        String c = ctype(t);
        return "*(" + c + (c.endsWith("*") ? "*" : " *") + ")" + address;
    }

    /** The descriptor of the structures of mode M. */
    String descriptor(Moid m, Node at) {
        Moid s = JType.base(m);
        String known = descriptors.get(s);
        if (known != null) {
            return known;
        }
        // Known from here on: a structure can have rows of its own mode.
        String name = "struct_" + descriptors.size();
        descriptors.put(s, name);
        types.append("static const a68_desc ").append(name).append(";\n");
        List<Integer> pointers = new ArrayList<>();
        List<Integer> chars = new ArrayList<>();
        List<String> parts = new ArrayList<>();
        int n = 0;
        for (Pack f = s.pack; f != null; f = f.next, n++) {
            JType t = type(f.type, at);
            if (!t.isPrimitive()) {
                pointers.add(n);
            }
            if (isPart(t)) {
                parts.add(part(n, f.type, at));
            }
            if (JType.base(f.type) == a68.modes.CHAR) {
                chars.add(n);
            }
        }
        describe(name, n, pointers, parts, chars);
        return name;
    }

    /** Whether values of the type T belong to the object that holds them. */
    static boolean isPart(JType t) {
        return t == JType.STRUCT || t == JType.ROW || t == JType.UNION;
    }

    private String part(int slot, Moid m, Node at) {
        return "{" + slot + switch (JType.of(a68, m)) {
            case ROW -> ", A68_ROW, " + rows.dims(m) + ", &" + elements(m, at);
            case UNION -> ", A68_UNION, 0, &" + united(firstMode(m, at), at);
            default -> ", A68_STRUCT, 0, &" + descriptor(m, at);
        } + "}";
    }

    /** The mode of SKIP of the union M. */
    private static Moid firstMode(Moid m, Node at) {
        Pack p = JType.base(m).pack;
        if (p == null) {
            throw new Unsupported(at, "SKIP of mode ROWS");
        }
        return p.type;
    }

    /** The descriptor of united values that have the mode M, which is no union. */
    String united(Moid m, Node at) {
        int tag = facts.unionTag(m);
        String known = unitedDescriptors.get(tag);
        if (known == null) {
            known = "united_" + unitedDescriptors.size();
            unitedDescriptors.put(tag, known);
            types.append("static const a68_desc ").append(known).append(";\n");
            JType t = type(m, at);
            boolean pointer = t != JType.VOID && !t.isPrimitive();
            boolean character = JType.base(m) == a68.modes.CHAR;
            List<String> parts = isPart(t) ? List.of(part(0, m, at)) : List.of();
            types.append("static const a68_desc ").append(known).append(" = {A68_SIZE(1), 1, ")
                    .append(pointer ? 1 : 0).append(", ").append(parts.size()).append(", ")
                    .append(character ? 1 : 0).append(",\n  ")
                    .append(array("uint16_t", pointer ? List.of(0) : List.of())).append(", ")
                    .append(array("a68_part", parts)).append(", ")
                    .append(array("uint16_t", character ? List.of(0) : List.of())).append(", 0, ")
                    .append(tag).append("};\n");
        }
        return known;
    }

    /** The descriptor of the elements of the rows of mode M. */
    String elements(Moid m, Node at) {
        Moid e = rows.elementMode(m);
        JType t = type(e, at);
        if (!isPart(t)) {
            return t == JType.LONG || t == JType.DOUBLE ? "a68_longs" : t.isPrimitive() ? "a68_ints" : "a68_pointers";
        }
        String known = elementDescriptors.get(e);
        if (known == null) {
            known = "elements_" + elementDescriptors.size();
            elementDescriptors.put(e, known);
            types.append("static const a68_desc ").append(known).append(";\n");
            String part = part(0, e, at);
            types.append("static const a68_desc ").append(known).append(" = {0, 0, 1, 1, 0,\n  0, ")
                    .append(array("a68_part", List.of(part))).append(", 0, 8};\n");
        }
        return known;
    }

    /** The descriptor NAME of objects with SLOTS slots. */
    void describe(String name, int slots, List<Integer> pointers, List<String> parts, List<Integer> chars) {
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

    /** The C function of the routine text (or clause with labels) TEXT, which is generated if it is not yet. */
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
                .append(declarator(type(valueMode(r), r.node), function(r))).append("(a68_mut *mut, a68_obj *env");
        for (Tag t : parameters(r)) {
            sb.append(", ").append(declarator(type(t.type, r.node), variable(t)));
        }
        return sb.append(modules.takesPosition(r) ? ", const char *file, int line)" : ")").toString();
    }

    private static List<Tag> parameters(Routine r) {
        return r.node.attribute == Attribute.ROUTINE_TEXT ? Facts.parameters(r.node) : List.of();
    }

    /** The mode of the value that R yields. */
    private Moid valueMode(Routine r) {
        return Facts.isFormatPart(r) ? r.want : Facts.isParallelUnit(r) ? a68.modes.VOID
                : r.node.attribute == Attribute.ROUTINE_TEXT ? r.node.type.sub : clauses.yields.get(r.node);
    }

    /** Declare the external function with the signature TEXT, if it is not yet declared. */
    void external(String text) {
        if (helpers.add(text)) {
            prototypes.append(text).append(";\n");
        }
    }

    /** The static function NAME with the text TEXT, if it is not yet defined. */
    void define(String name, String text) {
        if (helpers.add(name)) {
            prototypes.append("static ").append(text);
        }
    }

    private void routine(Routine r) {
        cur = r;
        body = new StringBuilder();
        indent = 1;
        temps = 0;
        clauses.start();
        if (facts.hasFrame(r)) {
            makeFrame(r);
        } else {
            line("a68_obj *fr = env;");
        }
        for (Tag t : parameters(r)) {
            int slot = facts.frameSlot(t);
            if (slot >= 0) {
                // Nothing was allocated since the frame: no write barrier.
                line("fr->s[" + (slot + 1) + "]." + member(type(t.type, r.node)) + " = " + variable(t) + ";");
            }
        }
        if (a68.options().parThreads && r.node.attribute == Attribute.ROUTINE_TEXT) {
            // A deep recursion without loops must not hold up a collection.
            line("a68_safepoint(mut);");
        }
        String v;
        if (Facts.isParallelUnit(r)) {
            unit(r.node);
            v = null;
        } else if (Facts.isFormatPart(r)) {
            v = formatTexts.part(r);
        } else if (r.node.attribute == Attribute.ROUTINE_TEXT) {
            Node unit = r.node.sub;
            while (unit.next != null) {
                unit = unit.next;
            }
            v = adjust(unit(unit), unit.type, valueMode(r), unit);
        } else {
            v = clauses.serial(r.node, valueMode(r));
        }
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

    String variable(Tag t) {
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

    /** Whether the current function holds T in a C variable. */
    boolean isLocal(Tag t) {
        return facts.owner(t) == cur && facts.frameSlot(t) < 0 && variables.containsKey(t);
    }

    /** At the start of the range of T: its C variable with an initial value. */
    void declare(Tag t, String value, Node at) {
        if (facts.frameSlot(t) >= 0) {
            store(t, value, at);
        } else {
            JType jt = holder(t, at);
            String name = variable(t);
            // A variable keeps its value when a jump comes from another function.
            line((!clauses.catches(cur) ? declarator(jt, name)
                    : jt.isPrimitive() ? "volatile " + declarator(jt, name) : ctype(jt) + "volatile " + name)
                    + " = " + value + ";");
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
            case UNION -> JType.base(m) == a68.modes.ROWS ? temp(t, "a68_new(mut, &a68_no_value)")
                    : temp(t, "a68_skip_struct(mut, &" + united(firstMode(m, at), at) + ")");
            case ROW -> temp(t, "a68_empty_row(mut, &" + elements(m, at) + ", " + rows.dims(m) + ")");
            default -> "0";
        };
    }

    /**
     * The value of the unit P for an identity or a parameter: a structure or
     * a row is copied, unless it is new or can never change.
     */
    String copy(String value, Node p, Moid m) {
        return facts.needsNoCopy(p) || newValues.isNew(p) ? value : copyValue(value, m, p);
    }

    /** The value of the unit P for a new holder that can change it. */
    String own(String value, Node p, Moid m) {
        return newValues.isNew(p) ? value : copyValue(value, m, p);
    }

    private String copyValue(String value, Moid m, Node at) {
        return switch (JType.of(a68, m)) {
            case STRUCT -> temp(JType.STRUCT, "a68_copy_struct(mut, " + value + ")");
            case ROW -> temp(JType.ROW, "a68_copy_row(mut, " + value + ", &" + elements(m, at) + ")");
            case UNION -> temp(JType.UNION, "a68_copy_union(mut, " + value + ")");
            default -> value;
        };
    }

    /**
     * The name that a generator for mode M makes, with the BOUNDS of the
     * declarer ({@link Rows#bounds}). The first value is that of
     * {@link Rows#initial}.
     */
    String generate(Moid m, List<String[]> bounds, Node at) {
        JType t = type(m, at);
        if (JType.base(m).hasRows) {
            String v = rows.initial(m, bounds.iterator(), at);
            return t == JType.STRUCT ? v : temp(JType.REF, "a68_location(mut, " + v + ")");
        }
        if (t == JType.STRUCT) {
            return zero(m, at);
        }
        if (t == JType.UNION) {
            return temp(JType.REF, "a68_location(mut, " + zero(m, at) + ")");
        }
        String v = temp(JType.REF, "a68_new(mut, &" + (t.isPrimitive() ? "a68_plain_cell" : "a68_pointer_cell") + ")");
        if (JType.base(m) == a68.modes.CHAR) {
            line(v + "->s[0].i = 32;");
        }
        return v;
    }

    /** The same as {@link #skipLocation}, on the stack; in the block of the variable. */
    String stackLocation(Moid m) {
        String cell = name();
        line("a68_cell " + cell + " = A68_STACK_CELL(" + (JType.base(m) == a68.modes.CHAR ? "32" : "0") + ");");
        return "(a68_obj *)&" + cell;
    }

    /** The name of a variable of mode M without rows that holds SKIP. */
    String skipLocation(Moid m, Node at) {
        return switch (type(m, at)) {
            case STRUCT -> skip(m, at);
            case UNION -> temp(JType.REF, "a68_location(mut, " + skip(m, at) + ")");
            default -> generate(m, List.of(), at);
        };
    }

    /** A structure or united value of mode M without rows as a generator makes it: filled with zeroes. */
    String zero(Moid m, Node at) {
        JType t = type(m, at);
        return temp(t, "a68_zero_struct(mut, &"
                + (t == JType.STRUCT ? descriptor(m, at) : united(firstMode(m, at), at)) + ")");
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
            case CONFORMITY_CLAUSE -> clauses.conformity(p);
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
            case GENERATOR -> generate(p.type.sub, rows.bounds(p.sub.next, p.type.sub, p), p);
            case SLICE -> rows.slice(p);
            case ROWING -> rows.rowing(p);
            case ROUTINE_TEXT -> {
                Routine r = routineFor(p);
                yield temp(JType.PROC, "a68_proc(mut, (void *)" + function(r) + ", fr)");
            }
            case FORMAT_TEXT -> formatTexts.formatText(p);
            case FORMAL_HOLE -> {
                if (MoidsCheck.isJavaHole(p)) {
                    throw new Unsupported(p, "nest Runtime");
                }
                yield foreignC.hole(p);
            }
            case DEREFERENCING -> units.dereferencing(p);
            case PROCEDURING -> clauses.proceduring(p);
            case DEPROCEDURING -> units.deproceduring(p);
            case UNITING -> units.uniting(p);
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
