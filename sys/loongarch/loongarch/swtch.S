/*-
 * Copyright (c) 2015-2017 Ruslan Bukin <br@bsdpad.com>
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

#include "assym.inc"
#include "opt_sched.h"

#include <machine/param.h>
#include <machine/asm.h>
#include <machine/loongarchreg.h>
#include <machine/pte.h>

#define RSIZE 8

.macro	strel_mb
	dbar	0x12
.endm

.macro	ldacq_mb
	dbar	0x14
.endm

.macro __fpe_state_save p
	csrrd	$t0, LOONGARCH_CSR_EUEN
	andi	$t1, $t0, CSR_EUEN_FPEN
	beqz	$t1, 89f

	movfcsr2gr $t3, $fcsr0
	st.d	$t3, \p, PCB_FCSR0

	movcf2gr $t3, $fcc0
	or	$t2, $t3, $zero
	movcf2gr $t3, $fcc1
	bstrins.d $t2, $t3, 0xf, 0x8
	movcf2gr $t3, $fcc2
	bstrins.d $t2, $t3, 0x17, 0x10
	movcf2gr $t3, $fcc3
	bstrins.d $t2, $t3, 0x1f, 0x18
	movcf2gr $t3, $fcc4
	bstrins.d $t2, $t3, 0x27, 0x20
	movcf2gr $t3, $fcc5
	bstrins.d $t2, $t3, 0x2f, 0x28
	movcf2gr $t3, $fcc6
	bstrins.d $t2, $t3, 0x37, 0x30
	movcf2gr $t3, $fcc7
	bstrins.d $t2, $t3, 0x3f, 0x38
	st.d	$t2, \p, PCB_FCC

	andi	$t1, $t0, CSR_EUEN_LASXEN
	bnez	$t1, 82f
	andi	$t1, $t0, CSR_EUEN_LSXEN
	bnez	$t1, 81f

	fst.d	$fa0, \p, (PCB_VREGS + 0 * 32)
	fst.d	$fa1, \p, (PCB_VREGS + 1 * 32)
	fst.d	$fa2, \p, (PCB_VREGS + 2 * 32)
	fst.d	$fa3, \p, (PCB_VREGS + 3 * 32)
	fst.d	$fa4, \p, (PCB_VREGS + 4 * 32)
	fst.d	$fa5, \p, (PCB_VREGS + 5 * 32)
	fst.d	$fa6, \p, (PCB_VREGS + 6 * 32)
	fst.d	$fa7, \p, (PCB_VREGS + 7 * 32)
	fst.d	$ft0, \p, (PCB_VREGS + 8 * 32)
	fst.d	$ft1, \p, (PCB_VREGS + 9 * 32)
	fst.d	$ft2, \p, (PCB_VREGS + 10 * 32)
	fst.d	$ft3, \p, (PCB_VREGS + 11 * 32)
	fst.d	$ft4, \p, (PCB_VREGS + 12 * 32)
	fst.d	$ft5, \p, (PCB_VREGS + 13 * 32)
	fst.d	$ft6, \p, (PCB_VREGS + 14 * 32)
	fst.d	$ft7, \p, (PCB_VREGS + 15 * 32)
	fst.d	$ft8, \p, (PCB_VREGS + 16 * 32)
	fst.d	$ft9, \p, (PCB_VREGS + 17 * 32)
	fst.d	$ft10, \p, (PCB_VREGS + 18 * 32)
	fst.d	$ft11, \p, (PCB_VREGS + 19 * 32)
	fst.d	$ft12, \p, (PCB_VREGS + 20 * 32)
	fst.d	$ft13, \p, (PCB_VREGS + 21 * 32)
	fst.d	$ft14, \p, (PCB_VREGS + 22 * 32)
	fst.d	$ft15, \p, (PCB_VREGS + 23 * 32)
	fst.d	$fs0, \p, (PCB_VREGS + 24 * 32)
	fst.d	$fs1, \p, (PCB_VREGS + 25 * 32)
	fst.d	$fs2, \p, (PCB_VREGS + 26 * 32)
	fst.d	$fs3, \p, (PCB_VREGS + 27 * 32)
	fst.d	$fs4, \p, (PCB_VREGS + 28 * 32)
	fst.d	$fs5, \p, (PCB_VREGS + 29 * 32)
	fst.d	$fs6, \p, (PCB_VREGS + 30 * 32)
	fst.d	$fs7, \p, (PCB_VREGS + 31 * 32)
	b	89f
81:
	.irp i, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	vst	$vr\i, \p, (PCB_VREGS + \i * 32)
	.endr
	b	89f
82:
	.irp i, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	xvst	$xr\i, \p, (PCB_VREGS + \i * 32)
	.endr
89:
.endm

.macro __fpe_state_load p
	ld.d	$t1, \p, PCB_FPFLAGS
	andi	$t1, $t1, (CSR_EUEN_FPEN | CSR_EUEN_LSXEN | CSR_EUEN_LASXEN)
	csrrd	$t0, LOONGARCH_CSR_EUEN
	andi	$t2, $t0, (CSR_EUEN_FPEN | CSR_EUEN_LSXEN | CSR_EUEN_LASXEN)
	beq	$t2, $t1, 90f
	li.d	$t3, (CSR_EUEN_FPEN | CSR_EUEN_LSXEN | CSR_EUEN_LASXEN)
	andn	$t0, $t0, $t3
	or	$t0, $t0, $t1
	csrwr	$t0, LOONGARCH_CSR_EUEN
90:
	beqz	$t1, 99f

	ld.d	$t0, \p, PCB_FCSR0
	movgr2fcsr $fcsr0, $t0

	ld.d	$t0, \p, PCB_FCC
	bstrpick.d $t2, $t0, 7, 0
	movgr2cf $fcc0, $t2
	bstrpick.d $t2, $t0, 15, 8
	movgr2cf $fcc1, $t2
	bstrpick.d $t2, $t0, 23, 16
	movgr2cf $fcc2, $t2
	bstrpick.d $t2, $t0, 31, 24
	movgr2cf $fcc3, $t2
	bstrpick.d $t2, $t0, 39, 32
	movgr2cf $fcc4, $t2
	bstrpick.d $t2, $t0, 47, 40
	movgr2cf $fcc5, $t2
	bstrpick.d $t2, $t0, 55, 48
	movgr2cf $fcc6, $t2
	bstrpick.d $t2, $t0, 63, 56
	movgr2cf $fcc7, $t2

	andi	$t2, $t1, CSR_EUEN_LASXEN
	bnez	$t2, 92f
	andi	$t2, $t1, CSR_EUEN_LSXEN
	bnez	$t2, 91f

	fld.d	$fa0, \p, (PCB_VREGS + 0 * 32)
	fld.d	$fa1, \p, (PCB_VREGS + 1 * 32)
	fld.d	$fa2, \p, (PCB_VREGS + 2 * 32)
	fld.d	$fa3, \p, (PCB_VREGS + 3 * 32)
	fld.d	$fa4, \p, (PCB_VREGS + 4 * 32)
	fld.d	$fa5, \p, (PCB_VREGS + 5 * 32)
	fld.d	$fa6, \p, (PCB_VREGS + 6 * 32)
	fld.d	$fa7, \p, (PCB_VREGS + 7 * 32)
	fld.d	$ft0, \p, (PCB_VREGS + 8 * 32)
	fld.d	$ft1, \p, (PCB_VREGS + 9 * 32)
	fld.d	$ft2, \p, (PCB_VREGS + 10 * 32)
	fld.d	$ft3, \p, (PCB_VREGS + 11 * 32)
	fld.d	$ft4, \p, (PCB_VREGS + 12 * 32)
	fld.d	$ft5, \p, (PCB_VREGS + 13 * 32)
	fld.d	$ft6, \p, (PCB_VREGS + 14 * 32)
	fld.d	$ft7, \p, (PCB_VREGS + 15 * 32)
	fld.d	$ft8, \p, (PCB_VREGS + 16 * 32)
	fld.d	$ft9, \p, (PCB_VREGS + 17 * 32)
	fld.d	$ft10, \p, (PCB_VREGS + 18 * 32)
	fld.d	$ft11, \p, (PCB_VREGS + 19 * 32)
	fld.d	$ft12, \p, (PCB_VREGS + 20 * 32)
	fld.d	$ft13, \p, (PCB_VREGS + 21 * 32)
	fld.d	$ft14, \p, (PCB_VREGS + 22 * 32)
	fld.d	$ft15, \p, (PCB_VREGS + 23 * 32)
	fld.d	$fs0, \p, (PCB_VREGS + 24 * 32)
	fld.d	$fs1, \p, (PCB_VREGS + 25 * 32)
	fld.d	$fs2, \p, (PCB_VREGS + 26 * 32)
	fld.d	$fs3, \p, (PCB_VREGS + 27 * 32)
	fld.d	$fs4, \p, (PCB_VREGS + 28 * 32)
	fld.d	$fs5, \p, (PCB_VREGS + 29 * 32)
	fld.d	$fs6, \p, (PCB_VREGS + 30 * 32)
	fld.d	$fs7, \p, (PCB_VREGS + 31 * 32)
	b	99f
91:
	.irp i, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	vld	$vr\i, \p, (PCB_VREGS + \i * 32)
	.endr
	b	99f
92:
	.irp i, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	xvld	$xr\i, \p, (PCB_VREGS + \i * 32)
	.endr
99:
.endm

/*
 * void
 * fpe_state_save(struct thread *td)
 */
