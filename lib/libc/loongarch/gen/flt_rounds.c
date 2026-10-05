/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include <sys/cdefs.h>
#include <sys/types.h>

#include <fenv.h>
#include <float.h>

int
__flt_rounds(void)
{
	uint64_t mode;

	__asm __volatile("movfcsr2gr %0, $fcsr0" : "=r" (mode));

	switch (mode & _ROUND_MASK) {
	case FE_TOWARDZERO:
		return (0);
	case FE_TONEAREST:
		return (1);
	case FE_UPWARD:
		return (2);
	case FE_DOWNWARD:
		return (3);
	}

	return (-1);
}
