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
 * Control flow graph.
 *
 * Control flow graph is an abstract representation of a procedure.
 * It can be used with different instruction sets (IR, Z80IC, ...).
 * The procedure consists of a set of basic blocks connected with arcs.
 */

#include <adt/bitset.h>
#include <adt/list.h>
#include <assert.h>
#include <inttypes.h>
#include <merrno.h>
#include <opt/cfgraph.h>
#include <opt/mapvarset.h>
#include <stdlib.h>
#include <string.h>

/** Create control flow graph.
 *
 * @param ic_ops IC-specific operations
 * @param ic_arg IC-specific operations argument
 * @param rcfg Place to store pointer to new control flow graph.
 * @return EOk on success or an error code
 */
int cfgraph_create(cfgraph_ic_ops_t *ic_ops, void *ic_arg, cfgraph_t **rcfg)
{
	cfgraph_t *cfg;

	cfg = calloc(1, sizeof(cfgraph_t));
	if (cfg == NULL)
		return ENOMEM;

	cfg->vars = calloc(1, sizeof(char *));
	if (cfg->vars == NULL) {
		free(cfg);
		return ENOMEM;
	}

	cfg->ic_ops = ic_ops;
	cfg->ic_arg = ic_arg;
	list_initialize(&cfg->bblocks);
	cfg->next_bb_idx = 0;
	cfg->nvar_alloc = 1;
	cfg->nvars = 0;

	*rcfg = cfg;
	return EOK;
}

/** Destroy control flow graph.
 *
 * @param cfg Control flow graph or @c NULL
 */
void cfgraph_destroy(cfgraph_t *cfg)
{
	cfgraph_bblock_t *bblock;
	uint32_t i;

	if (cfg == NULL)
		return;

	bblock = cfgraph_bblock_first(cfg);
	while (bblock != NULL) {
		cfgraph_bblock_destroy(bblock);
		bblock = cfgraph_bblock_first(cfg);
	}

	for (i = 0; i < cfg->nvars; i++)
		free(cfg->vars[(size_t)i]);
	free(cfg->vars);
	free(cfg);
}

/** Print control flow graph.
 *
 * @param cfg Control flow graph
 * @param flags Printing flags
 * @param f Output file
 * @return EOK on success or an error code
 */
int cfgraph_print(cfgraph_t *cfg, cfgraph_print_flags_t flags, FILE *f)
{
	cfgraph_bblock_t *bblock;
	int rc;

	bblock = cfgraph_bblock_first(cfg);
	while (bblock != NULL) {
		rc = cfgraph_bblock_print(bblock, flags, f);
		if (rc != EOK)
			return rc;

		bblock = cfgraph_bblock_next(bblock);
	}

	return EOK;
}

/** Create CFG variable.
 *
 * @param cfg Control flow graph
 * @param varname Variable name
 * @return EOK on success or an error code
 */
int cfgraph_var_create(cfgraph_t *cfg, const char *varname)
{
	char **p;
	char *dname;

	if (cfg->nvars >= cfg->nvar_alloc) {
		p = (char **)realloc(cfg->vars, (size_t)cfg->nvar_alloc * 2 *
		    sizeof(char **));
		if (p == NULL)
			return ENOMEM;

		cfg->vars = p;
		cfg->nvar_alloc = cfg->nvar_alloc * 2;
	}

	dname = strdup(varname);
	if (dname == NULL)
		return ENOMEM;

	cfg->vars[(size_t)cfg->nvars++] = dname;
	return EOK;
}

/** Find variable by name.
 *
 * @param cfg Control flow graph
 * @param varname Variable name
 * @param ridx Place to store variable index, if found.
 * @return EOK on success, ENOENT if not found.
 */
int cfgraph_var_find(cfgraph_t *cfg, const char *varname, uint32_t *ridx)
{
	uint32_t i;

	for (i = 0; i < cfg->nvars; i++) {
		if (strcmp(cfg->vars[(size_t)i], varname) == 0) {
			*ridx = i;
			return EOK;
		}
	}

	return ENOENT;
}

/** Create basic block.
 *
 * @param cfg Control flow graph
 * @param rbblock Place to store pointer to new basic block.
 * @return EOk on success or an error code
 */