ENTRY(fpe_state_save)
	ld.d	$a0, $a0, TD_PCB
	__fpe_state_save $a0
	jr	$ra
END(fpe_state_save)

/*
 * void
 * fpe_state_load(struct thread *td)
 */
ENTRY(fpe_state_load)
	ld.d	$a0, $a0, TD_PCB
	__fpe_state_load $a0
	jr	$ra
END(fpe_state_load)

/*
 * void
 * fpe_state_clear(void)
 */
ENTRY(fpe_state_clear)
	/*
	 * Only clear FPU registers if FPU is enabled.  fpe_state_clear
	 * may be called from the FPDIS trap handler before FPU is enabled
	 * for the current thread.  Accessing FPU registers with FPU
	 * disabled raises exception 0xf.
	 */
	csrrd	$t1, LOONGARCH_CSR_EUEN
	andi	$t1, $t1, CSR_EUEN_FPEN
	beqz	$t1, 1f

	li.w	$t0, 0
	movgr2fr.d $fa0, $t0
	movgr2fr.d $fa1, $t0
	movgr2fr.d $fa2, $t0
	movgr2fr.d $fa3, $t0
	movgr2fr.d $fa4, $t0
	movgr2fr.d $fa5, $t0
	movgr2fr.d $fa6, $t0
	movgr2fr.d $fa7, $t0

	movgr2fr.d $ft0, $t0
	movgr2fr.d $ft1, $t0
	movgr2fr.d $ft2, $t0
	movgr2fr.d $ft3, $t0
	movgr2fr.d $ft4, $t0
	movgr2fr.d $ft5, $t0
	movgr2fr.d $ft6, $t0
	movgr2fr.d $ft7, $t0
	movgr2fr.d $ft8, $t0
	movgr2fr.d $ft9, $t0
	movgr2fr.d $ft10, $t0
	movgr2fr.d $ft11, $t0
	movgr2fr.d $ft12, $t0
	movgr2fr.d $ft13, $t0
	movgr2fr.d $ft14, $t0
	movgr2fr.d $ft15, $t0

	movgr2fr.d $fs0, $t0
	movgr2fr.d $fs1, $t0
	movgr2fr.d $fs2, $t0
	movgr2fr.d $fs3, $t0
	movgr2fr.d $fs4, $t0
	movgr2fr.d $fs5, $t0
	movgr2fr.d $fs6, $t0
	movgr2fr.d $fs7, $t0

