// a68j JVM backend: the analyses that the C backend shares.
// Licensed under the GNU GPL, version 3 or later.

package a68j.jvm;

import java.util.List;

import a68j.front.A68;
import a68j.front.Attribute;
import a68j.front.Moid;
import a68j.front.Node;
import a68j.front.Tag;

/**
 * What the analyses of the JVM back end ({@link Capture}, {@link Direct}) and
 * its naming of the standard operators ({@link Intrinsics}) know about a
 * program, for the C back end (a68j.c), which shares them. No class file is
 * generated.
 */
public final class Facts {
    private final Gen g;
    private final Gen.Routine program;

    /** Analyse the particular program of A68, which was parsed without errors. */
    public Facts(A68 a68, String sourceFile) {
        g = new Gen(a68, "Program", sourceFile);
        Node top = a68.job.topNode;
        program = new Gen.Routine(0, top, null, "program");
        g.routines.add(program);
        g.routineOf.put(top, program);
        Capture.analyse(g, top, program);
        g.direct = Direct.analyse(g, top);
    }

    public Gen.Routine program() {
        return program;
    }

    /** The routine of the node P (a routine text), or null if it has none of its own. */
    public Gen.Routine routineOf(Node p) {
        return g.routineOf.get(p);
    }

    /** The routine in which T is declared, or null for a tag of the standard environment. */
    public Gen.Routine owner(Tag t) {
        return g.owner(t);
    }

    /** The slot of T in the frame of its routine, or -1 if no inner routine uses it. */
    public int frameSlot(Tag t) {
        Gen.Routine r = g.owner(t);
        Integer s = r == null ? null : r.frameSlots.get(t);
        return s == null ? -1 : s;
    }

    public boolean hasFrame(Gen.Routine r) {
        return r.hasFrame();
    }

    /** Whether the variable T is kept without a location (see {@link Direct}). */
    public boolean isDirect(Tag t) {
        return g.direct.contains(t);
    }

    /** The direct variable denoted by P, or null. */
    public Tag directVariable(Node p) {
        return Direct.of(g, p);
    }

    /** The routine text of T if it is a procedure or operator that cannot change, or null. */
    public Node staticProc(Tag t) {
        return t == null ? null : g.staticProcs.get(t);
    }

    /** Whether the variable T gets its location when its range is entered. */
    public static boolean cellAtEntry(Tag t) {
        return GenDecls.cellAtEntry(t);
    }

    public boolean isIntrinsic(Tag t) {
        return g.isIntrinsic(t);
    }

    /** Whether T comes from a module other than POSIX. */
    public static boolean isModuleTag(Tag t) {
        return Intrinsics.isModuleTag(t);
    }

    public static String name(Tag t) {
        return Intrinsics.name(t);
    }

    /** The name of a standard operator with the codes of its operands, such as {@code opabs_i}. */
    public String method(String prefix, String name, Moid proc) {
        return Intrinsics.method(g, prefix, name, proc);
    }

    public static String mangle(String name) {
        return Intrinsics.mangle(name);
    }

    public String code(Moid m) {
        return Intrinsics.code(g, m);
    }

    public boolean isBits(Moid m) {
        return Intrinsics.isBits(g, m);
    }

    /** The operator that the assigning operator N applies ("+" for "+:="), or null. */
    public static String assigningName(String n) {
        return Intrinsics.assigningName(n);
    }

    /** The operator of the FORMULA x op:= y if it is a standard assigning operator, or null. */
    public String assigningOperator(Node formula) {
        return formula.sub == null || formula.sub.next == null ? null : Direct.assigningOperator(g, formula);
    }

    /** The value of the plain denotation P (see GenUnits#denotationValue). */
    public Object denotationValue(Node p) {
        return GenUnits.denotationValue(g, p);
    }

    /** The value of a widened denotation, if it is converted from its text directly, or null. */
    public Object widenedDenotation(Node widening) {
        return Tables.widenedDenotation(g, widening);
    }

    /** The directory with the export data of the modules that come with the compiler. */
    public static String bundledLibDir() throws java.io.IOException {
        return Compile.bundledLibDir();
    }

    public static Node strip(Node p) {
        return GenUnits.strip(p);
    }

    public static void arguments(Node p, List<Node> out) {
        GenUnits.collectArguments(p, out);
    }

    public static List<Tag> parameters(Node routineText) {
        return GenUnits.parameters(routineText);
    }

    public static void phrases(Node p, List<Node> out) {
        GenClauses.phrases(p, out);
    }

    /** The labels in the LABEL subtree P. */
    public static List<Tag> labels(Node p) {
        return GenClauses.labelTags(p, new java.util.ArrayList<>());
    }

    public static boolean isDeclaration(Node p) {
        return GenClauses.isDeclaration(p);
    }

    public static void definitions(Node p, List<Node> out) {
        GenDecls.definitions(p, out);
    }

    /** Whether the value of P is new, or held by an identity, so that it need not be copied. */
    public boolean needsNoCopy(Node p) {
        return GenUnits.ownedValue(g, p) || GenUnits.freshValue(p);
    }

    /** Whether the value of P is new, so that nothing else can hold it. */
    public static boolean isFresh(Node p) {
        return GenUnits.freshValue(p);
    }

    /** The bounds in a declarer for a value of mode M (see GenRows#declarerBounds), or null. */
    public List<Node[]> declarerBounds(Node declarer, Moid m) {
        return GenRows.declarerBounds(g, declarer, m);
    }

    /** Whether the SLICE P selects one element. */
    public boolean isElement(Node p) {
        return GenRows.isElementAccess(g, p);
    }

    /** The subscripts of an indexer P; false if there are trimmers. */
    public static boolean subscripts(Node p, List<Node> out) {
        return GenRows.subscripts(p, out);
    }

    /** The subscripts (UNIT) and trimmers (TRIMMER) of an indexer. */
    public static void indexerItems(Node p, List<Node> out) {
        GenRows.indexerItems(p, out);
    }

    /** The number of the mode M in united values. */
    public int unionTag(Moid m) {
        return JType.unionTag(g, m);
    }

    /** The pairs {SPECIFIER, UNIT} of a conformity clause below P. */
    public static void specifiedUnits(Node p, List<Node[]> out) {
        GenClauses.specifiedUnits(p, out);
    }

    /** The index of the field that the SELECTION P selects from a structure or its name, or -1. */
    public static int fieldIndex(Node p) {
        Moid m = JType.base(Gen.mode(p.sub.next));
        if (m.attribute == Attribute.REF_SYMBOL) {
            m = JType.base(m.sub);
        }
        if (m.attribute != Attribute.STRUCT_SYMBOL) {
            return -1;
        }
        String field = Gen.son(p.sub, Attribute.FIELD_IDENTIFIER).info.symbol;
        int i = 0;
        for (a68j.front.Pack q = m.pack; q != null; q = q.next, i++) {
            if (field.equals(q.text)) {
                return i;
            }
        }
        return -1;
    }
}
