/*-
 * Copyright (c) 2015-2016 Ruslan Bukin <br@bsdpad.com>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef	_MACHINE_REG_H_
#define	_MACHINE_REG_H_

#include <sys/_types.h>

/*
 * 32 general-purpose registers in ABI order, followed by the exception
 * return address (era) and the status CSR (prmd), matching the convention
 * of the other architectures.
 * prmd is exported by fill_regs() but ignored by set_regs().
 */
struct reg {
	__uint64_t	r0;
	__uint64_t	ra;
	__uint64_t	tp;
	__uint64_t	sp;
	__uint64_t	a[8];
	__uint64_t	t[9];
	__uint64_t	r21;
	__uint64_t	fp;
	__uint64_t	s[9];
	__uint64_t	era;		/* PC (exception return address) */
	__uint64_t	prmd;		/* status; read-only via set_regs */
};

struct fpreg {
	/* Matches the LLVM/LLDB FPR set: fpr[32], fcc (8 bits), fcsr. */
	__uint64_t	fpr[32];	/* floating point registers */
	__uint64_t	fcc;		/* 8 FP condition codes */
	__uint32_t	fcsr;		/* FP control/status register */
};

/*
 * LSX (128-bit) and LASX (256-bit) SIMD register sets, exposed via
 * PT_GETREGSET / PT_SETREGSET and core-dump notes (NT_LOONGARCH_LSX /
 * NT_LOONGARCH_LASX).  Legacy PT_GETFPREGS / struct fpreg are unchanged.
 */
struct lsxreg {
	__uint64_t	xr_regs[32 * 2];	/* 32 x 128-bit LSX registers */
};
struct lasxreg {
	__uint64_t	xr_regs[32 * 4];	/* 32 x 256-bit LASX
						 * registers */
};

/*
 * Hardware debug registers (ptrace PT_GETDBREGS / PT_SETDBREGS).
 *
 * Exposes the LoongArch data-watchpoint slots (DB0..DB7).  db_ctrl holds the
 * DBnCTRL bit layout (CSR_DBC_*): a non-zero value arms the slot, 0 leaves it
 * unused.  The ASID is managed internally from the target pmap and is not part
 * of the ABI.
 */
#define	LA_WATCH_SLOTS	8

struct dbreg {
	__uint8_t	db_revision;		/* layout revision */
	__uint8_t	db_nslots;		/* usable watchpoint slots */
	__uint8_t	db_pad[6];
	struct {
		__uint64_t	db_addr;	/* watched VA */
		__uint32_t	db_ctrl;	/* DBnCTRL bits (0 = unused) */
		__uint32_t	db_pad;
	} db_slots[LA_WATCH_SLOTS];
};

#endif /* !_MACHINE_REG_H_ */