1:
	jr	$ra
END(fpe_state_clear)

/*
 * void cpu_throw(struct thread *old __unused, struct thread *new)
 */
ENTRY(cpu_throw)
	/* Activate the new thread's pmap. */
	move	$s0, $a1
	move	$a0, $a1
	bl	_C_LABEL(pmap_activate_sw)
	move	$a0, $s0

	/* Store the new curthread */
	st.d	$a0, $r21, PC_CURTHREAD
	/* And the new pcb */
	ld.d	$a3, $a0, TD_PCB
	st.d	$a3, $r21, PC_CURPCB
	__fpe_state_load $a3

	/* s[0-8] */
	ld.d	$s0, $a3, (PCB_S + 0 * 8)
	ld.d	$s1, $a3, (PCB_S + 1 * 8)
	ld.d	$s2, $a3, (PCB_S + 2 * 8)
	ld.d	$s3, $a3, (PCB_S + 3 * 8)
	ld.d	$s4, $a3, (PCB_S + 4 * 8)
	ld.d	$s5, $a3, (PCB_S + 5 * 8)
	ld.d	$s6, $a3, (PCB_S + 6 * 8)
	ld.d	$s7, $a3, (PCB_S + 7 * 8)
	ld.d	$s8, $a3, (PCB_S + 8 * 8)

	/* Load registers */
	ld.d	$ra, $a3, PCB_RA
	ld.d	$fp, $a3, PCB_FP
	ld.d	$tp, $a3, PCB_TP
	ld.d	$sp, $a3, PCB_SP

	jr	$ra
