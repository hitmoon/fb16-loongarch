/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include <machine/asm.h>

/*
 * void *memset(void *dst, int c, size_t len)
 */
ENTRY(memset)
	beqz		$a2, .Lmemset_ret
	move		$a3, $a0

	/* Broadcast low 8 bits of c across $t0; skip shifts for bzero. */
	bstrpick.d	$t0, $a1, 7, 0
	beqz		$t0, 1f
	slli.d		$t1, $t0, 8
	or		$t0, $t0, $t1
	slli.d		$t1, $t0, 16
	or		$t0, $t0, $t1
	slli.d		$t1, $t0, 32
	or		$t0, $t0, $t1
1:
	li.d		$t2, 16
	bltu		$a2, $t2, .Lmemset_lt16

	add.d		$t1, $a3, $a2		/* dstend */
	li.d		$t2, 64
	bltu		$t2, $a2, .Lmemset_gt64

	/* 16 <= len <= 64 */
	st.d		$t0, $a3, 0
	st.d		$t0, $a3, 8
	st.d		$t0, $t1, -16
	st.d		$t0, $t1, -8
	li.d		$t2, 32
	bgeu		$t2, $a2, .Lmemset_ret
	st.d		$t0, $a3, 16
	st.d		$t0, $a3, 24
	st.d		$t0, $t1, -32
	st.d		$t0, $t1, -24
	jr		$ra

.Lmemset_gt64:
	/* Store initial unaligned 16 bytes, then align $a3 up to 16 bytes. */
	st.d		$t0, $a3, 0
	st.d		$t0, $a3, 8
	addi.d		$a3, $a3, 16
	bstrins.d	$a3, $zero, 3, 0
	addi.d		$t3, $t1, -64
	bgeu		$a3, $t3, .Lmemset_tail64

.Lmemset_loop64:
	st.d		$t0, $a3, 0
	st.d		$t0, $a3, 8
	st.d		$t0, $a3, 16
	st.d		$t0, $a3, 24
	st.d		$t0, $a3, 32
	st.d		$t0, $a3, 40
	st.d		$t0, $a3, 48
	st.d		$t0, $a3, 56
	addi.d		$a3, $a3, 64
	bltu		$a3, $t3, .Lmemset_loop64

.Lmemset_tail64:
	st.d		$t0, $t1, -64
	st.d		$t0, $t1, -56
	st.d		$t0, $t1, -48
	st.d		$t0, $t1, -40
	st.d		$t0, $t1, -32
	st.d		$t0, $t1, -24
	st.d		$t0, $t1, -16
	st.d		$t0, $t1, -8
	jr		$ra

.Lmemset_lt16:
	li.d		$t2, 8
	bltu		$a2, $t2, 2f
	add.d		$t1, $a3, $a2
	st.d		$t0, $a3, 0
	st.d		$t0, $t1, -8
	jr		$ra
2:
	andi		$t2, $a2, 4
	beqz		$t2, 3f
	add.d		$t1, $a3, $a2
	st.w		$t0, $a3, 0
	st.w		$t0, $t1, -4
	jr		$ra
3:
	andi		$t2, $a2, 2
	beqz		$t2, 4f
	add.d		$t1, $a3, $a2
	st.h		$t0, $a3, 0
	st.h		$t0, $t1, -2
	jr		$ra
4:
	st.b		$t0, $a3, 0
.Lmemset_ret:
	jr		$ra
END(memset)
