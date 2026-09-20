/*-
 * Copyright (c) 2015 Ruslan Bukin <br@bsdpad.com>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/cdefs.h>
#include <sys/types.h>
#include <string.h>
#include <thread_db.h>

#include "libpthread_db.h"

void
pt_reg_to_ucontext(const struct reg *r, ucontext_t *uc)
{
	mcontext_t *mc = &uc->uc_mcontext;

	mc->mc_gpregs.r0 = r->r0;
	mc->mc_gpregs.ra = r->ra;
	mc->mc_gpregs.tp = r->tp;
	mc->mc_gpregs.sp = r->sp;
	memcpy(mc->mc_gpregs.gp_a, r->a, sizeof(mc->mc_gpregs.gp_a));
	memcpy(mc->mc_gpregs.gp_t, r->t, sizeof(mc->mc_gpregs.gp_t));
	memcpy(mc->mc_gpregs.gp_s, r->s, sizeof(mc->mc_gpregs.gp_s));
	mc->mc_gpregs.r21 = r->r21;
	mc->mc_gpregs.fp = r->fp;
	mc->mc_gpregs.gp_era = r->era;
	mc->mc_gpregs.gp_prmd = r->prmd;
}

void
pt_ucontext_to_reg(const ucontext_t *uc, struct reg *r)
{
	const mcontext_t *mc = &uc->uc_mcontext;

	r->r0 = mc->mc_gpregs.r0;
	r->ra = mc->mc_gpregs.ra;
	r->tp = mc->mc_gpregs.tp;
	r->sp = mc->mc_gpregs.sp;
	memcpy(r->a, mc->mc_gpregs.gp_a, sizeof(r->a));
	memcpy(r->t, mc->mc_gpregs.gp_t, sizeof(r->t));
	memcpy(r->s, mc->mc_gpregs.gp_s, sizeof(r->s));
	r->r21 = mc->mc_gpregs.r21;
	r->fp = mc->mc_gpregs.fp;
	r->era = mc->mc_gpregs.gp_era;
	r->prmd = mc->mc_gpregs.gp_prmd;
}

void
pt_fpreg_to_ucontext(const struct fpreg *r, ucontext_t *uc)
{
	mcontext_t *mc = &uc->uc_mcontext;
	unsigned int i;

	/*
	 * struct fpreg and struct fpregs do not have matching layouts: the
	 * fcc and fcsr fields are swapped and fcsr is narrower, so the
	 * fields must be copied individually.
	 */
	for (i = 0; i < 32; i++)
		mc->mc_fpregs.fp_regs[i] = r->fpr[i];
	mc->mc_fpregs.fp_fcsr = r->fcsr;
	mc->mc_fpregs.fcc = r->fcc;
	mc->mc_flags |= _MC_FP_VALID;
}

void
pt_ucontext_to_fpreg(const ucontext_t *uc, struct fpreg *r)
{
	const mcontext_t *mc = &uc->uc_mcontext;
	unsigned int i;

	if (mc->mc_flags & _MC_FP_VALID) {
		for (i = 0; i < 32; i++)
			r->fpr[i] = mc->mc_fpregs.fp_regs[i];
		r->fcsr = mc->mc_fpregs.fp_fcsr;
		r->fcc = mc->mc_fpregs.fcc;
	} else
		memset(r, 0, sizeof(*r));
}

void
pt_md_init(void)
{
}

int
pt_reg_sstep(struct reg *reg __unused, int step __unused)
{

	return (0);
}
