/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include <machine/asm.h>
#include <machine/setjmp.h>

ENTRY(sigsetjmp)
	beqz	$a1, 1f
	b	_C_LABEL(setjmp)
1:
	b	_C_LABEL(_setjmp)
END(sigsetjmp)

ENTRY(siglongjmp)
	/* Load the _setjmp magic */
	la.pcrel	$a2, .Lmagic
	ld.d	$a2, $a2, 0
	ld.d	$a3, $a0, 0

	/* Check the magic */
	beq	$a2, $a3, 1f
	b	_C_LABEL(longjmp)
1:
	b	_C_LABEL(_longjmp)

	.align	3
.Lmagic:
	.quad	_JB_MAGIC__SETJMP
END(siglongjmp)