int cfgraph_bblock_create(cfgraph_t *cfg, cfgraph_bblock_t **rbblock)
{
	cfgraph_bblock_t *bblock;

	bblock = calloc(1, sizeof(cfgraph_bblock_t));
	if (bblock == NULL)
		return ENOMEM;

	bblock->cfg = cfg;
	list_append(&bblock->lbblocks, &cfg->bblocks);
	bblock->idx = cfg->next_bb_idx++;

	list_initialize(&bblock->preds);
	list_initialize(&bblock->succs);
	list_initialize(&bblock->instrs);

	*rbblock = bblock;
	return EOK;
}

/** Destroy basic block.
 *
 * @param bblock Basic block or @c NULL
 */
void cfgraph_bblock_destroy(cfgraph_bblock_t *bblock)
{
	cfgraph_instr_t *instr;
	cfgraph_arc_t *arc;

	if (bblock == NULL)
		return;

	list_remove(&bblock->lbblocks);

	instr = cfgraph_instr_first(bblock);
	while (instr != NULL) {
		cfgraph_instr_destroy(instr);
		instr = cfgraph_instr_first(bblock);
	}

	arc = cfgraph_pred_first(bblock);
	while (arc != NULL) {
		cfgraph_arc_destroy(arc);
		arc = cfgraph_pred_first(bblock);
	}

	arc = cfgraph_succ_first(bblock);
	while (arc != NULL) {
		cfgraph_arc_destroy(arc);
		arc = cfgraph_succ_first(bblock);
	}

	free(bblock);
}

/** Print basic block predecessors.
 *
 * @param bblock Basic block
 * @param f Output file
 * @return EOK on success or an error code
 */
static int cfgraph_bblock_print_preds(cfgraph_bblock_t *bblock, FILE *f)
{
	cfgraph_arc_t *pred;
	bool first;
	int rv;

	rv = fputs("/* from:", f);
	if (rv < 0)
		return EIO;

	first = true;
	pred = cfgraph_pred_first(bblock);
	while (pred != NULL) {
		rv = fprintf(f, "%s bb%" PRIu32, first ? "" : ",",
		    pred->src->idx);
		if (rv < 0)
			return EIO;

		first = false;
		pred = cfgraph_pred_next(pred);
	}

	rv = fputs(" */\n", f);
	if (rv < 0)
		return EIO;

	return EOK;
}

/** Print basic block successors.
 *
 * @param bblock Basic block
 * @param f Output file
 * @return EOK on success or an error code
 */
static int cfgraph_bblock_print_succs(cfgraph_bblock_t *bblock, FILE *f)
{
	cfgraph_arc_t *succ;
	bool first;
	int rv;

	rv = fputs("/* to:", f);
	if (rv < 0)
		return EIO;

	first = true;
	succ = cfgraph_succ_first(bblock);
	while (succ != NULL) {
		rv = fprintf(f, "%s bb%" PRIu32, first ? "" : ",",
		    succ->dest->idx);
		if (rv < 0)
			return EIO;

		first = false;
		succ = cfgraph_succ_next(succ);
	}

	rv = fputs(" */\n", f);
	if (rv < 0)
		return EIO;

	return EOK;
}

/** Print basic block.
 *
 * @param bblock Basic block
 * @param flags Printing flags
 * @param f Output file
 * @return EOK on success or an error code
 */
int cfgraph_bblock_print(cfgraph_bblock_t *bblock, cfgraph_print_flags_t flags,
    FILE *f)
{
	cfgraph_instr_t *instr;
	int rc;
	int rv;

	if ((flags & cpf_show_cfg) != cpf_none) {
		rv = fprintf(f, "/* bb%" PRIu32 " */\n", bblock->idx);
		if (rv < 0)
			return EIO;

		rc = cfgraph_bblock_print_preds(bblock, f);
		if (rc != EOK)
			return rc;
	}

	instr = cfgraph_instr_first(bblock);
	while (instr != NULL) {
		rc = cfgraph_instr_print(instr, f);
		if (rc != EOK)
			return rc;

		instr = cfgraph_instr_next(instr);
	}

	if ((flags & cpf_show_cfg) != cpf_none) {
		rc = cfgraph_bblock_print_succs(bblock, f);
		if (rc != EOK)
			return rc;
	}

	return EOK;
}

/** Return first basic block.
 *
 * @param cfg Control flow graph
 * @return First basic block or @c NULL if there are none
 */
