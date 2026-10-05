/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include <sys/cdefs.h>
#include <sys/param.h>

#include <inttypes.h>
#include <stdarg.h>
#include <stdlib.h>
#include <ucontext.h>

void _ctx_start(void);

void
ctx_done(ucontext_t *ucp)
{

	if (ucp->uc_link == NULL) {
		exit(0);
	} else {
		setcontext((const ucontext_t *)ucp->uc_link);
		abort();
	}
}

__weak_reference(__makecontext, makecontext);

void
__makecontext(ucontext_t *ucp, void (*func)(void), int argc, ...)
{
	struct gpregs *gp;
	va_list ap;
	int i;

	/* A valid context is required. */
	if (ucp == NULL)
		return;

	if ((argc < 0) || (argc > 8))
		return;

	gp = &ucp->uc_mcontext.mc_gpregs;

	va_start(ap, argc);
	/* Pass up to eight arguments in a0-a7 (gp_a[0]-gp_a[7]). */
	for (i = 0; i < argc && i < 8; i++)
		gp->gp_a[i] = va_arg(ap, uint64_t);
	va_end(ap);

	/* Set the stack (sp) */
	gp->sp = (__register_t)STACKALIGN(ucp->uc_stack.ss_sp +
	    ucp->uc_stack.ss_size);
	/* Arrange for return via the trampoline code. */
	gp->gp_era = (__register_t)_ctx_start;
	/* s0 = func, s1 = ucp (gp_s[0], gp_s[1]) */
	gp->gp_s[0] = (__register_t)func;
	gp->gp_s[1] = (__register_t)ucp;
}
