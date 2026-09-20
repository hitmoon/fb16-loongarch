/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include <machine/asm.h>
ENTRY(_start)
	.cfi_undefined 1	/* Do not attempt to unwind any further. */
	move		$a3, $a2    	# cleanup
	addi.d		$a1, $a0, 8	# argv
	ld.d		$a0, $a0, 0	# argc
	slli.d		$t0, $a0, 3	# argv + argc * 8 => argv end
	add.d		$a2, $a1, $t0	# env is after argv
	addi.d		$a2, $a2, 8	# argv is null terminated

        /* Adjust $sp for 16-aligned */
        bstrins.d       $sp, $zero, 3, 0
	/* __start(argc, argv, env, cleanup) */
	bl		__start

END(_start)
	.section .note.GNU-stack,"",%progbits