cfgraph_bblock_t *cfgraph_bblock_first(cfgraph_t *cfg)
{
	link_t *link;

	link = list_first(&cfg->bblocks);
	if (link == NULL)
		return NULL;

	return list_get_instance(link, cfgraph_bblock_t, lbblocks);
}

/** Return next basic block.
 *
 * @param cur Current basic block
 * @return Next basic block or @c NULL @a cur is the last block
 */
cfgraph_bblock_t *cfgraph_bblock_next(cfgraph_bblock_t *cur)
{
	link_t *link;

	link = list_next(&cur->lbblocks, &cur->cfg->bblocks);
	if (link == NULL)
		return NULL;

	return list_get_instance(link, cfgraph_bblock_t, lbblocks);
}

/** Create control flow graph arc.
 *
 * @param src Source block
 * @param dest Destination block
 * @return EOK on success or an error code
 */
int cfgraph_arc_create(cfgraph_bblock_t *src, cfgraph_bblock_t *dest)
{
	cfgraph_arc_t *arc;

	arc = calloc(1, sizeof(cfgraph_arc_t));
	if (arc == NULL)
		return ENOMEM;

	arc->src = src;
	list_append(&arc->lsrc, &src->succs);
	arc->dest = dest;
	list_append(&arc->ldest, &dest->preds);

	return EOK;
}

/** Destroy control flow graph arc.
 *
 * @param arc Arc
 */
void cfgraph_arc_destroy(cfgraph_arc_t *arc)
{
	list_remove(&arc->lsrc);
	list_remove(&arc->ldest);
	free(arc);
}

/** Return arc from first predecessor of basic block.
 *
 * @param block Basic block
 * @return Arc from first predecessor of @a block or @c NULL if there are none
 */
cfgraph_arc_t *cfgraph_pred_first(cfgraph_bblock_t *bblock)
{
	link_t *link;

	link = list_first(&bblock->preds);
	if (link == NULL)
		return NULL;

	return list_get_instance(link, cfgraph_arc_t, ldest);
}

/** Return arc from next predecessor of basic block.
 *
 * @param cur Arc from current predecessor
 * @return Arc from next predecessor or @c NULL if @a cur is the last arc
 */
cfgraph_arc_t *cfgraph_pred_next(cfgraph_arc_t *cur)
{
	link_t *link;

	link = list_next(&cur->ldest, &cur->dest->preds);
	if (link == NULL)
		return NULL;

	return list_get_instance(link, cfgraph_arc_t, ldest);
}

/** Return arc to first successor of basic block.
 *
 * @param block Basic block
 * @return Arc to first successor of @a block or @c NULL if there are none
 */
cfgraph_arc_t *cfgraph_succ_first(cfgraph_bblock_t *bblock)
{
	link_t *link;

	link = list_first(&bblock->succs);
	if (link == NULL)
		return NULL;

	return list_get_instance(link, cfgraph_arc_t, lsrc);
}

/** Return arc to next successor of basic block.
 *
 * @param cur Arc to current successor
 * @return Arc to next successor or @c NULL if @a cur is the last arc
 */
cfgraph_arc_t *cfgraph_succ_next(cfgraph_arc_t *cur)
{
	link_t *link;

	link = list_next(&cur->lsrc, &cur->src->succs);
	if (link == NULL)
		return NULL;

	return list_get_instance(link, cfgraph_arc_t, lsrc);
}

/** Create instruction.
 *
 * @param bblock Basic block
 * @param icdata IC-specific data
 * @return EOk on success or an error code
 */
int cfgraph_instr_create(cfgraph_bblock_t *bblock, void *icdata)
{
	cfgraph_instr_t *instr;

	instr = calloc(1, sizeof(cfgraph_instr_t));
	if (instr == NULL)
		return ENOMEM;

	instr->bblock = bblock;
	list_append(&instr->linstrs, &bblock->instrs);
	instr->icdata = icdata;

	return EOK;
}

/** Destroy instruction.
 *
 * @param instr Instruction or @c NULL
 */
void cfgraph_instr_destroy(cfgraph_instr_t *instr)
{
	if (instr == NULL)
		return;

	list_remove(&instr->linstrs);
	free(instr);
}

/** Return first instruction in basic block.
 *
 * @param bblock Basic block
 * @return First instruction or @c NULL if there are none
 */
cfgraph_instr_t *cfgraph_instr_first(cfgraph_bblock_t *bblock)
{
	link_t *link;

	link = list_first(&bblock->instrs);
	if (link == NULL)
		return NULL;

	return list_get_instance(link, cfgraph_instr_t, linstrs);
}

