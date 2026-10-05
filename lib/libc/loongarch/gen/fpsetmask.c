/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include <sys/cdefs.h>
#include <sys/types.h>
#include <ieeefp.h>

/*
 * fpsetmask() is a legacy interface kept for old applications, notably Perl.
 * LoongArch does support traps on floating-point exceptions: FCSR0[4:0]
 * holds the exception enables, and an enabled exception raises an FPE
 * interrupt.  This port does not wire the legacy mask to FCSR0, however;
 * the enables are left clear, so exceptions only set the sticky flags.
 * Report an empty previous mask.  New code should use fenv(3) instead,
 * e.g. feenableexcept(3).
 */
fp_except_t
fpsetmask(fp_except_t mask)
{
	return (0);
}
