// C++ port of a68j's Exports.java, itself a port of ga68's a68-exports.cc.
// Original: Copyright (C) 2025 Jose E. Marchesi.
// C++ port: Copyright (C) 2027 The a68c authors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "front/Exports.h"

#include "front/All.h"

namespace a68c {

using enum Attribute;
using enum Kindo;
using enum Access;

namespace Exports {

static bool contains(const List<Extract *> &l, Extract *e);
static void addMoidToMoif(A68 &a68, Moif *moif, Moid *m);
static bool containsMoid(const List<Moid *> &l, Moid *m);
static String declSymbol(A68 &a68, Tag *tag, String moduleName);
static void addIndicantToMoif(A68 &a68, Moif *moif, Tag *tag);
static void addModuleToMoif(A68 &a68, Moif *moif, Tag *tag);
static void addPrioToMoif(A68 &a68, Moif *moif, Tag *tag);
static void addOperatorToMoif(A68 &a68, Moif *moif, Tag *tag, String tagSymbol);
static void asmOutputString(Asm *asm_, String s);
static bool isIntegral(Modes &md, Moid *m);
static bool isBits(Modes &md, Moid *m);
static bool isBytes(Modes &md, Moid *m);
static bool isComplex(Modes &md, Moid *m);
static bool isReal(Modes &md, Moid *m);
static bool is(Moid *m, Attribute a);
static void asmOutputMode(A68 &a68, Asm *asm_, Moid *m);
static void asmOutputExtract(A68 &a68, Asm *asm_, int kind, String symbol, Moid *mode, int prio,
                             bool variable, bool inProc);
static void patch(Asm *asm_, int at, long long v);
static void asmOutputMoif(A68 &a68, Asm *asm_, Moif *moif);
static void addPubRevelationsToMoif(A68 &a68, Moif *moif, Node *p);
static void collectDefiningOperators(Node *p, List<Node *> &out);
static void doExports(A68 &a68, Node *p, Asm *asm_);

// The size of the target's pointer type.
static const int PTR_SIZE = 8;

// Create a new module interface, initially with no modes and no
// extracts. MODULE_NAME is the name of the module as it is accessed at the
// source level, which corresponds to a bold word.
Moif *moifNew(A68 &a68, String moduleName) {
  Moif *moif = new Moif();
  moif->version = Imports::GA68_EXPORTS_VERSION;
  moif->name = moduleName;
  moif->prelude = nullptr;
  moif->postlude = nullptr;
  moif->next = nullptr;
  return moif;
}

// EXTRACT_T equality as used by vec::contains (pointer equality in C).
static bool contains(const List<Extract *> &l, Extract *e) {
  // Sic: in C the extract is freshly allocated, so contains never finds it.
  return false;
}

// Add a new mode to a module interface.
static void addMoidToMoif(A68 &a68, Moif *moif, Moid *m) {
  if (!containsMoid(moif->modes, m)) {
    moif->modes.add(m);
  }
}

static bool containsMoid(const List<Moid *> &l, Moid *m) {
  for (Moid *x : l) {
    if (x == m) {
      return true;
    }
  }
  return false;
}

// The symbol of the declaration of TAG (C: DECL_NAME (TAX_TREE_DECL
// (tag))): the declarations in a public range are mangled with the module
// name, operators numbered.
static String declSymbol(A68 &a68, Tag *tag, String moduleName) {
  Node *identifier = tag->node;
  bool op =
      identifier->attribute == Attribute::DEFINING_OPERATOR || identifier->attribute == Attribute::OPERATOR;
  // a68_lower_operator and lower_operator_declaration: operators are
  // mangled as indicants.
  if (op) {
    return Low::getMangledIndicant(a68, identifier->symbol(), moduleName, false /* internal */, op);
  }
  return Low::getMangledIdentifier(a68, identifier->symbol(), moduleName, false /* internal */, op);
}

// Add a new identifier extract to a module interface.
void addIdentifierToMoif(A68 &a68, Moif *moif, Tag *tag, String tagSymbol) {
  Extract *e = new Extract();

  e->kind = Imports::GA68_EXTRACT_IDEN;
  e->symbol = tagSymbol;
  e->mode = tag->type;
  e->priority = 0;
  e->variable = tag->variable;
  e->inProc = tag->inProc || tag->nestProc;

  if (!contains(moif->identifiers, e)) {
    addMoidToMoif(a68, moif, tag->type);
    moif->identifiers.add(e);
  }
}

// Add a new mode indicant extract to a module interface.
static void addIndicantToMoif(A68 &a68, Moif *moif, Tag *tag) {
  Extract *e = new Extract();
  // Mode tags are not associated with declarations, so we have to do the
  // mangling here.
  String tagSymbol = Low::getMangledIndicant(a68, tag->node->symbol(), moif->name, false, false);

  e->kind = Imports::GA68_EXTRACT_MODE;
  e->symbol = tagSymbol;
  e->mode = tag->type;
  e->priority = 0;
  e->variable = false;
  e->inProc = false;

  if (!contains(moif->indicants, e)) {
    addMoidToMoif(a68, moif, tag->type);
    moif->indicants.add(e);
  }
}

// Add a new module extract to a module interface.
static void addModuleToMoif(A68 &a68, Moif *moif, Tag *tag) {
  Extract *e = new Extract();
  String tagSymbol = tag->node->symbol();

  e->kind = Imports::GA68_EXTRACT_MODU;
  e->symbol = tagSymbol;
  e->mode = nullptr;
  e->priority = 0;
  e->variable = false;
  e->inProc = false;

  if (!contains(moif->modules, e)) {
    moif->modules.add(e);
  }
}

// Add a new priority extract to a module interface.
static void addPrioToMoif(A68 &a68, Moif *moif, Tag *tag) {
  Extract *e = new Extract();
  // Priority tags are not associated with declarations, so we have to do
  // the mangling here.
  String tagSymbol = Low::getMangledIndicant(a68, tag->node->symbol(), moif->name, false, false);

  e->kind = Imports::GA68_EXTRACT_PRIO;
  e->symbol = tagSymbol;
  e->mode = nullptr;
  e->priority = tag->priority;
  e->variable = false;
  e->inProc = false;

  if (!contains(moif->prios, e)) {
    moif->prios.add(e);
  }
}

// Add a new operator extract to a module interface.
static void addOperatorToMoif(A68 &a68, Moif *moif, Tag *tag, String tagSymbol) {
  Extract *e = new Extract();

  e->kind = Imports::GA68_EXTRACT_OPER;
  e->symbol = tagSymbol;
  e->mode = tag->type;
  e->priority = 0;
  e->variable = tag->variable;
  // There are no operatorvariable-declarations
  Parser::gccAssert(!e->variable);
  e->inProc = tag->inProc;

  if (!contains(moif->operators, e)) {
    addMoidToMoif(a68, moif, tag->type);
    moif->operators.add(e);
  }
}

// ------------------------------------------------------------------
// The "assembler": a byte buffer with labels and deltas.
// ------------------------------------------------------------------

// Output a sized string.
static void asmOutputString(Asm *asm_, String s) {
  asm_->data(2, s.length() + 1);
  asm_->out.append(s.bytes(), s.length());
  asm_->out += '\0';
}

static bool isIntegral(Modes &md, Moid *m) {
  return m == md.INT || m == md.LONG_INT || m == md.LONG_LONG_INT || m == md.SHORT_INT ||
         m == md.SHORT_SHORT_INT || m == md.WORD_INT;
}

static bool isBits(Modes &md, Moid *m) {
  return m == md.BITS || m == md.LONG_BITS || m == md.LONG_LONG_BITS || m == md.SHORT_BITS ||
         m == md.SHORT_SHORT_BITS || m == md.WORD_BITS;
}

static bool isBytes(Modes &md, Moid *m) {
  return m == md.BYTES || m == md.LONG_BYTES || m == md.WORD_BYTES;
}

static bool isComplex(Modes &md, Moid *m) {
  return m == md.COMPLEX || m == md.LONG_COMPLEX || m == md.LONG_LONG_COMPLEX || m == md.WORD_COMPLEX;
}

static bool isReal(Modes &md, Moid *m) {
  return m == md.REAL || m == md.LONG_REAL || m == md.LONG_LONG_REAL || m == md.WORD_REAL;
}

static bool is(Moid *m, Attribute a) {
  return m->attribute == a;
}

// Output a mode to the exports section if it hasn't been emitted already.
static void asmOutputMode(A68 &a68, Asm *asm_, Moid *m) {
  Modes &md = a68.modes;
  // Do nothing if the mode has been already emitted and therefore there
  // is already a label to access it.
  if (asm_->modeLabel.containsKey(m)) {
    return;
  }

  // Mode indicants are not emitted in the mode table, but as mode
  // extracts in the extracts table. Still we have to emit the named mode.
  if (is(m, Attribute::INDICANT)) {
    m = m->node->type;
  }

  // Collection of modes.
  if (is(m, Attribute::SERIES_MODE) || is(m, Attribute::STOWED_MODE)) {
    for (Pack *p = m->pack; p != nullptr; p = p->next) {
      asmOutputMode(a68, asm_, p->type);
    }
    return;
  }

  // Ok we got a mode to output.

  // First emit referred modes and sub-modes. Note how we have to create a
  // label for the mode and install it in order to avoid infinite
  // recursion in case of ref-induced recursive mode definitions.
  // Sic: for an indicant the label is installed on the named mode only.
  asm_->modeLabel.put(m, -1);

  bool isFlexetyRow = is(m, Attribute::FLEX_SYMBOL) || is(m, Attribute::ROW_SYMBOL) || m == md.STRING;
  if (is(m, Attribute::REF_SYMBOL) || is(m, Attribute::FLEX_SYMBOL)) {
    asmOutputMode(a68, asm_, m->sub);
  } else if (m != md.STRING && isFlexetyRow) {
    asmOutputMode(a68, asm_, m->sub);
  } else if (!isComplex(md, m) && (is(m, Attribute::STRUCT_SYMBOL) || is(m, Attribute::UNION_SYMBOL))) {
    for (Pack *p = m->pack; p != nullptr; p = p->next) {
      asmOutputMode(a68, asm_, p->type);
    }
  } else if (is(m, Attribute::PROC_SYMBOL)) {
    asmOutputMode(a68, asm_, m->sub);
    for (Pack *p = m->pack; p != nullptr; p = p->next) {
      asmOutputMode(a68, asm_, p->type);
    }
  }

  // No recursion below this point pls.

  // Emit a label for this mode.
  asm_->modeLabel.put(m, asm_->pos());

  // Now emit assembly for the mode entry.
  if (m == md.VOID) {
    asm_->data(1, Imports::GA68_MODE_VOID);
  } else if (m == md.CHAR) {
    asm_->data(1, Imports::GA68_MODE_CHAR);
  } else if (m == md.BOOL) {
    asm_->data(1, Imports::GA68_MODE_BOOL);
  } else if (m == md.STRING) {
    asm_->data(1, Imports::GA68_MODE_STRING);
  } else if (isIntegral(md, m)) {
    asm_->data(1, Imports::GA68_MODE_INT);
    asm_->data(1, m->dim);
  } else if (isReal(md, m)) {
    asm_->data(1, Imports::GA68_MODE_REAL);
    asm_->data(1, m->dim);
  } else if (isBits(md, m)) {
    asm_->data(1, Imports::GA68_MODE_BITS);
    asm_->data(1, m->dim);
  } else if (isBytes(md, m)) {
    asm_->data(1, Imports::GA68_MODE_BYTES);
    asm_->data(1, m->dim);
  } else if (isComplex(md, m)) {
    // Complex is a struct of two reals of the right sizety.
    int dim = m->pack->type->dim;
    asm_->data(1, Imports::GA68_MODE_CMPL);
    asm_->data(1, dim);
  } else if (is(m, Attribute::REF_SYMBOL)) {
    asm_->data(1, Imports::GA68_MODE_NAME);
    asm_->modeDelta(m->sub);
  } else if (is(m, Attribute::FLEX_SYMBOL)) {
    asm_->data(1, Imports::GA68_MODE_FLEX);
    asm_->modeDelta(m->sub);
  } else if (is(m, Attribute::ROW_SYMBOL)) {
    asm_->data(1, Imports::GA68_MODE_ROW);
    asm_->data(1, m->dim);
    // XXX for now emit zeroes as triplets.
    for (int i = 0; i < m->dim; ++i) {
      asm_->data(PTR_SIZE, 0);
      asm_->data(PTR_SIZE, 0);
    }
    asm_->modeDelta(m->sub);
  } else if (is(m, Attribute::STRUCT_SYMBOL)) {
    asm_->data(1, Imports::GA68_MODE_STRUCT);
    asm_->data(2, m->dim);
    for (Pack *p = m->pack; p != nullptr; p = p->next) {
      asm_->modeDelta(p->type);
      asmOutputString(asm_, p->text != nullptr ? p->text : "");
    }
  } else if (is(m, Attribute::UNION_SYMBOL)) {
    asm_->data(1, Imports::GA68_MODE_UNION);
    asm_->data(2, ModeBuilder::countPackMembers(a68, m->pack));
    for (Pack *p = m->pack; p != nullptr; p = p->next) {
      asm_->modeDelta(p->type);
    }
  } else if (is(m, Attribute::PROC_SYMBOL)) {
    asm_->data(1, Imports::GA68_MODE_PROC);
    asm_->modeDelta(m->sub);
    asm_->data(1, m->dim);
    for (Pack *p = m->pack; p != nullptr; p = p->next) {
      asm_->modeDelta(p->type);
      asmOutputString(asm_, p->text != nullptr ? p->text : "");
    }
  } else {
    asm_->data(1, Imports::GA68_MODE_UNKNOWN);
  }
}

// Output an extract for a given tag to the extracts section.
static void asmOutputExtract(A68 &a68, Asm *asm_, int kind, String symbol, Moid *mode, int prio,
                             bool variable, bool inProc) {
  int sizePos = asm_->pos();
  asm_->data(PTR_SIZE, 0);  // extract size, patched below
  int begin = asm_->pos();

  bool encodeMdextra = false;
  switch (kind) {
    case Imports::GA68_EXTRACT_MODU:
      asm_->data(1, Imports::GA68_EXTRACT_MODU);
      asmOutputString(asm_, symbol);
      break;
    case Imports::GA68_EXTRACT_MODE:
      asm_->data(1, Imports::GA68_EXTRACT_MODE);
      asmOutputString(asm_, symbol);
      asm_->modeDelta(mode);
      break;
    case Imports::GA68_EXTRACT_IDEN:
      asm_->data(1, Imports::GA68_EXTRACT_IDEN);
      asmOutputString(asm_, symbol);
      asm_->modeDelta(mode);
      encodeMdextra = true;
      break;
    case Imports::GA68_EXTRACT_PRIO:
      asm_->data(1, Imports::GA68_EXTRACT_PRIO);
      asmOutputString(asm_, symbol);
      asm_->data(1, prio);
      break;
    case Imports::GA68_EXTRACT_OPER:
      asm_->data(1, Imports::GA68_EXTRACT_OPER);
      asmOutputString(asm_, symbol);
      asm_->modeDelta(mode);
      encodeMdextra = true;
      break;
    default: throw Parser::gccUnreachable();
  }

  if (encodeMdextra) {
    asm_->data(PTR_SIZE, 2);
    asm_->data(1, variable ? 1 : 0);
    asm_->data(1, inProc ? 1 : 0);
  } else {
    asm_->data(PTR_SIZE, 0);
  }

  patch(asm_, sizePos, asm_->pos() - begin);
}

// Patch the 8-byte delta at AT, which precedes data written already.
static void patch(Asm *asm_, int at, long long v) {
  for (int i = 0; i < PTR_SIZE; i++) {
    asm_->out[at + i] = static_cast<char>(static_cast<unsigned long long>(v) >> (8 * i));
  }
}

// Output a module interface.
static void asmOutputMoif(A68 &a68, Asm *asm_, Moif *moif) {
  asm_->moduleLabel = asm_->pos();

  asm_->data(1, Imports::A68_EXPORT_MAGIC1);
  asm_->data(1, Imports::A68_EXPORT_MAGIC2);
  asm_->data(2, moif->version);
  asmOutputString(asm_, moif->name);
  asmOutputString(asm_, moif->prelude != nullptr ? moif->prelude : "");
  asmOutputString(asm_, moif->postlude != nullptr ? moif->postlude : "");

  // Modes table.
  int modesSize = asm_->pos();
  asm_->data(PTR_SIZE, 0);
  int modesBegin = asm_->pos();
  for (Moid *m : moif->modes) {
    asmOutputMode(a68, asm_, m);
  }
  patch(asm_, modesSize, asm_->pos() - modesBegin);

  // Extracts table.
  int extractsSize = asm_->pos();
  asm_->data(PTR_SIZE, 0);
  int extractsBegin = asm_->pos();
  for (Extract *e : moif->modules) {
    asmOutputExtract(a68, asm_, Imports::GA68_EXTRACT_MODU, e->symbol, e->mode, e->priority, e->variable,
                     e->inProc);
  }
  for (Extract *e : moif->indicants) {
    asmOutputExtract(a68, asm_, Imports::GA68_EXTRACT_MODE, e->symbol, e->mode, e->priority, e->variable,
                     e->inProc);
  }
  for (Extract *e : moif->identifiers) {
    asmOutputExtract(a68, asm_, Imports::GA68_EXTRACT_IDEN, e->symbol, e->mode, e->priority, e->variable,
                     e->inProc);
  }
  for (Extract *e : moif->prios) {
    asmOutputExtract(a68, asm_, Imports::GA68_EXTRACT_PRIO, e->symbol, e->mode, e->priority, e->variable,
                     e->inProc);
  }
  for (Extract *e : moif->operators) {
    asmOutputExtract(a68, asm_, Imports::GA68_EXTRACT_OPER, e->symbol, e->mode, e->priority, e->variable,
                     e->inProc);
  }
  patch(asm_, extractsSize, asm_->pos() - extractsBegin);
}

// Add module exports for publicized module revelations.
static void addPubRevelationsToMoif(A68 &a68, Moif *moif, Node *p) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute == Attribute::PUBLIC_SYMBOL) {
      Parser::gccAssert(p->next->attribute == Attribute::MODULE_INDICANT);
      Tag *tag = new Tag();
      tag->node = p->next;
      addModuleToMoif(a68, moif, tag);
      p = p->next;
    } else {
      addPubRevelationsToMoif(a68, moif, p->sub);
    }
  }
}

