/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include "assym.inc"

#include <machine/asm.h>

/*
 * Leaf vector register save/restore routines invoked from swtch.S.
 * Compiled independently with -mlsx -mlasx so the rest of the kernel
 * contains zero vector instructions.
 *
 * Input:
 *  $t3 = struct pcb *
 *  $t4 = return address
 */
ENTRY(la_lsx_save_pcb)
	.irp i, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	vst	$vr\i, $t3, (PCB_VREGS + \i * 32)
	.endr
	jr	$t4
END(la_lsx_save_pcb)

ENTRY(la_lsx_load_pcb)
	.irp i, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	vld	$vr\i, $t3, (PCB_VREGS + \i * 32)
	.endr
	jr	$t4
END(la_lsx_load_pcb)

ENTRY(la_lasx_save_pcb)
	.irp i, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	xvst	$xr\i, $t3, (PCB_VREGS + \i * 32)
	.endr
	jr	$t4
END(la_lasx_save_pcb)

ENTRY(la_lasx_load_pcb)
	.irp i, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	xvld	$xr\i, $t3, (PCB_VREGS + \i * 32)
	.endr
	jr	$t4
END(la_lasx_load_pcb)