/** Return next instruction in basic block.
 *
 * @param cur Current instruction
 * @return Next instruction or @c NULL @a cur is the last instruction
 */
cfgraph_instr_t *cfgraph_instr_next(cfgraph_instr_t *cur)
{
	link_t *link;

	link = list_next(&cur->linstrs, &cur->bblock->instrs);
	if (link == NULL)
		return NULL;

	return list_get_instance(link, cfgraph_instr_t, linstrs);
}

/** Return last instruction in basic block.
 *
 * @param bblock Basic block
 * @return Last instruction or @c NULL if there are none
 */
cfgraph_instr_t *cfgraph_instr_last(cfgraph_bblock_t *bblock)
{
	link_t *link;

	link = list_last(&bblock->instrs);
	if (link == NULL)
		return NULL;

	return list_get_instance(link, cfgraph_instr_t, linstrs);
}

/** Return previous instruction in basic block.
 *
 * @param cur Current instruction
 * @return Previous instruction or @c NULL @a cur is the first instruction
 */
cfgraph_instr_t *cfgraph_instr_prev(cfgraph_instr_t *cur)
{
	link_t *link;

	link = list_prev(&cur->linstrs, &cur->bblock->instrs);
	if (link == NULL)
		return NULL;

	return list_get_instance(link, cfgraph_instr_t, linstrs);
}

/** Print instruction.
 *
 * @param instr Instruction
 * @param f Output file
 * @return EOK on success or an error code
 */
int cfgraph_instr_print(cfgraph_instr_t *instr, FILE *f)
{
	cfgraph_t *cfg = instr->bblock->cfg;

	return cfg->ic_ops->instr_print(cfg->ic_arg, instr->icdata, f);
}

/** Get variables set by instruction.
 *
 * @param instr Instruction
 * @param pos Variable index (zero-based)
 * @return EOK on success, EDOM if pos is beyond the last valid position,
 *         EINVAL if instruction is not valid.
 */
int cfgraph_instr_get_out(cfgraph_instr_t *instr, uint32_t pos,
    const char **rvarname)
{
	cfgraph_t *cfg = instr->bblock->cfg;

	return cfg->ic_ops->instr_get_out(cfg->ic_arg, instr->icdata, pos,
	    rvarname);
}

/** Get variables clobbered by instruction.
 *
 * @param instr Instruction
 * @param pos Variable index (zero-based)
 * @return EOK on success, EDOM if pos is beyond the last valid position,
 *         EINVAL if instruction is not valid.
 */
int cfgraph_instr_get_clob(cfgraph_instr_t *instr, uint32_t pos,
    const char **rvarname)
{
	cfgraph_t *cfg = instr->bblock->cfg;

	return cfg->ic_ops->instr_get_clob(cfg->ic_arg, instr->icdata, pos,
	    rvarname);
}

/*** Compute instruction operands (GEN/KILL sets).
 *
 * @param instr Instruction
 * @param opbuf Operands structure where to store the information
 * @return EOK on success or an error code
 */
int cfgraph_instr_get_operands(cfgraph_instr_t *instr,
    cfgraph_instr_operands_t *opbuf)
{
	cfgraph_t *cfg = instr->bblock->cfg;
	uint32_t pos;
	uint32_t vidx;
	const char *varname;
	int rc;

	/* Compute gen bitset. */
	bitset_empty(opbuf->gen);
	pos = 0;
	while (true) {
		rc = cfgraph_instr_get_out(instr, pos, &varname);
		if (rc != EOK && rc != EDOM)
			return rc;
		if (rc != EOK)
			break;

		rc = cfgraph_var_find(cfg, varname, &vidx);
		if (rc != EOK) {
			/*
			 * Note: this should not happen. CFG variable list
			 * should contain all variables used in instructions
			 */
			(void)fprintf(stderr, "IR variable '%s' not found.\n",
			    varname);
			return EINVAL;
		}

		bitset_set(opbuf->gen, vidx, 1);
		++pos;
	}

	/* Compute gen bitset. */
	bitset_empty(opbuf->kill);
	pos = 0;
	while (true) {
		rc = cfgraph_instr_get_clob(instr, pos, &varname);
		if (rc != EOK && rc != EDOM)
			return rc;
		if (rc != EOK)
			break;

		rc = cfgraph_var_find(cfg, varname, &vidx);
		if (rc != EOK) {
			/*
			 * Note: this should not happen. CFG variable list
			 * should contain all variables used in instructions
			 */
			(void)fprintf(stderr, "IR variable '%s' not found.\n",
			    varname);
			return EINVAL;
		}

		bitset_set(opbuf->kill, vidx, 1);
		++pos;
	}

	return EOK;
}

