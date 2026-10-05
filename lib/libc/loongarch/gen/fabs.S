/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include <machine/asm.h>
ENTRY(fabs)
	fabs.d	$fa0, $fa0
	ret
END(fabs)
