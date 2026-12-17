/*-
 * Copyright (c) 2015-2018 Ruslan Bukin <br@bsdpad.com>
 * Copyright (c) 2024 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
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
 * HOWEVER CAUSED ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <machine/asm.h>
/*
 * func_ptr_type
 * _rtld(Elf_Addr *sp, func_ptr_type *exit_proc, Obj_Entry **objp)
 */

ENTRY(.rtld_start)
	.cfi_undefined 1	/* Do not attempt to unwind any further. */
	move	$s0, $a0		/* Put ps_strings in a callee-saved register */
	move	$s1, $sp		/* And the stack pointer */

	addi.d	$sp, $sp, -16		/* Make room for obj_main & exit proc */

	move	$a1, $sp		/* exit_proc */
	addi.d	$a2, $a1, 8		/* obj_main */
	la.local $ra, _rtld
	jirl	$ra, $ra, 0		/* Call the loader */
	move	$t0, $a0		/* Backup the entry point */

	ld.d	$a2, $sp, 0		/* Load cleanup */
	ld.d	$a1, $sp, 8		/* Load obj_main */
	move	$a0, $s0		/* Restore ps_strings */
	move	$sp, $s1		/* Restore the stack pointer */
	jr	$t0			/* Jump to the entry point */
END(.rtld_start)

/*
 * t0 = obj pointer
 * t1 = reloc offset
 */
ENTRY(_rtld_bind_start)
	/*
	 * Save the arguments and ra.
	 * We require 17 dwords, but the stack must be aligned to 16-bytes.
	 */
	addi.d	$sp, $sp, -(8 * 18)
	st.d	$a0, $sp, (8 * 0)
	st.d	$a1, $sp, (8 * 1)
	st.d	$a2, $sp, (8 * 2)
	st.d	$a3, $sp, (8 * 3)
	st.d	$a4, $sp, (8 * 4)
	st.d	$a5, $sp, (8 * 5)
	st.d	$a6, $sp, (8 * 6)
	st.d	$a7, $sp, (8 * 7)
	st.d	$ra, $sp, (8 * 8)

#if defined(__loongarch_double_float)
	/* Save any floating-point arguments */
	fst.d	$fa0, $sp, (8 * 9)
	fst.d	$fa1, $sp, (8 * 10)
	fst.d	$fa2, $sp, (8 * 11)
	fst.d	$fa3, $sp, (8 * 12)
	fst.d	$fa4, $sp, (8 * 13)
	fst.d	$fa5, $sp, (8 * 14)
	fst.d	$fa6, $sp, (8 * 15)
	fst.d	$fa7, $sp, (8 * 16)
#elif defined(__loongarch_single_float)
	fst.s	$fa0, $sp, (8 * 9)
	fst.s	$fa1, $sp, (8 * 10)
	fst.s	$fa2, $sp, (8 * 11)
	fst.s	$fa3, $sp, (8 * 12)
	fst.s	$fa4, $sp, (8 * 13)
	fst.s	$fa5, $sp, (8 * 14)
	fst.s	$fa6, $sp, (8 * 15)
	fst.s	$fa7, $sp, (8 * 16)
#endif

	/* Reloc offset is 3x of the .got.plt offset */
	slli.d	$a1, $t1, 1		/* Mult items by 2 */
	add.d	$a1, $a1, $t1		/* Plus item */

	/* Load obj */
	move	$a0, $t0

	/* Call into rtld */
	la.local $ra, _rtld_bind
	jirl	$ra, $ra, 0

	/* Backup the address to branch to */
	move	$t0, $a0

	/* Restore the arguments and ra */
	ld.d	$a0, $sp, (8 * 0)
	ld.d	$a1, $sp, (8 * 1)
	ld.d	$a2, $sp, (8 * 2)
	ld.d	$a3, $sp, (8 * 3)
	ld.d	$a4, $sp, (8 * 4)
	ld.d	$a5, $sp, (8 * 5)
	ld.d	$a6, $sp, (8 * 6)
	ld.d	$a7, $sp, (8 * 7)
	ld.d	$ra, $sp, (8 * 8)

