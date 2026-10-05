/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include <machine/asm.h>
ENTRY(_ctx_start)
	jirl	$ra, $s0, 0	/* Call func from makecontext (linked) */
	move	$a0, $s1	/* Load ucp saved in makecontext */
	bl	_C_LABEL(ctx_done)
	bl	_C_LABEL(abort)
END(_ctx_start)
