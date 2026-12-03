/*
 * Copyright 2026 Jiri Svoboda
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included
 * in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

/*
 * Compiler types
 */

#ifndef TYPES_COMP_H
#define TYPES_COMP_H

#include <adt/list.h>
#include <stdbool.h>
#include <types/ast.h>
#include <types/cgen/cgen.h>
#include <types/ir/ir.h>
#include <types/ir/irlexer.h>
#include <types/ir/iropt.h>
#include <types/lexer.h>
#include <types/object/linker.h>
#include <types/object/object.h>
#include <types/preproc/preproc.h>
#include <types/symbols.h>
#include <types/tape/tape.h>
#include <types/z80/iclexer.h>
#include <types/z80/z80ic.h>

/** Compiler token */
typedef struct comp_tok {
	/** Containing compiler module */
	struct comp_module *mod;
	/** Link in list of tokens */
	link_t ltoks;
	/** Lexer token */
	lexer_tok_t tok;
} comp_tok_t;

/** Compiler module type */
typedef enum {
	/** C source file */
	cmt_csrc,
	/** C header file */
	cmt_chdr,
	/** IR file */
	cmt_ir,
	/** IC (.s) file */
	cmt_ic,
	/** OBJ file */
	cmt_obj
} comp_mtype_t;

/** Compiler module */
typedef struct comp_module {
	/** Containing compiler */
	struct comp *comp;
	/** Link to comp->mods */
	link_t lmods;
	/** Module type */
	comp_mtype_t mtype;
	/** File name */
	char *fname;
	/** C preprocessor or @c NULL */
	preproc_t *preproc;
	/** C lexer or @c NULL */
	lexer_t *lexer;
	/** IR lexer or @c NULL */
	ir_lexer_t *ir_lexer;
	/** Z80 IC lexer or @c NULL */
	z80ic_lexer_t *ic_lexer;
	/** Tokens */
	list_t toks; /* of comp_tok_t */
	/** Module was lexed. */
	bool lexed;
	/** Module AST */
	ast_module_t *ast;
	/** Module symbols */
	symbols_t *symbols;
	/** Module IR */
	ir_module_t *ir;
	/** Module Z80 IC with virtual registers */
	z80ic_module_t *vric;
	/** Module Z80 IC */
	z80ic_module_t *ic;
	/** Module binary object */
	obj_object_t *object;
} comp_module_t;

/** Compiler include directory */
typedef struct {
	/** Containing compiler */
	struct comp *comp;
	/** Link to @c comp->incldirs */
	link_t lincldirs;
	/** Directory name */
	char *dirname;
} comp_incldir_t;

/** Compiler output type */
typedef enum {
	/** Application */
	cot_app,
	/** Library */
	cot_library
} comp_outtype_t;

/** Compiler */
typedef struct comp {
	/** Base directory from which compiler files are located. */
	char *base_dir;
	/** Modules (comp_module_t) */
	list_t mods;
	/** Include directories (comp_incldir_t) */
	list_t incldirs;
	/** Code generator flags */
	cgen_flags_t cgflags;
	/** IR optimizer flags */
	iropt_flags_t iroflags;
	/** Linker flags */
	obj_linker_flags_t lflags;
	/** Output type */
	comp_outtype_t outtype;
	/** Linked object */
	obj_object_t *linked_object;
	/** Tape image */
	tape_t *tape;
} comp_t;

/** Compiler parser input */
typedef struct {
	int dummy;
} comp_parser_input_t;

/** Compiler IR parser input */
typedef struct {
	ir_lexer_t *ir_lexer;
	ir_lexer_tok_t itok;
	bool have_tok;
} comp_ir_parser_input_t;

/** Compiler Z80 IC parser input */
typedef struct {
	z80ic_lexer_t *ic_lexer;
	z80ic_lexer_tok_t itok;
	bool have_tok;
} comp_z80ic_parser_input_t;

/** Compiler flags */
typedef enum {
	/** No flags */
	compf_none = 0x0,
	/** Dump internal AST */
	compf_dump_ast = 0x1,
	/** Dump tokenized source file */
	compf_dump_toks = 0x2,
	/** Dump intermediate representation */
	compf_dump_ir = 0x4,
	/** Dump instruction code with virtual registers */
	compf_dump_vric = 0x8,
	/** Dump binary object */
	compf_dump_obj = 0x10,
	/** Do not compile, preprocess only */
	compf_no_comp = 0x20,
	/** Do not select IC-specific instructions stop after IR codegen */
	compf_no_isel = 0x40,
	/** Do not emit binary instructions */
	compf_no_emit = 0x80,
	/** Do not link into an executable */
	compf_no_link = 0x100,
	/** Do not make a tape image */
	compf_no_tape = 0x200,
	/** Do not implicitly link with standard libraries */
	compf_no_stdlib = 0x400
} comp_flags_t;

enum {
	org_default = 0x8000u,
};

#endif