#if defined(__loongarch_double_float)
	/* Restore floating-point arguments */
	fld.d	$fa0, $sp, (8 * 9)
	fld.d	$fa1, $sp, (8 * 10)
	fld.d	$fa2, $sp, (8 * 11)
	fld.d	$fa3, $sp, (8 * 12)
	fld.d	$fa4, $sp, (8 * 13)
	fld.d	$fa5, $sp, (8 * 14)
	fld.d	$fa6, $sp, (8 * 15)
	fld.d	$fa7, $sp, (8 * 16)
#elif defined(__loongarch_single_float)
	fld.s	$fa0, $sp, (8 * 9)
	fld.s	$fa1, $sp, (8 * 10)
	fld.s	$fa2, $sp, (8 * 11)
	fld.s	$fa3, $sp, (8 * 12)
	fld.s	$fa4, $sp, (8 * 13)
	fld.s	$fa5, $sp, (8 * 14)
	fld.s	$fa6, $sp, (8 * 15)
	fld.s	$fa7, $sp, (8 * 16)
#endif

	addi.d	$sp, $sp, (8 * 18)

	/* Call into the correct function */
	jr	$t0
END(_rtld_bind_start)

/*
 * uint64_t _rtld_tlsdesc_static(struct tlsdesc_entry *desc)
 * Return the precomputed offset from $tp stored in desc->arg.
 */
ENTRY(_rtld_tlsdesc_static)
	ld.d	$a0, $a0, 8
	jr	$ra
END(_rtld_tlsdesc_static)

/*
 * uint64_t _rtld_tlsdesc_undef(struct tlsdesc_entry *desc)
 * For a weak undefined TLS symbol return desc->arg - $tp, so the caller's
 * trailing add of $tp yields desc->arg.
 */
ENTRY(_rtld_tlsdesc_undef)
	ld.d	$a0, $a0, 8
	sub.d	$a0, $a0, $tp
	jr	$ra
END(_rtld_tlsdesc_undef)

/*
 * uint64_t _rtld_tlsdesc_dynamic(struct tlsdesc_entry *desc)
 *
 * LoongArch TLSDESC ABI requires preserving all registers except $a0 and $ra.
 * Fast path checks dtv->dtv_gen == tls_data->dtv_gen and a non-NULL DTV slot;
 * slow path saves the remaining caller-saved GPRs and FPRs and calls
 * tls_get_addr_common(tcb, tls_index, tls_offs).
 */
ENTRY(_rtld_tlsdesc_dynamic)
	/* Save fast-path scratch registers (16-byte aligned frame). */
	addi.d	$sp, $sp, -32
	.cfi_adjust_cfa_offset	32
	st.d	$a1, $sp, 0
	st.d	$t0, $sp, 8
	st.d	$t1, $sp, 16
	st.d	$t2, $sp, 24
	.cfi_rel_offset	$a1, 0
	.cfi_rel_offset	$t0, 8
	.cfi_rel_offset	$t1, 16
	.cfi_rel_offset	$t2, 24

	ld.d	$a1, $a0, 8		/* tls_data = desc->data */
	ld.d	$t0, $tp, -16		/* dtv = tcb->tcb_dtv ($tp - TLS_TCB_SIZE) */
	ld.d	$t1, $t0, 0		/* dtv->dtv_gen */
	ld.d	$t2, $a1, 0		/* tls_data->dtv_gen */
	bne	$t1, $t2, 1f

	ld.w	$t1, $a1, 8		/* tls_data->tls_index */
	addi.d	$t1, $t1, 1		/* skip dtv_gen & dtv_size */
	slli.d	$t1, $t1, 3
	ldx.d	$t2, $t0, $t1		/* dtv->dtv_slots[index - 1].dtvs_tls */
	beqz	$t2, 1f

	ld.d	$t1, $a1, 16		/* tls_data->tls_offs */
	add.d	$a0, $t2, $t1
	sub.d	$a0, $a0, $tp

	ld.d	$a1, $sp, 0
	ld.d	$t0, $sp, 8
	ld.d	$t1, $sp, 16
	ld.d	$t2, $sp, 24
	addi.d	$sp, $sp, 32
	.cfi_adjust_cfa_offset	-32
	jr	$ra

	/* Slow path: preserve all remaining caller-saved GPRs and FPRs. */