/** Create basic block operand information structure.
 *
 * @param cfg Control flow graph
 * @param roperands Place to store pointer to new operands structure
 * @return EOK on success or an error code
 */
static int cfgraph_bblock_operands_create(cfgraph_t *cfg,
    cfgraph_bblock_operands_t **roperands)
{
	cfgraph_bblock_operands_t *operands;
	int rc;

	operands = calloc(1, sizeof(cfgraph_bblock_operands_t));
	if (operands == NULL)
		return ENOMEM;

	rc = map_varset_create(cfg, cfg->next_bb_idx, cfg->nvars,
	    &operands->gen);
	if (rc != EOK)
		goto error;

	rc = map_varset_create(cfg, cfg->next_bb_idx, cfg->nvars,
	    &operands->kill);
	if (rc != EOK)
		goto error;

	/* For each basic block, create varsets. */

	*roperands = operands;
	return EOK;
error:
	if (operands->gen != NULL)
		map_varset_destroy(operands->gen);
	free(operands);
	return rc;
}

int cfgraph_get_bblock_operands(cfgraph_t *cfg,
    cfgraph_bblock_operands_t **roperands)
{
	cfgraph_bblock_operands_t *operands = NULL;
	cfgraph_instr_operands_t *iop = NULL;
	cfgraph_bblock_t *bblock;
	cfgraph_instr_t *instr;
	int rc;

	rc = cfgraph_bblock_operands_create(cfg, &operands);
	if (rc != EOK)
		goto error;

	rc = cfgraph_instr_operands_create(cfg, &iop);
	if (rc != EOK)
		goto error;

	/* For each basic block. */
	bblock = cfgraph_bblock_first(cfg);
	while (bblock != NULL) {
		/* GEN[b] := {} */
		bitset_empty(operands->gen->varset[(size_t)bblock->idx]);
		/* KILL[b] := {} */
		bitset_empty(operands->kill->varset[(size_t)bblock->idx]);

		/* For each instruction in basic block. */
		instr = cfgraph_instr_first(bblock);
		while (instr != NULL) {
			/* Get instruction GEN/KILL sets. */
			rc = cfgraph_instr_get_operands(instr, iop);
			if (rc != EOK)
				return rc;

			/* GEN[b] := (GEN[b] - KILL[i]) U GEN[i] */
			bitset_diff_2(iop->kill,
			    operands->gen->varset[(size_t)bblock->idx]);
			bitset_union_2(iop->gen,
			    operands->gen->varset[(size_t)bblock->idx]);

			/* KILL[b] := KILL[b] U KILL[i] */
			bitset_union_2(iop->kill,
			    operands->kill->varset[(size_t)bblock->idx]);
			instr = cfgraph_instr_next(instr);
		}

		bblock = cfgraph_bblock_next(bblock);
	}

	cfgraph_instr_operands_destroy(iop);
	*roperands = operands;
	return EOK;
error:
	if (operands != NULL)
		cfgraph_bblock_operands_destroy(operands);
	return rc;
}

/** Destroy basci block operand information.
 *
 * @param operands Basic block operand information
 */
void cfgraph_bblock_operands_destroy(cfgraph_bblock_operands_t *operands)
{
	map_varset_destroy(operands->gen);
	map_varset_destroy(operands->kill);
	free(operands);
}

/** Create empty worklist.
 *
 * @param rworklist Place to store pointer to new worklist
 * @return EOK on success, ENOMEM if out of memory
 */
int cfgraph_worklist_create(cfgraph_worklist_t **rworklist)
{
	cfgraph_worklist_t *worklist;

	worklist = calloc(1, sizeof(cfgraph_worklist_t));
	if (worklist == NULL)
		return ENOMEM;

	list_initialize(&worklist->entries);
	*rworklist = worklist;
	return EOK;
}

/** Destroy worklist.
 *
 * @param worklist Worklist
 */
