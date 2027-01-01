// C++ port of a68j's data classes, themselves a port of ga68's a68-types.h.
//
// Original: Copyright (C) 2001-2023 J. Marcel van der Veer,
//           Copyright (C) 2025 Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "front/Attribute.h"
#include "front/LineMaps.h"
#include "support/String.h"

namespace a68c {

struct A68;
struct Line;
struct Moid;
struct Moif;
struct Node;
struct Pack;
struct Table;
struct Tag;

// Status mask bits used in Node::status and Tag::status (STATUS_MASK_T).
namespace Status {
inline constexpr int NULL_MASK = 0x00000000;
// Used by the static scope checker to avoid duplicated scope warnings.
inline constexpr int SCOPE_ERROR_MASK = 0x00000200;
}  // namespace Status

// Stropping regimes (enum a68_stropping).
enum class Stropping {
  // Bold words in upper case, tags in lower case.
  UPPER,
  // GNU SUPPER: reserved words and tags in lower case, mode/operator
  // indications capitalised.
  SUPPER
};

enum class Access { NO_ACCESS, ACCESS_NIL, ACCESS_DIR, ACCESS_IND, ACCESS_VAR };

enum class Kindo { KINDO_NIL, KINDO_CST, KINDO_IDE, KINDO_VAR, KINDO_GEN };

// Optional warnings, corresponding to GCC's OPT_W... codes passed to
// a68_warning.  A warning issued with option 0 in C is issued with NONE here
// and is always emitted.
enum class Warn {
  NONE,
  EXTENSIONS,           // OPT_Wextensions
  SCOPE,                // OPT_Wscope
  HIDDEN_DECLARATIONS,  // OPT_Whidden_declarations_
  UNUSED,               // OPT_Wunused
  VOIDING,              // OPT_Wvoiding
  UNINITIALIZED,        // OPT_Wuninitialized
  // Escapes that break the scope rule and that the compiler does not make up
  // for (a routine text that outlives an elaboration of a range whose frame
  // slots it shares, a jump that outlives its serial clause); ga68 has no
  // such option.  Reported by the back end; on by default.
  FRAME_SCOPE,
  // Similar codes not listed here can be added as needed.
  OTHER
};

inline const char *option(Warn w) {
  switch (w) {
    case Warn::EXTENSIONS: return "-Wextensions";
    case Warn::SCOPE: return "-Wscope";
    case Warn::HIDDEN_DECLARATIONS: return "-Whidden-declarations=";
    case Warn::UNUSED: return "-Wunused";
    case Warn::VOIDING: return "-Wvoiding";
    case Warn::UNINITIALIZED: return "-Wuninitialized";
    case Warn::FRAME_SCOPE: return "-Wframe-scope";
    default: return "-W";
  }
}

// A source line in the internal copy of the source file (LINE_T).
//
// The C version stores a GCC location_t from which FILENAME and LINE_NO are
// derived through the line map.  Here the file name and the line number are
// stored directly.
//
// Every char of the text holds one byte of the source file.  This keeps the
// scanner byte-exact with the C original, including UTF-8 sequences inside
// strings.
struct Line {
  // Line text, normally including the trailing newline (STRING).
  String string;
  // File the line belongs to (FILENAME); "prelude"/"postlude" for the environ.
  String filename;
  // 1-based line number within filename (LINE_NO).
  int number;
  Line *next = nullptr;
  Line *previous = nullptr;
  // GCC location of column 0 of this line (LOCATION), in maps.
  long long location = LineMaps::UNKNOWN_LOCATION;
  // The line table the location belongs to (C: the global line_table).
  LineMaps *maps = nullptr;

  Line(String string, String filename, int number) : string(string), filename(filename), number(number) {}

  // Character at index I, or NUL past the end.  This mirrors reading a
  // NUL-terminated C string.
  jchar at(int i) const { return i >= 0 && i < string.length() ? string.charAt(i) : 0; }

