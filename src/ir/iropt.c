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
 * IR optimization
 */

#include <ir/ir.h>
#include <ir/ircfg.h>
#include <ir/iropt.h>
#include <merrno.h>
#include <opt/cfgraph.h>
#include <opt/reachdef.h>

static int iropt_bblock_print(cfgraph_bblock_t *, reachdef_t *, FILE *);
static int iropt_cfg_print(cfgraph_t *, reachdef_t *, FILE *);

/** Optimize IR procedure.
 *
 * @param proc IR procedure
 * @param flags IR optimizer flags
 * @return EOK on success or an error code
 */
static int iropt_proc_optimize(ir_proc_t *proc, iropt_flags_t flags)
{
	cfgraph_t *cfg;
	cfgraph_print_flags_t pflags;
	reachdef_t *reachdef;
	int rc;

	/* Skip declarations without body. */
	if (proc->lblock == NULL)
		return EOK;

	rc = ircfg_create(proc, &cfg);
	if (rc != EOK)
		return rc;

	if ((flags & irof_dump_stg) != irof_none) {
		(void)printf("iropt_proc_optimize(ident='%s')\n", proc->ident);

		pflags = cpf_none;
		if ((flags & irof_show_cfg) != irof_none)
			pflags |= cpf_show_cfg;

		rc = cfgraph_print(cfg, pflags, stdout);
		if (rc != EOK) {
			cfgraph_destroy(cfg);
			return rc;
		}
	}

	rc = reachdef_compute(cfg, &reachdef);
	if (rc != EOK) {
		cfgraph_destroy(cfg);
		return rc;
	}

	if ((flags & irof_dump_step) != irof_none) {
		rc = iropt_cfg_print(cfg, reachdef, stdout);
		if (rc != EOK)
			return rc;
	}

	reachdef_destroy(reachdef);
	cfgraph_destroy(cfg);
	return EOK;
}

/** Optimize IR declaration.
 *
 * @param module IR module
 * @param flags IR optimizer flags
 * @return EOK on success or an error code
 */
static int iropt_decln_optimize(ir_decln_t *decln, iropt_flags_t flags)
{
	int rc;

	switch (decln->dtype) {
	case ird_proc:
		rc = iropt_proc_optimize((ir_proc_t *) decln->ext, flags);
		break;
	default:
		rc = EOK;
		break;
	}

	if (rc != EOK)
		return rc;

	return EOK;
}

/** Optimize IR module.
 *
 * @param module IR module
 * @param flags IR optimizer flags
 * @return EOK on success or an error code
 */
int iropt_module_optimize(ir_module_t *module, iropt_flags_t flags)
{
	ir_decln_t *decln;
	int rc;

	decln = ir_module_first(module);
	while (decln != NULL) {
		rc = iropt_decln_optimize(decln, flags);
		if (rc != EOK)
			return rc;

		decln = ir_module_next(decln);
	}

	return EOK;
}

/** Print basic block.
 *
 * @param bblock Basic block
 * @param reachdef Reaching definitions
 * @param f Output file
 * @return EOK on success or an error code.
 */
static int iropt_bblock_print(cfgraph_bblock_t *bblock, reachdef_t *reachdef,
    FILE *f)
{
	cfgraph_instr_t *instr;
	int rc;
	int rv;

	rv = fprintf(f, "/* BB in: ");
	if (rv < 0)
		return EIO;

	rc = cfgraph_varset_print(bblock->cfg,
	    reachdef->bbin->varset[(size_t)bblock->idx], f);
	if (rc != EOK)
		return rc;

	rv = fprintf(f, " */\n");
	if (rv < 0)
		return EIO;

	instr = cfgraph_instr_first(bblock);
	while (instr != NULL) {
		rc = cfgraph_instr_print(instr, f);
		if (rc != EOK)
			return rc;

		instr = cfgraph_instr_next(instr);
	}

	rv = fprintf(f, "/* BB out: ");
	if (rv < 0)
		return EIO;

	rc = cfgraph_varset_print(bblock->cfg,
	    reachdef->bbout->varset[(size_t)bblock->idx], f);
	if (rc != EOK)
		return rc;

	rv = fprintf(f, " */\n");
	if (rv < 0)
		return EIO;

	return EOK;
}

/** Print control flow graph.
 *
 * @param cfg Control flow graph
 * @param reachdef Reaching definitions
 * @param f Output file
 * @return EOK on success or an error code.
 */
static int iropt_cfg_print(cfgraph_t *cfg, reachdef_t *reachdef,
    FILE *f)
{
	cfgraph_bblock_t *bblock;
	int rc;

	bblock = cfgraph_bblock_first(cfg);
	while (bblock != NULL) {
		rc = iropt_bblock_print(bblock, reachdef, f);
		if (rc != EOK)
			return rc;

		bblock = cfgraph_bblock_next(bblock);
	}

	return EOK;
}