1:
	addi.d	$sp, $sp, -(19 * 16)
	.cfi_adjust_cfa_offset	(19 * 16)
	st.d	$ra, $sp, (8 * 0)
	st.d	$fp, $sp, (8 * 1)
	st.d	$a2, $sp, (8 * 2)
	st.d	$a3, $sp, (8 * 3)
	st.d	$a4, $sp, (8 * 4)
	st.d	$a5, $sp, (8 * 5)
	st.d	$a6, $sp, (8 * 6)
	st.d	$a7, $sp, (8 * 7)
	st.d	$t3, $sp, (8 * 8)
	st.d	$t4, $sp, (8 * 9)
	st.d	$t5, $sp, (8 * 10)
	st.d	$t6, $sp, (8 * 11)
	st.d	$t7, $sp, (8 * 12)
	st.d	$t8, $sp, (8 * 13)
	.cfi_rel_offset	$ra, 0
	.cfi_rel_offset	$fp, 8
	.cfi_rel_offset	$a2, 16
	.cfi_rel_offset	$a3, 24
	.cfi_rel_offset	$a4, 32
	.cfi_rel_offset	$a5, 40
	.cfi_rel_offset	$a6, 48
	.cfi_rel_offset	$a7, 56
	.cfi_rel_offset	$t3, 64
	.cfi_rel_offset	$t4, 72
	.cfi_rel_offset	$t5, 80
	.cfi_rel_offset	$t6, 88
	.cfi_rel_offset	$t7, 96
	.cfi_rel_offset	$t8, 104

#if defined(__loongarch_double_float)
	fst.d	$f0,  $sp, (8 * 14)
	fst.d	$f1,  $sp, (8 * 15)
	fst.d	$f2,  $sp, (8 * 16)
	fst.d	$f3,  $sp, (8 * 17)
	fst.d	$f4,  $sp, (8 * 18)
	fst.d	$f5,  $sp, (8 * 19)
	fst.d	$f6,  $sp, (8 * 20)
	fst.d	$f7,  $sp, (8 * 21)
	fst.d	$f8,  $sp, (8 * 22)
	fst.d	$f9,  $sp, (8 * 23)
	fst.d	$f10, $sp, (8 * 24)
	fst.d	$f11, $sp, (8 * 25)
	fst.d	$f12, $sp, (8 * 26)
	fst.d	$f13, $sp, (8 * 27)
	fst.d	$f14, $sp, (8 * 28)
	fst.d	$f15, $sp, (8 * 29)
	fst.d	$f16, $sp, (8 * 30)
	fst.d	$f17, $sp, (8 * 31)
	fst.d	$f18, $sp, (8 * 32)
	fst.d	$f19, $sp, (8 * 33)
	fst.d	$f20, $sp, (8 * 34)
	fst.d	$f21, $sp, (8 * 35)
	fst.d	$f22, $sp, (8 * 36)
	fst.d	$f23, $sp, (8 * 37)
#elif defined(__loongarch_single_float)
	fst.s	$f0,  $sp, (8 * 14)
	fst.s	$f1,  $sp, (8 * 15)
	fst.s	$f2,  $sp, (8 * 16)
	fst.s	$f3,  $sp, (8 * 17)
	fst.s	$f4,  $sp, (8 * 18)
	fst.s	$f5,  $sp, (8 * 19)
	fst.s	$f6,  $sp, (8 * 20)
	fst.s	$f7,  $sp, (8 * 21)
	fst.s	$f8,  $sp, (8 * 22)
	fst.s	$f9,  $sp, (8 * 23)
	fst.s	$f10, $sp, (8 * 24)
	fst.s	$f11, $sp, (8 * 25)
	fst.s	$f12, $sp, (8 * 26)
	fst.s	$f13, $sp, (8 * 27)
	fst.s	$f14, $sp, (8 * 28)
	fst.s	$f15, $sp, (8 * 29)
	fst.s	$f16, $sp, (8 * 30)
	fst.s	$f17, $sp, (8 * 31)
	fst.s	$f18, $sp, (8 * 32)
	fst.s	$f19, $sp, (8 * 33)
	fst.s	$f20, $sp, (8 * 34)
	fst.s	$f21, $sp, (8 * 35)
	fst.s	$f22, $sp, (8 * 36)
	fst.s	$f23, $sp, (8 * 37)
#endif

	addi.d	$a0, $tp, -16		/* tcb = $tp - TLS_TCB_SIZE */
	ld.d	$a2, $a1, 16		/* tls_data->tls_offs (TLS_DTV_OFFSET == 0) */
	ld.w	$a1, $a1, 8		/* tls_data->tls_index */
	la.local $ra, tls_get_addr_common
	jirl	$ra, $ra, 0
	sub.d	$a0, $a0, $tp