END(cpu_throw)

/*
 * void cpu_switch(struct thread *old, struct thread *new, struct mtx *mtx)
 *
 * a0 = old
 * a1 = new
 * a2 = mtx
 */
ENTRY(cpu_switch)
	/* Save the old context. */
	ld.d	$a3, $a0, TD_PCB

	/* Store ra, sp, fp and the callee-saved registers */
	st.d	$ra, $a3, PCB_RA
	st.d	$sp, $a3, PCB_SP
        st.d    $tp, $a3, PCB_TP
	st.d	$fp, $a3, PCB_FP

	/* s[0-8] */
	st.d	$s0, $a3, (PCB_S + 0 * 8)
	st.d	$s1, $a3, (PCB_S + 1 * 8)
	st.d	$s2, $a3, (PCB_S + 2 * 8)
	st.d	$s3, $a3, (PCB_S + 3 * 8)
	st.d	$s4, $a3, (PCB_S + 4 * 8)
	st.d	$s5, $a3, (PCB_S + 5 * 8)
	st.d	$s6, $a3, (PCB_S + 6 * 8)
	st.d	$s7, $a3, (PCB_S + 7 * 8)
	st.d	$s8, $a3, (PCB_S + 8 * 8)

	/* Save outgoing thread's live FP/LSX/LASX state before switching. */
	__fpe_state_save $a3

	/* Activate the new thread's pmap */
	move	$s0, $a0
	move	$s1, $a1
	move	$s2, $a2
	move	$a0, $a1
	bl	_C_LABEL(pmap_activate_sw)
	move	$a1, $s1

	/* Release the old thread */
	strel_mb
	st.d	$s2, $s0, TD_LOCK
#if defined(SCHED_ULE) && defined(SMP)
	/* Spin if TD_LOCK points to a blocked_lock */
	la.pcrel	$s2, _C_LABEL(blocked_lock)
1:
	ld.d	$t0, $a1, TD_LOCK
	beq	$t0, $s2, 1b
	ldacq_mb
#endif

	/* Store the new curthread */
	st.d	$a1, $r21, PC_CURTHREAD
	/* And the new pcb */
	ld.d	$a3, $a1, TD_PCB
	st.d	$a3, $r21, PC_CURPCB
	__fpe_state_load $a3

	/*
	 * Restore the saved context.
	 */

	/* s[0-8] */
	ld.d	$s0, $a3, (PCB_S + 0 * 8)
	ld.d	$s1, $a3, (PCB_S + 1 * 8)
	ld.d	$s2, $a3, (PCB_S + 2 * 8)
	ld.d	$s3, $a3, (PCB_S + 3 * 8)
	ld.d	$s4, $a3, (PCB_S + 4 * 8)
	ld.d	$s5, $a3, (PCB_S + 5 * 8)
	ld.d	$s6, $a3, (PCB_S + 6 * 8)
	ld.d	$s7, $a3, (PCB_S + 7 * 8)
	ld.d	$s8, $a3, (PCB_S + 8 * 8)

	/* Restore the registers */
	ld.d	$ra, $a3, PCB_RA
	ld.d	$fp, $a3, PCB_FP
	ld.d	$tp, $a3, PCB_TP
	ld.d	$sp, $a3, PCB_SP
	jr	$ra
END(cpu_switch)

/*
 * fork_exit(void (*callout)(void *, struct trapframe *), void *arg,
 *  struct trapframe *frame)
 */