  // strlen of the C string starting at index I.
  int lengthFrom(int i) const {
    int nul = string.indexOf(static_cast<jchar>(0), i);
    int end = nul < 0 ? string.length() : nul;
    return std::max(0, end - i);
  }
};

// Interned token text, kept in a binary search tree ordered by strcmp (TOKEN_T).
struct Token {
  const String text;
  Token *less = nullptr, *more = nullptr;
  explicit Token(String text) : text(text) {}
};

// A keyword, kept in a binary search tree (KEYWORD_T).
struct Keyword {
  const Attribute attribute;
  const String text;
  Keyword *less = nullptr, *more = nullptr;
  Keyword(Attribute attribute, String text) : attribute(attribute), text(text) {}
};

// Additional node information originating from Algol 68 Genie (GINFO_T).
struct GInfo {
  Moid *partialProc = nullptr;
  Moid *partialLocale = nullptr;
};

// A source location: file, 1-based line and 1-based column.  Replaces GCC's
// location_t.
struct Location {
  String file;
  int line = 0;
  int column = 0;
  bool unknown = false;

  static Location UNKNOWN() { return Location{"<unknown>", 0, 0, true}; }

  // Location of index POS within line L (a68_get_line_location).  As in GCC,
  // the column is 0 (unknown) if the line map cannot encode it.
  static Location of(const Line *l, int pos);
  // Location of a token node.
  static Location of(const Node *p);

  String toString() const { return column == 0 ? file << ":" << line : file << ":" << line << ":" << column; }

  // Whether O is the same location.
  bool equals(const Location &o) const {
    return (file == nullptr ? o.file == nullptr : file.equals(o.file)) && line == o.line &&
           column == o.column;
  }
};

// Static properties describing how a value was obtained (ORIGIN_T).
struct Origin {
  Kindo kindo = Kindo::KINDO_NIL;
  // Block number of the origin.
  int bno = 0;
  // Flag: dereferencing of the origin.
  bool derefo = false;
  // Flag: local generator of the origin.
  bool geno = false;
  // Location of the origin (C: location_t); without a file if unset.
  Location diago;
};

// Additional attributes of a parse tree node (NODE_INFO_T).
//
// The C version keeps char pointers into the line text (char_in_line,
// comment_char_in_line, pragmat_char_in_line).  Here these are 0-based
// indexes into Line::string of the corresponding line.
struct NodeInfo {
  int procedureLevel = 0;
  // Operator priority (PRIO), set by the bottom-up parser.
  int priority = 0;
  // Index of the first character of the token in line; -1 if unset.
  int charInLine = -1;
  Attribute commentType = Attribute::STOP;
  String comment;
  Line *commentLine = nullptr;
  int commentCharInLine = -1;
  Attribute pragmatType = Attribute::STOP;
  String pragmat;
  Line *pragmatLine = nullptr;
  int pragmatCharInLine = -1;
  // Symbol text of the token (NSYMBOL), set by the scanner.
  String symbol;
  // Source line the token originates from.
  Line *line = nullptr;
};

// A node in the syntax tree (NODE_T), produced by the scanner as a linear
// list of tokens and later expanded by the Mailloux parser.
//
//   TOP <-> N <-> N <-> ...      < is previous, > is next
//           |                     | is sub
//           N <-> N <-> ...
struct Node {
  GInfo *genie = nullptr;
  int number = 0;
  Attribute attribute = Attribute::STOP;
  Attribute annotation = Attribute::STOP;
  // Mode of the entity denoted by the node (MOID).
  Moid *type = nullptr;
  NodeInfo *info = nullptr;
  Node *next = nullptr, *previous = nullptr, *sub = nullptr;
  Node *sequence = nullptr, *nest = nullptr;
  Pack *pack = nullptr;
  int status = 0;
  Table *symbolTable = nullptr;
  Table *nonLocal = nullptr;
  Tag *tag = nullptr;
  bool dynamicStackAllocs = false;
  bool publicized = false;
  bool negated = false;
  Origin *origin = nullptr;
  Access access = Access::ACCESS_DIR;

  // Struct assignment *this = *p: shallow copy of all fields.
  void copyFrom(const Node *p) { *this = *p; }

  // IS (p, s).
  bool is(Attribute a) const { return attribute == a; }

