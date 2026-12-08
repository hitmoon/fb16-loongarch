/*-
 * Copyright (c) 2024 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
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

#include <machine/asm.h>
#include "assym.inc"

#include <machine/trap.h>
#include <machine/loongarchreg.h>

.altmacro
.macro save_registers mode

.if \mode == 0	/* We came from userspace. */

	csrrd	$t0, PERCPU_BASE_KS	/* percpu */
	/* Switch to kernel sp. */
	ld.d	$t0, $t0, PC_KERNEL_SP
	addi.d	$t0, $t0, -(TF_SIZE)

	/* Save user sp before switching to kernel sp. */
	st.d	$sp, $t0, TF_SP
	move	$sp, $t0
	/* Save untouched user t1 and r21 directly. */
	st.d	$t1, $sp, TF_R13
	st.d	$r21, $sp, TF_R21

	/* Load percpu into r21 from KS4. */
	csrrd	$r21, PERCPU_BASE_KS

.else
	move	$t0, $sp		/* already kernel sp */
	addi.d	$sp, $sp, -(TF_SIZE)
	/* Save kernel sp and untouched t1 directly. */
	st.d	$t0, $sp, TF_SP
	st.d	$t1, $sp, TF_R13

	/* Load from KS4. */
	csrrd	$r21, PERCPU_BASE_KS
	st.d	$r21, $sp, TF_R21
.endif

	/* Restore t0. */
	csrrd	$t0, EXCEPTION_KS0

	/* Push GP registers. */
	st.d	$zero, $sp, TF_R0
	st.d	$ra, $sp, TF_RA
	st.d	$tp, $sp, TF_TP
	st.d	$a0, $sp, TF_R4
	st.d	$a1, $sp, TF_R5
	st.d	$a2, $sp, TF_R6
	st.d	$a3, $sp, TF_R7
	st.d	$a4, $sp, TF_R8
	st.d	$a5, $sp, TF_R9
	st.d	$a6, $sp, TF_R10
	st.d	$a7, $sp, TF_R11

	st.d	$t0, $sp, TF_R12
	st.d	$t2, $sp, TF_R14
	st.d	$t3, $sp, TF_R15
	st.d	$t4, $sp, TF_R16
	st.d	$t5, $sp, TF_R17
	st.d	$t6, $sp, TF_R18
	st.d	$t7, $sp, TF_R19
	st.d	$t8, $sp, TF_R20
	st.d	$fp, $sp, TF_R22

	/* save static regiter */
	st.d	$s0, $sp, TF_R23
	st.d	$s1, $sp, TF_R24
	st.d	$s2, $sp, TF_R25
	st.d	$s3, $sp, TF_R26
	st.d	$s4, $sp, TF_R27
	st.d	$s5, $sp, TF_R28
	st.d	$s6, $sp, TF_R29
	st.d	$s7, $sp, TF_R30
	st.d	$s8, $sp, TF_R31

	/* Push CSR registers. */
.if \mode == 0
	csrrd	$t0, LOONGARCH_CSR_PRMD
	st.d	$t0, $sp, TF_PRMD
	csrrd	$t0, LOONGARCH_CSR_ESTAT
	st.d	$t0, $sp, TF_ESTAT
	csrrd	$t2, LOONGARCH_CSR_ERA
	bstrpick.d $t1, $t0, 21, 16
.else
	csrrd	$t0, LOONGARCH_CSR_CRMD
	st.d	$t0, $sp, TF_CRMD
	csrrd	$t0, LOONGARCH_CSR_PRMD
	st.d	$t0, $sp, TF_PRMD
	csrrd	$t0, LOONGARCH_CSR_EUEN
	st.d	$t0, $sp, TF_EUEN
	csrrd	$t0, LOONGARCH_CSR_MISC
	st.d	$t0, $sp, TF_MISC
	csrrd	$t0, LOONGARCH_CSR_ECFG
	st.d	$t0, $sp, TF_ECFG
	csrrd	$t0, LOONGARCH_CSR_ESTAT
	st.d	$t0, $sp, TF_ESTAT
	csrrd	$t0, LOONGARCH_CSR_ERA
	st.d	$t0, $sp, TF_ERA
	csrrd	$t0, LOONGARCH_CSR_BADV
	st.d	$t0, $sp, TF_BADVADDR
.endif

.endm

.macro load_registers mode
.if \mode == 1
	/*
	 * Disable interrupts for supervisor mode
	 */
	li.d	$t0, 1
	li.d	$t1, CSR_CRMD_IE
	csrxchg	$t0, $t1, LOONGARCH_CSR_CRMD
.endif

	/* Pop CSR registers: just restore PRMD and ERA. */
	ld.d    $t0, $sp, TF_PRMD
	csrwr   $t0, LOONGARCH_CSR_PRMD
	ld.d    $t0, $sp, TF_ERA
	csrwr   $t0, LOONGARCH_CSR_ERA
.if \mode == 0
	/* Save kernel sp while $t0 is still scratch. */
	addi.d	$t0, $sp, TF_SIZE
	st.d	$t0, $r21, PC_KERNEL_SP