#if defined(__loongarch_double_float)
	fld.d	$f0,  $sp, (8 * 14)
	fld.d	$f1,  $sp, (8 * 15)
	fld.d	$f2,  $sp, (8 * 16)
	fld.d	$f3,  $sp, (8 * 17)
	fld.d	$f4,  $sp, (8 * 18)
	fld.d	$f5,  $sp, (8 * 19)
	fld.d	$f6,  $sp, (8 * 20)
	fld.d	$f7,  $sp, (8 * 21)
	fld.d	$f8,  $sp, (8 * 22)
	fld.d	$f9,  $sp, (8 * 23)
	fld.d	$f10, $sp, (8 * 24)
	fld.d	$f11, $sp, (8 * 25)
	fld.d	$f12, $sp, (8 * 26)
	fld.d	$f13, $sp, (8 * 27)
	fld.d	$f14, $sp, (8 * 28)
	fld.d	$f15, $sp, (8 * 29)
	fld.d	$f16, $sp, (8 * 30)
	fld.d	$f17, $sp, (8 * 31)
	fld.d	$f18, $sp, (8 * 32)
	fld.d	$f19, $sp, (8 * 33)
	fld.d	$f20, $sp, (8 * 34)
	fld.d	$f21, $sp, (8 * 35)
	fld.d	$f22, $sp, (8 * 36)
	fld.d	$f23, $sp, (8 * 37)
#elif defined(__loongarch_single_float)
	fld.s	$f0,  $sp, (8 * 14)
	fld.s	$f1,  $sp, (8 * 15)
	fld.s	$f2,  $sp, (8 * 16)
	fld.s	$f3,  $sp, (8 * 17)
	fld.s	$f4,  $sp, (8 * 18)
	fld.s	$f5,  $sp, (8 * 19)
	fld.s	$f6,  $sp, (8 * 20)
	fld.s	$f7,  $sp, (8 * 21)
	fld.s	$f8,  $sp, (8 * 22)
	fld.s	$f9,  $sp, (8 * 23)
	fld.s	$f10, $sp, (8 * 24)
	fld.s	$f11, $sp, (8 * 25)
	fld.s	$f12, $sp, (8 * 26)
	fld.s	$f13, $sp, (8 * 27)
	fld.s	$f14, $sp, (8 * 28)
	fld.s	$f15, $sp, (8 * 29)
	fld.s	$f16, $sp, (8 * 30)
	fld.s	$f17, $sp, (8 * 31)
	fld.s	$f18, $sp, (8 * 32)
	fld.s	$f19, $sp, (8 * 33)
	fld.s	$f20, $sp, (8 * 34)
	fld.s	$f21, $sp, (8 * 35)
	fld.s	$f22, $sp, (8 * 36)
	fld.s	$f23, $sp, (8 * 37)
#endif

	ld.d	$ra, $sp, (8 * 0)
	ld.d	$fp, $sp, (8 * 1)
	ld.d	$a2, $sp, (8 * 2)
	ld.d	$a3, $sp, (8 * 3)
	ld.d	$a4, $sp, (8 * 4)
	ld.d	$a5, $sp, (8 * 5)
	ld.d	$a6, $sp, (8 * 6)
	ld.d	$a7, $sp, (8 * 7)
	ld.d	$t3, $sp, (8 * 8)
	ld.d	$t4, $sp, (8 * 9)
	ld.d	$t5, $sp, (8 * 10)
	ld.d	$t6, $sp, (8 * 11)
	ld.d	$t7, $sp, (8 * 12)
	ld.d	$t8, $sp, (8 * 13)
	addi.d	$sp, $sp, (19 * 16)
	.cfi_adjust_cfa_offset	-(19 * 16)
	.cfi_restore	$ra
	.cfi_restore	$fp

	ld.d	$a1, $sp, 0
	ld.d	$t0, $sp, 8
	ld.d	$t1, $sp, 16
	ld.d	$t2, $sp, 24
	addi.d	$sp, $sp, 32
	.cfi_adjust_cfa_offset	-32
	jr	$ra
END(_rtld_tlsdesc_dynamic)