// The order in which ga68 lowers the declarations of the public range
// TABLE, which determines the numbers of the operator symbols: the
// defining and applied operators of the DEF part in textual order (the
// declaration is made at the first of them).
static void collectDefiningOperators(Node *p, List<Node *> &out) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute == Attribute::DEFINING_OPERATOR || p->attribute == Attribute::OPERATOR) {
      out.add(p);
    }
    collectDefiningOperators(p->sub, out);
  }
}

// a68_do_exports: the export data for the module definitions in the parse
// tree P (empty if there are none). Lowering mangles the symbols of the
// public declarations; that is done here in the same order.
String doExports(A68 &a68, Node *p) {
  Asm *asm_ = new Asm();
  doExports(a68, p, asm_);
  return asm_->finish();
}

static void doExports(A68 &a68, Node *p, Asm *asm_) {
  for (; p != nullptr; p = p->next) {
    if (p->attribute == Attribute::DEFINING_MODULE_INDICANT) {
      String moduleId = Low::getMangledIndicant(a68, p->symbol(), nullptr, false, false);
      Moif *moif = moifNew(a68, moduleId);
      moif->prelude = moduleId << String("__prelude");
      moif->postlude = moduleId << String("__postlude");

      Node *moduleText = p->next->next;
      Parser::gccAssert(moduleText->attribute == Attribute::MODULE_TEXT);

      // Get modules exports from the revelation part.
      if (moduleText->sub->attribute == Attribute::REVELATION_PART) {
        Node *revelationPart = moduleText->sub;
        addPubRevelationsToMoif(a68, moif, revelationPart->sub);
      }

      Node *defPart =
          moduleText->sub->attribute == Attribute::REVELATION_PART ? moduleText->sub->next : moduleText->sub;
      Parser::gccAssert(defPart->attribute == Attribute::DEF_PART);
      Table *table = defPart->sub->symbolTable;
      Parser::gccAssert(table->publicRange);

      // The symbols of the declarations (mangled while lowering in C).
      Map<Tag *, String> symbols;
      List<Node *> ops;
      collectDefiningOperators(defPart, ops);
      Set<Tag *> declared;
      for (Tag *t = table->operators; t != nullptr; t = t->next) {
        declared.add(t);
      }
      for (Node *op : ops) {
        if (op->tag != nullptr && declared.contains(op->tag) && !symbols.containsKey(op->tag)) {
          symbols.put(op->tag, declSymbol(a68, op->tag, p->symbol()));
        }
      }

      for (Tag *t = table->indicants; t != nullptr; t = t->next) {
        if (t->publicized) {
          addIndicantToMoif(a68, moif, t);
        }
      }

      for (Tag *t = table->identifiers; t != nullptr; t = t->next) {
        if (t->publicized) {
          addIdentifierToMoif(a68, moif, t, declSymbol(a68, t, p->symbol()));
        }
      }

      for (Tag *t = table->priority; t != nullptr; t = t->next) {
        if (t->publicized) {
          addPrioToMoif(a68, moif, t);
        }
      }

      for (Tag *t = table->operators; t != nullptr; t = t->next) {
        if (t->publicized) {
          String s = symbols.get(t);
          addOperatorToMoif(a68, moif, t, s != nullptr ? s : declSymbol(a68, t, p->symbol()));
        }
      }

      asmOutputMoif(a68, asm_, moif);
    } else {
      doExports(a68, p->sub, asm_);
    }
  }
}

}  // namespace Exports
}  // namespace a68c
