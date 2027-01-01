// a68c C backend: the compiler driver.
// Licensed under the GNU GPL, version 3 or later.

package a68j.c;

import java.io.IOException;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;

import a68j.front.A68;
import a68j.front.Diagnostics;
import a68j.front.ParserDriver;
import a68j.front.Stropping;
import a68j.jvm.Facts;
import a68j.jvm.Gen;

/**
 * Compiles a particular program to C:
 * {@code java -cp a68j-backend.jar a68j.c.Compile [options] file.a68 -o file.c}.
 * The options are those of a68j.jvm.Compile that concern the language, and
 * {@code -d DIR}: write the export data of a module to DIR/file.m68. The
 * status is 1 for an error in the program, and 3 if it uses something that
 * this back end does not support yet.
 */
public final class Compile {
    private Compile() {}

    /** The front end recurses deeply, see a68j.jvm.Compile. */
    private static final long STACK_SIZE = 512L << 20;

    public static void main(String[] args) throws Exception {
        int[] status = {4};
        Thread t = new Thread(null, () -> status[0] = compile(args), "a68c", STACK_SIZE);
        t.start();
        t.join();
        System.exit(status[0]);
    }

    private static int compile(String[] args) {
        A68 a68 = new A68();
        String file = null;
        String output = null;
        String exports = null;
        boolean supper = false;
        for (int i = 0; i < args.length; i++) {
            String arg = args[i];
            switch (arg) {
                case "-fstropping=upper" -> a68.options().stropping = Stropping.UPPER;
                case "-fstropping=supper" -> {
                    a68.options().stropping = Stropping.SUPPER;
                    supper = true;
                }
                case "-std=algol68" -> a68.options().strict = true;
                case "-std=gnu68" -> a68.options().strict = false;
                case "-fbrackets" -> a68.options().brackets = true;
                case "-fformats" -> a68.options().formats = true;
                case "-fgenie" -> a68.options().genie = true;
                // For the bundled modules, whose formal holes name functions of the runtime.
                case "-fnest-java" -> a68.options().nestJava = true;
                case "-fpar-threads" -> a68.options().parThreads = true;
                case "-fno-par-threads" -> a68.options().parThreads = false;
                case "-fassert" -> a68.options().assertions = true;
                case "-fbuilding-libga68" -> a68.options().buildingLibga68 = true;
                case "-fno-assert" -> a68.options().assertions = false;
                default -> {
                    if (arg.equals("-o") && i + 1 < args.length) {
                        output = args[++i];
                    } else if (arg.equals("-d") && i + 1 < args.length) {
                        exports = args[++i];
                    } else if (arg.startsWith("-I") && arg.length() > 2) {
                        a68.includePaths.add(arg.substring(2));
                    } else if (arg.startsWith("-fmodules-map=")) {
                        if (!moduleMap(a68, arg.substring("-fmodules-map=".length()), "-fmodules-map")) {
                            return 1;
                        }
                    } else if (arg.startsWith("-fmodules-map-file=")) {
                        String map = arg.substring("-fmodules-map-file=".length());
                        String text;
                        try {
                            text = Files.readString(Path.of(map), StandardCharsets.ISO_8859_1);
                        } catch (IOException e) {
                            System.err.println("a68c: error: cannot read " + map);
                            return 1;
                        }
                        if (!moduleMap(a68, text, map)) {
                            return 1;
                        }
                    } else if (arg.startsWith("-")) {
                        System.err.println("a68c: error: unrecognized command-line option '" + arg + "'");
                        return 1;
                    } else {
                        file = arg;
                    }
                }
            }
        }
        if (a68.options().genie) {
            if (supper) {
                System.err.println("a68c: error: '-fgenie' is incompatible with '-fstropping=supper'");
                return 1;
            }
            a68.options().stropping = Stropping.UPPER;
            a68.options().formats = true;
            a68.options().genieModules = "GENIE_TRANSPUT, GENIE_FORMATS, FILES, MATH";
            a68.sourceFilter = Facts.genieRewrite();
            if (a68.sourceFilter == null) {
                System.err.println("a68c: error: '-fgenie' is not available: the class a68j.lib.Genierewrite is missing");
                return 1;
            }
        }
        if (file == null || output == null) {
            System.err.println("usage: Compile [options] file.a68 -o file.c");
            return 2;
        }
        System.setErr(new PrintStream(System.err, true, StandardCharsets.ISO_8859_1));
        try {
            a68.importPaths.addAll(a68.includePaths);
            a68.importPaths.add(Facts.bundledLibDir());
            ParserDriver.parse(a68, file);
            diagnostics(a68);
            if (a68.job.errorCount != 0) {
                return 1;
            }
            byte[] data = exports == null ? null : a68j.front.Exports.doExports(a68, a68.job.topNode);
            Files.writeString(Path.of(output), new CGen(a68, file).compile());
            if (data != null) {
                String name = Path.of(file).getFileName().toString().replaceFirst("\\.a68$", "");
                Files.write(Path.of(exports, name + ".m68"), data);
            }
            return 0;
        } catch (Diagnostics.ScanError e) {
            diagnostics(a68);
            return 1;
        } catch (Gen.CompileError e) {
            System.err.println(e.getMessage());
            return 1;
        } catch (Gen.Fatal e) {
            System.err.println(e.getMessage());
            System.err.println("compilation terminated.");
            return 1;
        } catch (Gen.Unsupported | UnsupportedOperationException e) {
            System.err.println(e.getMessage());
            return 3;
        } catch (java.io.IOException e) {
            System.err.println("a68c: fatal error: " + e);
            return 1;
        }
    }

    private static void diagnostics(A68 a68) {
        a68.diagnostics.messages().forEach(System.err::println);
    }

    /** Use the MAP from modules to file names, which comes from WHERE. */
    private static boolean moduleMap(A68 a68, String map, String where) {
        a68j.front.Ref<String> message = a68j.front.Ref.box(null);
        if (a68j.front.Imports.processModuleMap(a68, map, message)) {
            return true;
        }
        System.err.println("a68c: error: " + where + ": " + message.get());
        return false;
    }
}
