/*-
 * Copyright (c) 2015-2018 Ruslan Bukin <br@bsdpad.com>
 * Copyright (c) 2019 Mitchell Horne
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

#include <machine/asm.h>
#include <machine/loongarchreg.h>
#include <sys/errno.h>

#include "assym.inc"

/*
 * Fault handler for the copy{in,out} functions below.
 */
ENTRY(copyio_fault)
	SET_FAULT_HANDLER($zero, $a1) /* Clear the handler */
	EXIT_USER_ACCESS($a1)
copyio_fault_nopcb:
	li.d	$a0, EFAULT
	jirl 	$zero, $ra, 0
END(copyio_fault)

/*
 * copycommon - common copy routine
 *
 * a0 - Source address
 * a1 - Destination address
 * a2 - Size of copy
 */
	.macro copycommon
	la.pcrel	$a6, _C_LABEL(copyio_fault)	/* Get the handler address */
	SET_FAULT_HANDLER($a6, $a7)	/* Set the handler */
	ENTER_USER_ACCESS($a7)

	/* Bulk 64-byte (cacheline) unrolled copy. */
	li.d	$t8, 64
	bltu	$a2, $t8, 2f
1:
	ld.d	$t0, $a0, 0
	ld.d	$t1, $a0, 8
	ld.d	$t2, $a0, 16
	ld.d	$t3, $a0, 24
	ld.d	$t4, $a0, 32
	ld.d	$t5, $a0, 40
	ld.d	$t6, $a0, 48
	ld.d	$t7, $a0, 56
	addi.d	$a0, $a0, 64
	st.d	$t0, $a1, 0
	st.d	$t1, $a1, 8
	st.d	$t2, $a1, 16
	st.d	$t3, $a1, 24
	st.d	$t4, $a1, 32
	st.d	$t5, $a1, 40
	st.d	$t6, $a1, 48
	st.d	$t7, $a1, 56
	addi.d	$a1, $a1, 64
	addi.d	$a2, $a2, -64
	bgeu	$a2, $t8, 1b

	/* Remaining 8-byte doublewords. */
2:
	li.d	$t8, 8
	bltu	$a2, $t8, 4f
3:
	ld.d	$t0, $a0, 0
	addi.d	$a0, $a0, 8
	st.d	$t0, $a1, 0
	addi.d	$a1, $a1, 8
	addi.d	$a2, $a2, -8
	bgeu	$a2, $t8, 3b

	/* Remaining 0..7 bytes via 4/2/1-byte tail. */
4:
	beqz	$a2, 7f
	andi	$t0, $a2, 4
	beqz	$t0, 5f
	ld.w	$t1, $a0, 0
	st.w	$t1, $a1, 0
	addi.d	$a0, $a0, 4
	addi.d	$a1, $a1, 4
5:
	andi	$t0, $a2, 2
	beqz	$t0, 6f
	ld.h	$t1, $a0, 0
	st.h	$t1, $a1, 0
	addi.d	$a0, $a0, 2
	addi.d	$a1, $a1, 2
6:
	andi	$t0, $a2, 1
	beqz	$t0, 7f
	ld.b	$t1, $a0, 0
	st.b	$t1, $a1, 0
7:
	EXIT_USER_ACCESS($a7)
	SET_FAULT_HANDLER($zero, $a7)	/* Clear the handler */
	.endm

/*
 * Copies from a kernel to user address
 *
 * int copyout(const void *kaddr, void *udaddr, size_t len)
 */
ENTRY(copyout)
	beqz	$a2, copyout_end	/* If len == 0 then skip loop */
	add.d	$a3, $a1, $a2
	bltu	$a3, $a1, copyio_fault_nopcb
	li.d	$a4, VM_MAXUSER_ADDRESS
	bgeu	$a3, $a4, copyio_fault_nopcb

	copycommon

copyout_end:
	li.d	$a0, 0		/* return 0 */
	jirl	$zero, $ra, 0
END(copyout)

/*
 * Copies from a user to kernel address
 *
 * int copyin(const void *uaddr, void *kaddr, size_t len)
 */
ENTRY(copyin)
	beqz	$a2, copyin_end	/* If len == 0 then skip loop */
	add.d	$a3, $a0, $a2
	bltu	$a3, $a0, copyio_fault_nopcb
	li.d	$a4, VM_MAXUSER_ADDRESS
	bgeu	$a3, $a4, copyio_fault_nopcb

	copycommon

copyin_end:
	li.d	$a0, 0		/* return 0 */
	jirl	$zero, $ra, 0
END(copyin)

/*
 * Copies a string from a user to kernel address
 *
 * int copyinstr(const void *udaddr, void *kaddr, size_t len, size_t *done)
 */
ENTRY(copyinstr)
	move	$a5, $zero	/* count = 0 */
	beqz	$a2, 3f		/* If len == 0 then skip loop */

	la.pcrel	$a6, _C_LABEL(copyio_fault) /* Get the handler address */
	SET_FAULT_HANDLER($a6, $a7) /* Set the handler */
	ENTER_USER_ACCESS($a7)

	li.d	$t0, VM_MAXUSER_ADDRESS
1:	bgeu	$a0, $t0, copyio_fault
	ld.b	$a4, $a0, 0	/* Load from uaddr */
	addi.d	$a0, $a0, 1
	st.b	$a4, $a1, 0	/* Store in kaddr */
	addi.d	$a1, $a1, 1
	beqz	$a4, 2f
	addi.d	$a2, $a2, -1	/* len-- */
	addi.d	$a5, $a5, 1	/* count++ */
	bnez	$a2, 1b

2:	EXIT_USER_ACCESS($a7)
	SET_FAULT_HANDLER($zero, $a7) /* Clear the handler */

3:	beqz	$a3, 4f		/* Check if done != NULL */
	addi.d	$a5, $a5, 1	/* count++ */
	st.d	$a5, $a3, 0	/* done = count */

4:	move	$a0, $zero	/* return 0 */
	beqz	$a4, 5f
	li.d	$a0, ENAMETOOLONG
5:
	jirl	$zero, $ra, 0
END(copyinstr)
