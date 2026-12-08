/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include <machine/asm.h>

/*
 * void *memmove(void *dst, const void *src, size_t len)
 * void *memcpy(void *dst, const void *src, size_t len)
 *
 * Overlap-safe for all sizes using unaligned doubleword loads/stores.
 * Preserves original $a0 as the return value.
 */
ENTRY(memmove)
	move		$a3, $a0
	li.d		$t8, 64
	bgeu		$t8, $a2, .Lcopy_le64

	/*
	 * len > 64: copy backward only if dst is strictly inside (src, src+len).
	 * Forward loop loads 64 bytes before storing, so dst < src is always safe.
	 */
	sub.d		$t0, $a0, $a1
	beqz		$t0, .Lcopy_ret
	bltu		$t0, $a2, .Lcopy_backward

.Lcopy_forward:
	ld.d		$t0, $a1, 0
	ld.d		$t1, $a1, 8
	ld.d		$t2, $a1, 16
	ld.d		$t3, $a1, 24
	ld.d		$t4, $a1, 32
	ld.d		$t5, $a1, 40
	ld.d		$t6, $a1, 48
	ld.d		$t7, $a1, 56
	addi.d		$a1, $a1, 64
	st.d		$t0, $a3, 0
	st.d		$t1, $a3, 8
	st.d		$t2, $a3, 16
	st.d		$t3, $a3, 24
	st.d		$t4, $a3, 32
	st.d		$t5, $a3, 40
	st.d		$t6, $a3, 48
	st.d		$t7, $a3, 56
	addi.d		$a3, $a3, 64
	addi.d		$a2, $a2, -64
	bgeu		$a2, $t8, .Lcopy_forward
	b		.Lcopy_le64

.Lcopy_backward:
	add.d		$a4, $a1, $a2		/* srcend */
	add.d		$a5, $a3, $a2		/* dstend */
.Lcopy_backward_loop:
	addi.d		$a4, $a4, -64
	addi.d		$a5, $a5, -64
	ld.d		$t0, $a4, 0
	ld.d		$t1, $a4, 8
	ld.d		$t2, $a4, 16
	ld.d		$t3, $a4, 24
	ld.d		$t4, $a4, 32
	ld.d		$t5, $a4, 40
	ld.d		$t6, $a4, 48
	ld.d		$t7, $a4, 56
	st.d		$t0, $a5, 0
	st.d		$t1, $a5, 8
	st.d		$t2, $a5, 16
	st.d		$t3, $a5, 24
	st.d		$t4, $a5, 32
	st.d		$t5, $a5, 40
	st.d		$t6, $a5, 48
	st.d		$t7, $a5, 56
	addi.d		$a2, $a2, -64
	bgeu		$a2, $t8, .Lcopy_backward_loop

/*
 * 0..64 byte tail / small copy: all loads precede all stores so overlapping
 * source and destination buffers are handled without aliasing hazards.
 */
.Lcopy_le64:
	beqz		$a2, .Lcopy_ret
	add.d		$a4, $a1, $a2		/* srcend */
	add.d		$a5, $a3, $a2		/* dstend */

	li.d		$t8, 32
	bltu		$t8, $a2, .Lcopy_33_64

	li.d		$t8, 16
	bltu		$a2, $t8, .Lcopy_lt16
	ld.d		$t0, $a1, 0
	ld.d		$t1, $a1, 8
	ld.d		$t2, $a4, -16
	ld.d		$t3, $a4, -8
	st.d		$t0, $a3, 0
	st.d		$t1, $a3, 8
	st.d		$t2, $a5, -16
	st.d		$t3, $a5, -8
	jr		$ra

.Lcopy_33_64:
	ld.d		$t0, $a1, 0
	ld.d		$t1, $a1, 8
	ld.d		$t2, $a1, 16
	ld.d		$t3, $a1, 24
	ld.d		$t4, $a4, -32
	ld.d		$t5, $a4, -24
	ld.d		$t6, $a4, -16
	ld.d		$t7, $a4, -8
	st.d		$t0, $a3, 0
	st.d		$t1, $a3, 8
	st.d		$t2, $a3, 16
	st.d		$t3, $a3, 24
	st.d		$t4, $a5, -32
	st.d		$t5, $a5, -24
	st.d		$t6, $a5, -16
	st.d		$t7, $a5, -8
	jr		$ra

.Lcopy_lt16:
	li.d		$t8, 8
	bltu		$a2, $t8, .Lcopy_lt8
	ld.d		$t0, $a1, 0
	ld.d		$t1, $a4, -8
	st.d		$t0, $a3, 0
	st.d		$t1, $a5, -8
	jr		$ra

.Lcopy_lt8:
	andi		$t8, $a2, 4
	beqz		$t8, .Lcopy_lt4
	ld.w		$t0, $a1, 0
	ld.w		$t1, $a4, -4
	st.w		$t0, $a3, 0
	st.w		$t1, $a5, -4
	jr		$ra

.Lcopy_lt4:
	andi		$t8, $a2, 2
	beqz		$t8, .Lcopy_1
	ld.h		$t0, $a1, 0
	ld.h		$t1, $a4, -2
	st.h		$t0, $a3, 0
	st.h		$t1, $a5, -2
	jr		$ra

.Lcopy_1:
	ld.b		$t0, $a1, 0
	st.b		$t0, $a3, 0
.Lcopy_ret:
	jr		$ra
END(memmove)

	.globl	memcpy
	.set	memcpy, memmove