.endif

	/* Pop GP registers. */
	ld.d    $ra, $sp, TF_RA
	ld.d    $tp, $sp, TF_TP
	ld.d    $a0, $sp, TF_R4
	ld.d    $a1, $sp, TF_R5
	ld.d    $a2, $sp, TF_R6
	ld.d    $a3, $sp, TF_R7
	ld.d    $a4, $sp, TF_R8
	ld.d    $a5, $sp, TF_R9
	ld.d    $a6, $sp, TF_R10
	ld.d    $a7, $sp, TF_R11
	ld.d    $t0, $sp, TF_R12
	ld.d    $t1, $sp, TF_R13
	ld.d    $t2, $sp, TF_R14
	ld.d    $t3, $sp, TF_R15
	ld.d    $t4, $sp, TF_R16
	ld.d    $t5, $sp, TF_R17
	ld.d    $t6, $sp, TF_R18
	ld.d    $t7, $sp, TF_R19
	ld.d    $t8, $sp, TF_R20
	ld.d    $fp, $sp, TF_R22
	ld.d    $s0, $sp, TF_R23
	ld.d    $s1, $sp, TF_R24
	ld.d    $s2, $sp, TF_R25
	ld.d    $s3, $sp, TF_R26
	ld.d    $s4, $sp, TF_R27
	ld.d    $s5, $sp, TF_R28
	ld.d    $s6, $sp, TF_R29
	ld.d    $s7, $sp, TF_R30
	ld.d    $s8, $sp, TF_R31

.if \mode == 0	/* restore userspace r21. */
	ld.d	$r21, $sp, TF_R21
	/* restore user sp */
	ld.d	$sp, $sp, TF_SP
.else
	csrrd	$r21, PERCPU_BASE_KS
	/* restore kernel sp */
	ld.d	$sp, $sp, TF_SP
.endif
.endm

	.align 12
ENTRY(cpu_exception_handler)
	/* Backup t0. */
	csrwr	$t0, EXCEPTION_KS0
#ifdef INVARIANTS
	/*
	 * Stash the raw ERA in KS2 and KS3 before any code that might
	 * trigger a nested exception (TLB refill, etc.) for crash/debugger
	 * inspection of stack/TLB corruption.
	 */
	csrrd	$t0, EXCEPTION_KS2
	csrwr	$t0, EXCEPTION_KS3

	csrrd	$t0, LOONGARCH_CSR_ERA
	csrwr	$t0, EXCEPTION_KS2
#endif

	csrrd	$t0, LOONGARCH_CSR_PRMD
	andi	$t0, $t0, CSR_PRMD_PPLV
	beqz	$t0, cpu_exception_handler_supervisor
	b	cpu_exception_handler_user
END(cpu_exception_handler)

ENTRY(cpu_exception_handler_supervisor)
	save_registers 1

	move	$a0, $sp
	bl	_C_LABEL(do_trap_supervisor)

	load_registers 1
	ertn
END(cpu_exception_handler_supervisor)

ENTRY(cpu_exception_handler_user)
	save_registers 0
	li.d	$t0, EXCCODE_SYS
	bne	$t1, $t0, 3f

	/* Syscall fast path: advance ERA past syscall insn, skip BADV. */
	addi.d	$t2, $t2, 4
	st.d	$t2, $sp, TF_ERA
	move	$a0, $sp
	bl	_C_LABEL(do_syscall_user)
	b	1f

3:
	st.d	$t2, $sp, TF_ERA
	beqz	$t1, 4f			/* EXCCODE_RSV (interrupt): skip BADV */
	csrrd	$t0, LOONGARCH_CSR_BADV
	st.d	$t0, $sp, TF_BADVADDR
4:
	move	$a0, $sp
	bl	_C_LABEL(do_trap_user)

	/*
	 * Check for pending ASTs (signals, etc.) before returning to
	 * user.  do_trap_user may have queued signals via
	 * call_trapsignal() which must be delivered via ast() before
	 * resuming user execution.
	 *
	 * Sp still points to the trapframe after the C call (callee-
	 * saved per the calling convention), so use it directly as
	 * ARM64 does.
	 */
1:
	/*
	 * Disable interrupts
	 */
	li.d	$t0, 1
	li.d	$t1, CSR_CRMD_IE
	csrxchg	$t0, $t1, LOONGARCH_CSR_CRMD

	ld.d	$t0, $r21, PC_CURTHREAD
	ld.w	$t0, $t0, TD_AST
	beqz	$t0, 2f			/* no ASTs pending */

	/*
	 * Enable interrupts
	 */
	li.d	$t0, CSR_CRMD_IE
	li.d	$t1, CSR_CRMD_IE
	csrxchg	$t0, $t1, LOONGARCH_CSR_CRMD

	move	$a0, $sp
	bl	_C_LABEL(ast)
	b	1b			/* re-check for new ASTs */
2:
	load_registers 0
	ertn
END(cpu_exception_handler_user)
