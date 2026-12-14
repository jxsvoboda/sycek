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
 * IR control flow graph
 */

#include <ir/ir.h>
#include <ir/ircfg.h>
#include <merrno.h>
#include <opt/cfgraph.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static int ircfg_instr_print(void *, void *, FILE *);
static int ircfg_instr_get_out(void *, void *, uint32_t, const char **);
static int ircfg_instr_get_clob(void *, void *, uint32_t, const char **);

static cfgraph_ic_ops_t ircfg_ops = {
	.instr_print = ircfg_instr_print,
	.instr_get_out = ircfg_instr_get_out,
	.instr_get_clob = ircfg_instr_get_clob
};

static bool ircfg_bblock_uncond_jmpret(cfgraph_bblock_t *);
static int ircfg_bblock_add_succs(cfgraph_bblock_t *);
static cfgraph_bblock_t *ircfg_bblock_by_label(cfgraph_t *, const char *);

/** Create control flow graph for an IR procedure.
 *
 * @param proc IR procedure
 * @param rcfg Place to store pointer to new control flow graph.
 * @return EOK on success or an error code
 */
int ircfg_create(ir_proc_t *proc, cfgraph_t **rcfg)
{
	cfgraph_t *cfg;
	ir_lblock_entry_t *entry;
	cfgraph_bblock_t *cur;
	cfgraph_bblock_t *prev;
	cfgraph_bblock_t *bblock;
	const char *varname;
	uint32_t var_idx;
	bool block_start;
	int rc;

	rc = cfgraph_create(&ircfg_ops, (void *)proc, &cfg);
	if (rc != EOK)
		return rc;

	cur = prev = NULL;
	block_start = true;

	entry = ir_lblock_first(proc->lblock);
	while (entry != NULL) {
		/* Label, but we are not at beginning of block. */
		if (entry->label != NULL && !block_start) {
			/* End current basic block. */
			prev = cur;
			cur = NULL;
		}

		if (cur == NULL) {
			/* New basic block. */
			rc = cfgraph_bblock_create(cfg, &cur);
			if (rc != EOK)
				goto error;

			block_start = true;

			if (prev != NULL && !ircfg_bblock_uncond_jmpret(prev)) {
				rc = cfgraph_arc_create(prev, cur);
				if (rc != EOK)
					goto error;
			}
		}

		rc = cfgraph_instr_create(cur, (void *)entry);
		if (rc != EOK)
			goto error;

		if (entry->instr != NULL) {
			varname = ir_instr_get_gen_var(entry->instr);
			if (varname != NULL) {
				rc = cfgraph_var_find(cfg, varname, &var_idx);
				(void)var_idx;
				if (rc != EOK) {
					rc = cfgraph_var_create(cfg, varname);
					if (rc != EOK)
						goto error;
				}
			}

			block_start = false;

			/*
			 * Does the instruction transfer the control
			 * somewhere else?
			 */
			if (ir_instr_is_jmpret(entry->instr)) {
				/* End current basic block. */
				prev = cur;
				cur = NULL;
			}
		}

		entry = ir_lblock_next(entry);
	}

	bblock = cfgraph_bblock_first(cfg);
	while (bblock != NULL) {
		rc = ircfg_bblock_add_succs(bblock);
		if (rc != EOK)
			goto error;

		bblock = cfgraph_bblock_next(bblock);
	}

	*rcfg = cfg;
	return EOK;
error:
	cfgraph_destroy(cfg);
	return rc;
}

/** Print IR CFG instruction.
 *
 * @param cfg_arg CFG-specific argument
 * @param instr_arg Instruction-specific argument
 * @param outf Output file
 * @return EOK on success or an error code.
 */
static int ircfg_instr_print(void *cfg_arg, void *instr_arg, FILE *outf)
{
	ir_proc_t *proc = (ir_proc_t *)cfg_arg;
	ir_lblock_entry_t *entry = (ir_lblock_entry_t *)instr_arg;
	int rc;

	(void)proc;

	rc = ir_lblock_entry_print(entry, outf);
	if (rc != EOK)
		return rc;

	return EOK;
}

/** Get variables set by instruction.
 *
 * @param cfg_arg CFG-specific argument
 * @param instr_arg Instruction-specific argument
 * @param pos Variable index (starting with 0)
 * @param rvarname Place to store pointer to variable name
 * @return EOK on success, EDOM if pos is beyond last usable position,
 *         EINVAL if instruction is invalid
 */
