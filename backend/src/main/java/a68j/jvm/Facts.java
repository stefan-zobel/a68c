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

    /** Analyse the particular program or the module of A68, which was parsed without errors. */
    public Facts(A68 a68, String sourceFile) {
        g = new Gen(a68, "Program", sourceFile);
        Node top = a68.job.topNode;
        program = new Gen.Routine(0, top, null, "program");
        g.routines.add(program);
        g.checkLowering(top);
        g.routineOf.put(top, program);
        g.moduleDef = Gen.findModuleDef(top);
        g.moduleText = Gen.findModuleText(top);
        Capture.analyse(g, top, program);
        g.moduleFrame(program);
        g.direct = Direct.analyse(g, top, true);
        g.hoistable = Hoist.analyse(g, top);
    }

    public Gen.Routine program() {
        return program;
    }

    /** The clause with the declarations of a module, or null for a particular program. */
    public Node moduleClause() {
        return g.moduleDef == null ? null : Gen.son(g.moduleDef, Attribute.ENQUIRY_CLAUSE);
    }

    /** The part A of the text of the module, or null. */
    private Node modulePart(Attribute a) {
        return g.moduleText == null ? null : Gen.son(g.moduleText, a);
    }

    /** The modules that the module accesses, or null. */
    public Node revelation() {
        return modulePart(Attribute.REVELATION_PART);
    }

    /** The serial clause of the postlude of the module, or null. */
    public Node postlude() {
        Node p = modulePart(Attribute.POSTLUDE_PART);
        return p == null || p.sub == null ? null : p.sub.next;
    }

    /** The name of the module that the MODULE_INDICANT P denotes, or null for one without a prelude. */
    public String moduleOf(Node p) {
        Tag t = a68j.front.Taxes.findTagGlobal(g.a68, p.symbolTable, Attribute.MODULE_SYMBOL, p.symbol());
        return t == null || t.moif == null || Intrinsics.ludeClass(t.moif.name) == null ? null : t.moif.name;
    }

    /** The public tags of the module, in order. */
    public List<Tag> publicTags() {
        return g.pubTags;
    }

    /** The name and the mode of a public tag, the same in the module and in the programs that use it. */
    public String moduleKey(Tag t) {
        return Intrinsics.moduleKey(g, t);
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

    /** Whether T is a row variable whose name is never a value and that no inner routine uses (see {@link Hoist}). */
    public boolean isDirectRow(Tag t) {
        return g.hoistable.contains(t);
    }

    /** The rows that the loop clause LOOP subscripts and cannot change (see {@link Hoist}). */
    public List<Tag> unchangedRows(Node loop) {
        return Hoist.unchanged(g, loop);
    }

    /** The routine text of T if it is a procedure or operator that cannot change, or null. */
    public Node staticProc(Tag t) {
        return t == null ? null : g.staticProcs.get(t);
    }

    /** The formal hole for C of T if it is a procedure or operator declared with one, or null. */
    public Node foreignProc(Tag t) {
        return t == null ? null : g.foreignProcs.get(t);
    }

    /** The formal hole for Java of T if it is a procedure or operator declared with one, or null. */
    public Node javaProc(Tag t) {
        return t == null ? null : g.javaProcs.get(t);
    }

    /** What the formal hole P names. */
    public static String holeText(Node p) {
        return GenJava.denotation(p);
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

    /** Whether the FORMULA a[i] op:= y can do without a name of the element (see Intrinsics#isElementAssigning). */
    public boolean isElementAssigning(Node formula) {
        return formula.sub != null && formula.sub.next != null && Intrinsics.isElementAssigning(g, formula);
    }

    /** The value of the plain denotation P (see GenUnits#denotationValue). */
    public Object denotationValue(Node p) {
        return GenUnits.denotationValue(g, p);
    }

    /** The value of a widened denotation, if it is converted from its text directly, or null. */
    public Object widenedDenotation(Node widening) {
        return Tables.widenedDenotation(g, widening);
    }

    /**
     * The rewrite of each source file of a program for Algol 68 Genie (-fgenie),
     * which leaves the format texts to the front end, or null if the class of the
     * rewrite tool is missing.
     */
    public static a68j.front.SourceFilter genieRewrite() {
        return GenieRewrite.load(true, true, true);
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

    /** The arguments of a call in their order, null for one that is left out. */
    public static void argumentSlots(Node p, List<Node> out) {
        GenUnits.collectArgumentSlots(p, out);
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

    /**
     * The parts of a format text (see GenFormats): the text for the module
     * Genie_Formats, and its dynamic parts, which yield INT and FORMAT.
     */
    public record FormatParts(String text, List<Node> ints, List<Node> formats) {
        public boolean isDynamic() {
            return !ints.isEmpty() || !formats.isEmpty();
        }
    }

    public FormatParts formatParts(Node formatText) {
        GenFormats.Parts p = GenFormats.parts(g, formatText);
        return new FormatParts(p.text(), p.ints(), p.formats());
    }

    /** The procedure of Genie_Formats that makes a format of PARTS, or null without access to the module. */
    public static Tag formatProcedure(Node formatText, FormatParts parts) {
        return a68j.front.MoidsCheck.genieFormatsTag(formatText.symbolTable, parts.isDynamic() ? "gfmtd" : "gfmt");
    }

    /** Whether R is the function of a unit of a parallel clause that runs in a thread. */
    public static boolean isParallelUnit(Gen.Routine r) {
        return r.parUnit;
    }

    /** The units of the parallel clause P. */
    public static List<Node> parallelUnits(Node p) {
        List<Node> units = new java.util.ArrayList<>();
        GenUnits.collectArguments(p.sub.next.sub, units);
        return units;
    }

    /** Whether R is the function of a dynamic part of a format text, whose value has the mode R.want. */
    public static boolean isFormatPart(Gen.Routine r) {
        return r.valueUnit;
    }

    /** Whether the parts of the value of the UNITING P are items of their own (see GenCoercions#isSpread). */
    public boolean isSpread(Node p) {
        return GenCoercions.isSpread(g, p);
    }

    /** The UNITINGs for which {@link #isSpread} holds and that can yield the value of the item U. */
    public List<Node> spreads(Node u) {
        List<Node> found = new java.util.ArrayList<>();
        GenCoercions.spreads(g, u, found);
        return found;
    }

    /** Whether a value of mode M can be united to the union U of the items of the transput. */
    public boolean isMember(Moid m, Moid u) {
        return a68j.front.MoidsMisc.isUnitable(g.a68, m, u, a68j.front.MoidsMisc.SAFE_DEFLEXING);
    }

    /** The member REF M of the union U, or null. */
    public Moid nameMember(Moid m, Moid u) {
        return a68j.front.MoidsMisc.nameMember(g.a68, m, u);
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