  // NSYMBOL (p).
  String symbol() const { return info == nullptr ? String() : info->symbol; }
};

// a68_is_one_of: true if the node is non-null and has one of the attributes.
template <typename... As>
inline bool isOneOf(const Node *p, As... as) {
  return p != nullptr && ((p->attribute == as) || ...);
}

struct Tag {
  Table *symbolTable = nullptr;
  Moid *type = nullptr;
  Node *node = nullptr, *unit = nullptr;
  String value;
  bool scopeAssigned = false, use = false, inProc = false, nestProc = false, locAssigned = false,
       portable = false, variable = false;
  bool ascribedRoutineText = false, isRecursive = false, publicized = false;
  int priority = 0;
  Attribute heap = Attribute::STOP;
  int scope = 0, youngestEnviron = 0, number = 0;
  int status = 0;
  Moif *moif = nullptr;
  Origin *origin = nullptr;
  Access access = Access::ACCESS_DIR;
  Tag *next = nullptr, *body = nullptr;
  String externSymbol;
  bool unimplemented = false;
};

struct Table {
  int num = 0, level = 0, nest = 0;
  Attribute attribute = Attribute::STOP;
  bool initialiseFrame = false, initialiseAnon = false, procOps = false;
  bool publicRange = false;
  Table *previous = nullptr, *outer = nullptr;
  Tag *identifiers = nullptr, *operators = nullptr, *modules = nullptr, *priority = nullptr,
      *indicants = nullptr, *labels = nullptr, *anonymous = nullptr;
  Node *jumpTo = nullptr, *sequence = nullptr;
};

struct Moid {
  int number = 0;
  Attribute attribute = Attribute::STOP;
  int dim = 0;
  bool hasRows = false, hasRefs = false, use = false, portable = false, derivate = false;
  Node *node = nullptr;
  Pack *pack = nullptr;
  Moid *sub = nullptr, *equivalentMode = nullptr, *slice = nullptr, *deflexedMode = nullptr, *name = nullptr,
       *multipleMode = nullptr, *next = nullptr, *rowed = nullptr, *trim = nullptr;

