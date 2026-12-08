/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include <machine/asm.h>

/*
 * int memcmp(const void *s1, const void *s2, size_t n)
 */
ENTRY(memcmp)
	beqz		$a2, .Lmemcmp_equal
	li.d		$t8, 8
	bltu		$a2, $t8, .Lmemcmp_byte_loop

.Lmemcmp_loop8:
	ld.d		$t0, $a0, 0
	ld.d		$t1, $a1, 0
	bne		$t0, $t1, .Lmemcmp_diff_word
	addi.d		$a0, $a0, 8
	addi.d		$a1, $a1, 8
	addi.d		$a2, $a2, -8
	bgeu		$a2, $t8, .Lmemcmp_loop8
	beqz		$a2, .Lmemcmp_equal

.Lmemcmp_byte_loop:
	ld.bu		$t0, $a0, 0
	ld.bu		$t1, $a1, 0
	bne		$t0, $t1, .Lmemcmp_diff_byte
	addi.d		$a0, $a0, 1
	addi.d		$a1, $a1, 1
	addi.d		$a2, $a2, -1
	bnez		$a2, .Lmemcmp_byte_loop

.Lmemcmp_equal:
	move		$a0, $zero
	jr		$ra

.Lmemcmp_diff_word:
	xor		$t2, $t0, $t1
	ctz.d		$t3, $t2
	andi		$t3, $t3, 0x38
	srl.d		$t0, $t0, $t3
	srl.d		$t1, $t1, $t3
	andi		$t0, $t0, 0xff
	andi		$t1, $t1, 0xff
.Lmemcmp_diff_byte:
	sub.w		$a0, $t0, $t1
	jr		$ra
END(memcmp)
