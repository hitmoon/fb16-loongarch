/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2021 Mitchell Horne <mhorne@FreeBSD.org>
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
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

/*
 * LoongArch GDB register numbering follows the architectural order r0..r31,
 * which is also the layout order of the general-purpose registers in both
 * struct trapframe and struct pcb, followed by the PC (tf_era).  GDB_NREGS is
 * therefore 33: 32 GPRs + PC.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kdb.h>
#include <sys/kernel.h>
#include <sys/proc.h>
#include <sys/signal.h>

#include <machine/frame.h>
#include <machine/gdb_machdep.h>
#include <machine/pcb.h>
#include <machine/loongarchreg.h>

#include <gdb/gdb.h>

/*
 * Map a GDB GPR register number onto the matching named field of a
 * trapframe.  Returns NULL if regnum is out of range.
 */
static uint64_t *
tf_gpr(struct trapframe *tf, int regnum)
{

	switch (regnum) {
	case GDB_REG_ZERO:
		return (&tf->r0);
	case GDB_REG_RA:
		return (&tf->tf_ra);
	case GDB_REG_TP:
		return (&tf->tf_tp);
	case GDB_REG_SP:
		return (&tf->tf_sp);
	case GDB_REG_FP:
		return (&tf->tf_fp);
	default:
		if (regnum >= GDB_REG_A0 && regnum < GDB_REG_T0)
			return (&tf->tf_a[regnum - GDB_REG_A0]);
		if (regnum >= GDB_REG_T0 && regnum < GDB_REG_R21)
			return (&tf->tf_t[regnum - GDB_REG_T0]);
		if (regnum == GDB_REG_R21)
			return (&tf->r21);
		if (regnum >= GDB_REG_S0 && regnum < GDB_REG_PC)
			return (&tf->tf_s[regnum - GDB_REG_S0]);
		return (NULL);
	}
}

/*
 * For other threads only the callee-saved registers are valid in the
 * saved pcb (see savectx): ra, tp, sp, fp, and s0-s8.
 */
static uint64_t *
pcb_gpr(struct pcb *pcb, int regnum)
{

	switch (regnum) {
	case GDB_REG_RA:
		return (&pcb->ra);
	case GDB_REG_TP:
		return (&pcb->tp);
	case GDB_REG_SP:
		return (&pcb->sp);
	case GDB_REG_FP:
		return (&pcb->fp);
	default:
		if (regnum >= GDB_REG_S0 && regnum < GDB_REG_PC)
			return (&pcb->s[regnum - GDB_REG_S0]);
		return (NULL);
	}
}

void *
gdb_cpu_getreg(int regnum, size_t *regsz)
{
	*regsz = gdb_cpu_regsz(regnum);

	if (kdb_thread == curthread) {
		if (regnum >= 0 && regnum < GDB_REG_PC)
			return (tf_gpr(kdb_frame, regnum));
		if (regnum == GDB_REG_PC)
			return (&kdb_frame->tf_era);
		return (NULL);
	}

	if (regnum == GDB_REG_PC)	/* Best effort: the resume PC is ra. */
		return (&kdb_thrctx->ra);
	return (pcb_gpr(kdb_thrctx, regnum));
}

void
gdb_cpu_setreg(int regnum, void *val)
{
	register_t regval = *(register_t *)val;
	uint64_t *reg;

	if (kdb_thread == curthread) {
		/* $zero (r0) is hardwired to zero by the architecture */
		if (regnum == GDB_REG_ZERO)
			return;
		reg = (regnum > 0 && regnum < GDB_REG_PC) ?
		    tf_gpr(kdb_frame, regnum) : NULL;
		if (reg != NULL)
			*reg = regval;
		else if (regnum == GDB_REG_PC)
			kdb_frame->tf_era = regval;
	}

	/* Keep the saved pcb context in sync for the callee-saved registers. */
	reg = pcb_gpr(kdb_thrctx, regnum);
	if (reg != NULL)
		*reg = regval;
	else if (regnum == GDB_REG_PC)
		kdb_thrctx->ra = regval;
}

int
gdb_cpu_signal(int type, int code)
{

	if (type == EXCCODE_BP)
		return (SIGTRAP);

	return (SIGEMT);
}