  Moid *deflex() { return deflexedMode != nullptr ? deflexedMode : this; }
};

struct Pack {
  Moid *type = nullptr;
  String text;
  Node *node = nullptr;
  Pack *next = nullptr, *previous = nullptr;
};

struct Extract {
  int kind = 0;
  String symbol;
  Moid *mode = nullptr;
  int priority = 0;
  bool variable = false, inProc = false;
};

struct Moif {
  int version = 0;
  String name;
  String prelude;
  String postlude;
  List<Moid *> modes;
  List<Extract *> modules;
  List<Extract *> indicants;
  List<Extract *> identifiers;
  List<Extract *> prios;
  List<Extract *> operators;
  Moif *next = nullptr;
};

struct Soid {
  Attribute attribute = Attribute::STOP;
  Attribute sort = Attribute::STOP;
  bool cast = false;
  Moid *type = nullptr;
  Node *node = nullptr;
  Soid *next = nullptr;
};

struct Postulate {
  Moid *a = nullptr, *b = nullptr;
  Postulate *next = nullptr;
};

struct ModeCache {
  Moid *procBool = nullptr;
  Moid *procChar = nullptr;
  Moid *procComplexComplex = nullptr;
  Moid *procInt = nullptr;
  Moid *procIntInt = nullptr;
  Moid *procIntIntReal = nullptr;
  Moid *procIntReal = nullptr;
  Moid *procIntRealReal = nullptr;
  Moid *procIntRealRealReal = nullptr;
  Moid *procReal = nullptr;
  Moid *procRealIntReal = nullptr;
  Moid *procRealReal = nullptr;
  Moid *procRealRealIntReal = nullptr;
  Moid *procRealRealReal = nullptr;
  Moid *procRealRealRealInt = nullptr;
  Moid *procRealRealRealReal = nullptr;
  Moid *procRealRealRealRealReal = nullptr;
  Moid *procRealRealRealRealRealReal = nullptr;
  Moid *procRealRefRealRefIntVoid = nullptr;
  Moid *procVoid = nullptr;
};

// Pre-defined modes, accessed as M_* in C.
struct Modes {
  Moid *BITS = nullptr;
  Moid *BOOL = nullptr;
  Moid *BYTES = nullptr;
  Moid *CHANNEL = nullptr;
  Moid *CHAR = nullptr;
  Moid *COLLITEM = nullptr;
  Moid *COMPL = nullptr;
  Moid *COMPLEX = nullptr;
  Moid *C_STRING = nullptr;
  Moid *ERROR = nullptr;
  Moid *FILE = nullptr;
  Moid *FORMAT = nullptr;
  Moid *HEX_NUMBER = nullptr;
  Moid *HIP = nullptr;
  Moid *INT = nullptr;
  Moid *LONG_BITS = nullptr;
  Moid *LONG_BYTES = nullptr;
  Moid *LONG_COMPL = nullptr;
  Moid *LONG_COMPLEX = nullptr;
  Moid *LONG_INT = nullptr;
  Moid *LONG_LONG_BITS = nullptr;
  Moid *LONG_LONG_COMPL = nullptr;
  Moid *LONG_LONG_COMPLEX = nullptr;
  Moid *LONG_LONG_INT = nullptr;
  Moid *LONG_LONG_REAL = nullptr;
  Moid *LONG_REAL = nullptr;
  Moid *NUMBER = nullptr;
  Moid *WORD_INT = nullptr;
  Moid *WORD_BITS = nullptr;
  Moid *WORD_BYTES = nullptr;
  Moid *WORD_REAL = nullptr;
  Moid *REF_WORD_INT = nullptr;
  Moid *REF_WORD_REAL = nullptr;
  Moid *WORD_COMPLEX = nullptr;
  Moid *REF_WORD_COMPLEX = nullptr;
  Moid *PROC_REAL_REAL = nullptr;
  Moid *PROC_LONG_REAL_LONG_REAL = nullptr;
  Moid *PROC_REF_FILE_BOOL = nullptr;
  Moid *PROC_REF_FILE_VOID = nullptr;
  Moid *PROC_ROW_CHAR = nullptr;
  Moid *PROC_STRING = nullptr;
  Moid *PROC_VOID = nullptr;
  Moid *REAL = nullptr;
  Moid *REF_BITS = nullptr;
  Moid *REF_BOOL = nullptr;
  Moid *REF_BYTES = nullptr;
  Moid *REF_CHAR = nullptr;
  Moid *REF_COMPL = nullptr;
  Moid *REF_COMPLEX = nullptr;
  Moid *REF_FILE = nullptr;
  Moid *REF_INT = nullptr;
  Moid *REF_LONG_BITS = nullptr;
  Moid *REF_LONG_BYTES = nullptr;
  Moid *REF_LONG_COMPL = nullptr;
  Moid *REF_LONG_COMPLEX = nullptr;
  Moid *REF_LONG_INT = nullptr;
  Moid *REF_LONG_LONG_BITS = nullptr;
  Moid *REF_LONG_LONG_COMPL = nullptr;
  Moid *REF_LONG_LONG_COMPLEX = nullptr;
  Moid *REF_LONG_LONG_INT = nullptr;
  Moid *REF_LONG_LONG_REAL = nullptr;
  Moid *REF_LONG_REAL = nullptr;
  Moid *REF_REAL = nullptr;
  Moid *REF_REF_FILE = nullptr;
  Moid *REF_ROW_CHAR = nullptr;
  Moid *REF_ROW_COMPLEX = nullptr;
  Moid *REF_ROW_INT = nullptr;
  Moid *REF_ROW_REAL = nullptr;
  Moid *REF_ROW_ROW_COMPLEX = nullptr;
  Moid *REF_ROW_ROW_REAL = nullptr;
  Moid *REF_SHORT_BITS = nullptr;
  Moid *REF_SHORT_SHORT_BITS = nullptr;
  Moid *REF_SHORT_INT = nullptr;
  Moid *REF_SHORT_SHORT_INT = nullptr;
  Moid *REF_STRING = nullptr;
  Moid *ROW_BITS = nullptr;
  Moid *ROW_BOOL = nullptr;
  Moid *ROW_CHAR = nullptr;
  Moid *ROW_COMPLEX = nullptr;
  Moid *ROW_INT = nullptr;
  Moid *ROW_LONG_BITS = nullptr;
  Moid *ROW_LONG_LONG_BITS = nullptr;
  Moid *ROW_REAL = nullptr;
  Moid *ROW_ROW_CHAR = nullptr;
  Moid *ROW_ROW_COMPLEX = nullptr;
  Moid *ROW_ROW_REAL = nullptr;
  Moid *ROWS = nullptr;
  Moid *ROW_SIMPLIN = nullptr;
  Moid *ROW_SIMPLOUT = nullptr;
  Moid *ROW_STRING = nullptr;
  Moid *SEMA = nullptr;
  Moid *SHORT_BITS = nullptr;
  Moid *SHORT_SHORT_BITS = nullptr;
  Moid *SHORT_INT = nullptr;
  Moid *SHORT_SHORT_INT = nullptr;
  Moid *SIMPLIN = nullptr;
  Moid *SIMPLOUT = nullptr;
  Moid *STRING = nullptr;
  Moid *FLEX_ROW_CHAR = nullptr;
  Moid *FLEX_ROW_BOOL = nullptr;
  Moid *UNDEFINED = nullptr;
  Moid *VACUUM = nullptr;
  Moid *VOID = nullptr;
};

// Front-end options (OPTIONS_T).  Defaults follow a68_init_options_struct in
// a68-lang.cc: SUPPER stropping, GNU extensions allowed, assertions and
// bounds checking on, nil checking off.
struct Options {
  Stropping stropping = Stropping::SUPPER;
  // Whether [ .. ] and { .. } are equivalent to ( .. ).  Only valid with
  // UPPER stropping and -fstrict.
  bool brackets = false;
  // No Algol 68 extension allowed.
  bool strict = false;
  bool assertions = true;
  bool boundsChecking = true;
  bool nilChecking = false;
  // Enabled optional warnings (-W...); those of ga68 are off by default, as
  // in a68_init_options_struct.  -Wframe-scope is on by default.
  std::vector<Warn> warnings{Warn::FRAME_SCOPE};
  // Level for -Whidden-declarations: 0 = none, 1 = prelude, 2 = all
  // (warn_algol68_hidden_declarations).
  int hiddenDeclarations = 0;
  // Whether we are building libga68 itself (flag_building_libga68).
  bool buildingLibga68 = false;
  // -fpar-threads: the units of a parallel clause run in threads, and the
  // SEMA operators LEVEL, UP and DOWN are available.  Off by default: then
  // PAR is elaborated sequentially and SEMA is rejected, as by ga68.
  bool parThreads = false;
  // -fnest-java: formal holes may name a function of the runtime.
  bool nestJava = false;
  // -fgenie: the program is written for Algol 68 Genie.  The scanner puts it
  // into an access clause of the modules Genie_Transput, Genie_Formats,
  // Regex, Files, Times and Math, on lines of the environ, and the format
  // rewrite tool rewrites each source file first (A68::sourceFilter).  See
  // docs/genie-formats.md.
  bool genie = false;
  // The modules of the access clause of -fgenie.
  String genieModules = "GENIE_TRANSPUT, GENIE_FORMATS, REGEX, FILES, TIMES, MATH";
  // -fformats: the front end parses format texts and the mode FORMAT, which
  // is the mode Gformat of the bundled module Genie_Formats; the back end
  // lowers each format text to a call of gfmt or gfmtd.  See
  // docs/genie-formats.md.
  bool formats = false;