static int ircfg_instr_get_out(void *cfg_arg, void *instr_arg, uint32_t pos,
    const char **rvarname)
{
	ir_lblock_entry_t *entry = (ir_lblock_entry_t *)instr_arg;
	ir_oper_t *oper;
	ir_oper_var_t *opvar;

	(void)cfg_arg;

	/* IR instructions set at most one variable. */
	if (pos > 0)
		return EDOM;

	if (entry->instr == NULL)
		return EDOM;

	if (entry->instr->dest == NULL)
		return EDOM;

	oper = entry->instr->dest;
	if (oper->optype != iro_var) {
		(void)fprintf(stderr, "Invalid IR destination operand.\n");
		return EINVAL;
	}

	opvar = (ir_oper_var_t *)oper->ext;
	*rvarname = opvar->varname;
	return EOK;
}

/** Get variables clobbered by instruction.
 *
 * @param cfg_arg CFG-specific argument
 * @param instr_arg Instruction-specific argument
 * @param pos Variable index (starting with 0)
 * @param rvarname Place to store pointer to variable name
 * @return EOK on success, EDOM if pos is beyond last usable position,
 *         EINVAL if instruction is invalid
 */
static int ircfg_instr_get_clob(void *cfg_arg, void *instr_arg, uint32_t pos,
    const char **rvarname)
{
	(void)cfg_arg;
	(void)instr_arg;
	(void)pos;
	(void)rvarname;

	/* IR instructions never clobber any variable. */
	return EDOM;
}

/** Determine if basic block ends with unconditional jump or return.
 *
 * @param bblock Basic block
 * @return @c true iff block ends with unconditional jump or return.
 */
static bool ircfg_bblock_uncond_jmpret(cfgraph_bblock_t *bblock)
{
	cfgraph_instr_t *instr;
	ir_lblock_entry_t *entry;

	instr = cfgraph_instr_last(bblock);
	entry = (ir_lblock_entry_t *)instr->icdata;
	if (entry->instr == NULL)
		return false;

	return ir_instr_is_uncond_jmpret(entry->instr);
}

/** Add arcs to basic block successors.
 *
 * @param bblock Basic block
 * @return EOK on success or an error ccode
 */
static int ircfg_bblock_add_succs(cfgraph_bblock_t *bblock)
{
	cfgraph_instr_t *instr;
	ir_lblock_entry_t *entry;
	cfgraph_bblock_t *dest;
	const char *dlabel;
	int rc;

	instr = cfgraph_instr_last(bblock);
	entry = (ir_lblock_entry_t *)instr->icdata;
	if (entry->instr == NULL)
		return EOK;

	dlabel = NULL;
	rc = ir_instr_jump_target(entry->instr, &dlabel);
	if (rc != EOK)
		return rc;

	if (dlabel == NULL)
		return EOK;

	dest = ircfg_bblock_by_label(bblock->cfg, dlabel);
	if (dest == NULL) {
		(void)fprintf(stderr, "Undefined label '%s'.\n", dlabel);
		return EINVAL;
	}

	if (dest != NULL) {
		rc = cfgraph_arc_create(bblock, dest);
		if (rc != EOK)
			return rc;
	}

	return EOK;
}

/** Find basic block by label.
 *
 * @param cfg Control flow graph
 * @param label Label
 * @return Basic block with the specified label or @c NULL if not found.
 */
static cfgraph_bblock_t *ircfg_bblock_by_label(cfgraph_t *cfg,
    const char *label)
{
	cfgraph_bblock_t *bblock;
	cfgraph_instr_t *instr;
	ir_lblock_entry_t *entry;

	bblock = cfgraph_bblock_first(cfg);
	while (bblock != NULL) {
		instr = cfgraph_instr_first(bblock);
		while (instr != NULL) {
			entry = (ir_lblock_entry_t *)instr->icdata;

			if (entry->label != NULL &&
			    strcmp(entry->label, label) == 0)
				return bblock;

			if (entry->instr != NULL)
				break;

			instr = cfgraph_instr_next(instr);
		}
		bblock = cfgraph_bblock_next(bblock);
	}

	return NULL;
}