void cfgraph_worklist_destroy(cfgraph_worklist_t *worklist)
{
	cfgraph_bblock_t *bblock;

	bblock = cfgraph_worklist_get_first(worklist);
	while (bblock != NULL) {
		cfgraph_worklist_remove_first(worklist);
		bblock = cfgraph_worklist_get_first(worklist);
	}

	free(worklist);
}

/** Insert basic block (node) into worklist.
 *
 * @param worklist Worklist
 * @param bblock Basic block
 * @return EOK on success, ENOMEM if out of memory
 */
int cfgraph_worklist_insert(cfgraph_worklist_t *worklist,
    cfgraph_bblock_t *bblock)
{
	cfgraph_wlentry_t *entry;

	entry = calloc(1, sizeof(cfgraph_wlentry_t));
	if (entry == NULL)
		return ENOMEM;

	entry->worklist = worklist;
	entry->bblock = bblock;
	list_append(&entry->lentries, &worklist->entries);
	return EOK;
}

/** Get first basic block from worklist.
 *
 * @param worklist Worklist
 * @return First basic block in worklist or @c NULL if worklist is empty
 */
cfgraph_bblock_t *cfgraph_worklist_get_first(cfgraph_worklist_t *worklist)
{
	link_t *link;
	cfgraph_wlentry_t *entry;

	link = list_first(&worklist->entries);
	if (link == NULL)
		return NULL;

	entry = list_get_instance(link, cfgraph_wlentry_t, lentries);
	return entry->bblock;
}

/** Remove first basic block from worklist.
 *
 * @param worklist Worklist
 */
void cfgraph_worklist_remove_first(cfgraph_worklist_t *worklist)
{
	link_t *link;
	cfgraph_wlentry_t *entry;

	link = list_first(&worklist->entries);
	assert(link != NULL);

	entry = list_get_instance(link, cfgraph_wlentry_t, lentries);
	list_remove(&entry->lentries);
	free(entry);
}

/** Insert all basic blocks from control flow graph to worklist.
 *
 * @param worklist Worklist
 * @param cfg Control flow graph
 * @return EOK on success or an error code
 */
int cfgraph_worklist_insert_all(cfgraph_worklist_t *worklist, cfgraph_t *cfg)
{
	cfgraph_bblock_t *bblock;
	int rc;

	bblock = cfgraph_bblock_first(cfg);
	while (bblock != NULL) {
		rc = cfgraph_worklist_insert(worklist, bblock);
		if (rc != EOK)
			return rc;

		bblock = cfgraph_bblock_next(bblock);
	}

	return EOK;
}

/** Create instruction operand information structure.
 *
 * @param cfg Control flow graph
 * @param roperands Place to store pointer to new operands structure
 * @return EOK on success or an error code
 */
int cfgraph_instr_operands_create(cfgraph_t *cfg,
    cfgraph_instr_operands_t **roperands)
{
	cfgraph_instr_operands_t *operands;
	int rc;

	operands = calloc(1, sizeof(cfgraph_instr_operands_t));
	if (operands == NULL)
		return ENOMEM;

	rc = bitset_create(cfg->nvars, &operands->gen);
	if (rc != EOK)
		goto error;

	rc = bitset_create(cfg->nvars, &operands->kill);
	if (rc != EOK)
		goto error;

	*roperands = operands;
	return EOK;
error:
	if (operands->gen != NULL)
		bitset_destroy(operands->gen);
	free(operands);
	return rc;
}

/** Destroy instruction operand information.
 *
 * @param operands Instruction operand information
 */
void cfgraph_instr_operands_destroy(cfgraph_instr_operands_t *operands)
{
	bitset_destroy(operands->gen);
	bitset_destroy(operands->kill);
	free(operands);
}

/** Print varset.
 *
 * @param cfg Control flow graph
 * @param varset Bitset of variables
 */
int cfgraph_varset_print(cfgraph_t *cfg, bitset_t *varset, FILE *f)
{
	uint32_t i;
	uint8_t v;
	bool first;
	int rv;

	first = true;
	for (i = 0; i < cfg->nvars; i++) {
		v = bitset_get(varset, i);
		if (v != 0) {
			if (!first) {
				rv = fputs(", ", f);
				if (rv < 0)
					return EIO;
			} else {
				first = false;
			}

			rv = fputs(cfg->vars[(size_t)i], f);
			if (rv < 0)
				return EIO;
		}
	}

	return EOK;
}