  bool warns(Warn w) const { return std::find(warnings.begin(), warnings.end(), w) != warnings.end(); }
  void enable(Warn w, bool on) {
    warnings.erase(std::remove(warnings.begin(), warnings.end(), w), warnings.end());
    if (on) {
      warnings.push_back(w);
    }
  }
};

// Global data of the source file being compiled (MODULE_T, accessed as
// A68_JOB).
struct Job {
  bool treeListingSafe = false, crossReferenceSafe = false;
  int errorCount = 0, warningCount = 0, sourceScan = 0;
  Line *topLine = nullptr;
  Moid *topMoid = nullptr, *standenvMoid = nullptr;
  Moif *topMoif = nullptr;
  Node *topNode = nullptr;
  Options options;
  String fileSourceName;
  // Scanner look-ahead state (scan_state).
  Line *scanStateL = nullptr;
  int scanStateS = 0;
  jchar scanStateC = 0;
};

// Global state of the parser (PARSER_T).
//
// The C version also holds two jmp_bufs used to bail out of the bottom-up
// and top-down parsers; here these become exceptions.
struct ParserState {
  // Tag that signifies an error.
  Tag *errorTag = nullptr;
  // Control flag for the recursive tokeniser main loop.
  bool stopScanner = false;
  // Usable size of scanBuf.
  int maxScanBufLength = 0;
  // Scratch buffer used by the scanner.  Kept as an array of characters so
  // that the C buffer arithmetic can be ported 1:1.
  std::vector<jchar> scanBuf;
  // Counter used to number tags (a68_new_tag).
  int tagNumber = 0;
};

// A rewrite of the text of each source file before the scanner makes its
// lines: the main file and each included file (A68::sourceFilter).  The
// option -fgenie uses it for the format rewrite tool.  ga68 has nothing like
// it; without a filter the scanner reads the files as ga68 does.
struct SourceFilter {
  // The result of a rewrite: the text to scan, with the same lines as the
  // original; or, if error is not null, the original text and an error at its line
  // errorLine (from 1; 0 if the error has no line).
  struct Result {
    String text;
    int errorLine = 0;
    // The error, or null.
    String error;
  };
  virtual ~SourceFilter() = default;
  // Rewrites TEXT, the content of a source file.
  virtual Result apply(String text) = 0;
};

class Diagnostics;

// Global state of the Algol 68 front-end (A68_T).
//
// Unlike the C front-end, which uses a single global instance, an instance
// of this class is passed explicitly.
struct A68 {
  int newNodes = 0;
  int newModes = 0;
  int newPostulates = 0;
  int newNodeInfos = 0;
  int newGenieInfos = 0;
  int symbolTableCount = 0;
  int modeCount = 0;
  Keyword *topKeyword = nullptr;
  ModeCache modeCache;
  // Pre-defined modes, accessed as M_* in C.
  Modes modes;
  // A68_JOB.
  Job job;
  Postulate *postulates = nullptr, *topPostulate = nullptr, *topPostulateList = nullptr;
  Soid *topSoidList = nullptr;
  Table *standenv = nullptr;
  Token *topToken = nullptr;
  // Search paths for included files (-I), searched in FIFO order.
  List<String> includePaths;
  // Search paths for module exports data.
  List<String> importPaths;
  // The rewrite of each source file before the scanner (-fgenie), or null
  // (the default, as in ga68).
  SourceFilter *sourceFilter = nullptr;
  // -fgenie, -fformats.  The module interface of Genie_Formats, once a
  // revelation has imported it; with -fformats the mode FORMAT is taken
  // from it.
  Moif *genieFormats = nullptr;
  // -fgenie and -fformats.  The module interface of Genie_Transput, once a
  // revelation has imported it, and the unions of the items of print,
  // printf, read and readf (Outitem and Initem of Genie_Transput, Gfout and
  // Gfin of Genie_Formats): a structure or a row of rows made of their
  // members, or a name of one made of names that are members, is an item as
  // well, straightened into its parts.
  Moif *genieTransput = nullptr;
  List<Moid *> itemUnions;
  // The union of the items of readf (Gfin), one of itemUnions, or null.
  Moid *readfUnion = nullptr;
  // Association between module indicants and files (-fmodules-map), in the
  // order of insertion.
  Map<String, String> moduleFiles;
  ParserState parserState;
  // GCC's global line_table.
  LineMaps lineTable;
  std::unique_ptr<Diagnostics> diagnostics;

  A68();
  ~A68();

  // Per-compilation state of a pass, replacing file-static variables of the
  // C sources: a68.state<BottomUp::State>().
  template <typename T>
  T &state() {
    auto &slot = passState[std::type_index(typeid(T))];
    if (!slot) {
      slot = std::shared_ptr<void>(new T(), [](void *p) { delete static_cast<T *>(p); });
    }
    return *static_cast<T *>(slot.get());
  }

  // Shorthand for job.options.
  Options &options() { return job.options; }

 private:
  std::unordered_map<std::type_index, std::shared_ptr<void>> passState;
};

}  // namespace a68c
