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