ENTRY(fork_trampoline)

	move	$a0, $s0
	move	$a1, $s1
	move	$a2, $sp
	bl	_C_LABEL(fork_exit)

	/*
	 * Disable interrupts IMMEDIATELY after fork_exit returns, before any
	 * register restore.
	 */
	li.d	$t0, 1
	li.d	$t1, CSR_CRMD_IE
	csrxchg	$t0, $t1, LOONGARCH_CSR_CRMD

	/* Restore exception program counter */
	ld.d	$t0, $sp, TF_ERA
	csrwr	$t0, LOONGARCH_CSR_ERA

	/* Restore PRMD */
	ld.d	$t0, $sp, TF_PRMD
	csrwr	$t0, LOONGARCH_CSR_PRMD

	/* Restore the registers */
	/* t0 and t1 will be used later */
	ld.d	$t2, $sp, (TF_T + 2 * RSIZE)
	ld.d	$t3, $sp, (TF_T + 3 * RSIZE)
	ld.d	$t4, $sp, (TF_T + 4 * RSIZE)
	ld.d	$t5, $sp, (TF_T + 5 * RSIZE)
	ld.d	$t6, $sp, (TF_T + 6 * RSIZE)
	ld.d	$t7, $sp, (TF_T + 7 * RSIZE)
	ld.d	$t8, $sp, (TF_T + 8 * RSIZE)

	ld.d	$s0, $sp, (TF_S + 0 * RSIZE)
	ld.d	$s1, $sp, (TF_S + 1 * RSIZE)
	ld.d	$s2, $sp, (TF_S + 2 * RSIZE)
	ld.d	$s3, $sp, (TF_S + 3 * RSIZE)
	ld.d	$s4, $sp, (TF_S + 4 * RSIZE)
	ld.d	$s5, $sp, (TF_S + 5 * RSIZE)
	ld.d	$s6, $sp, (TF_S + 6 * RSIZE)
	ld.d	$s7, $sp, (TF_S + 7 * RSIZE)
	ld.d	$s8, $sp, (TF_S + 8 * RSIZE)

	ld.d	$a0, $sp, (TF_A + 0 * RSIZE)
	ld.d	$a1, $sp, (TF_A + 1 * RSIZE)
	ld.d	$a2, $sp, (TF_A + 2 * RSIZE)
	ld.d	$a3, $sp, (TF_A + 3 * RSIZE)
	ld.d	$a4, $sp, (TF_A + 4 * RSIZE)
	ld.d	$a5, $sp, (TF_A + 5 * RSIZE)
	ld.d	$a6, $sp, (TF_A + 6 * RSIZE)
	ld.d	$a7, $sp, (TF_A + 7 * RSIZE)

	addi.d	$t0, $sp, TF_SIZE
	/* Save kernel stack so we can use it doing a user trap */
	st.d	$t0, $r21, PC_KERNEL_SP

	/* Fixup t0, t1. */
	ld.d	$t0, $sp, (TF_T + 0 * RSIZE)
	ld.d	$t1, $sp, (TF_T + 1 * RSIZE)

	/* Load user ra */
	ld.d	$ra, $sp, TF_RA

	/* Restore user tp, fp, r21 from trapframe */
	ld.d	$tp, $sp, TF_TP
	ld.d	$fp, $sp, TF_R22
	ld.d	$r21, $sp, TF_R21

	/* Load user stack */
	ld.d	$sp, $sp, TF_SP

	ertn
END(fork_trampoline)

ENTRY(savectx)
	/* Store ra, sp tp, fp and the callee-saved registers */
	st.d	$ra, $a0, (PCB_RA)
	st.d	$sp, $a0, (PCB_SP)
	st.d	$tp, $a0, (PCB_TP)
	st.d	$fp, $a0, (PCB_FP)

	/* s[0-8] */
	st.d	$s0, $a0, (PCB_S + 0 * RSIZE)
	st.d	$s1, $a0, (PCB_S + 1 * RSIZE)
	st.d	$s2, $a0, (PCB_S + 2 * RSIZE)
	st.d	$s3, $a0, (PCB_S + 3 * RSIZE)
	st.d	$s4, $a0, (PCB_S + 4 * RSIZE)
	st.d	$s5, $a0, (PCB_S + 5 * RSIZE)
	st.d	$s6, $a0, (PCB_S + 6 * RSIZE)
	st.d	$s7, $a0, (PCB_S + 7 * RSIZE)
	st.d	$s8, $a0, (PCB_S + 8 * RSIZE)

	/* __fpe_state_save checks live CSR.EUEN before touching FP/SIMD. */
	__fpe_state_save $a0
	jr	$ra
END(savectx)
