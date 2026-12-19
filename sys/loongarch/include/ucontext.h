/*-
 * Copyright (c) 2015 Ruslan Bukin <br@bsdpad.com>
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

#ifndef	_MACHINE_UCONTEXT_H_
#define	_MACHINE_UCONTEXT_H_

/*
 * 32 general-purpose registers in ABI order, followed by the exception
 * return address (era) and the status CSR (prmd), matching struct reg and
 * the convention of the other architectures.
 */
struct gpregs {
	__register_t r0;
	__register_t ra;
	__register_t tp;
	__register_t sp;
	__register_t gp_a[8];
	__register_t gp_t[9];
	__register_t r21;
	__register_t fp;
	__register_t gp_s[9];

	__register_t	gp_era;		/* PC (exception return address) */
	__register_t	gp_prmd;	/* status */
};

struct fpregs {
	__uint64_t	fp_regs[32];
	__uint64_t	fp_fcsr;
	__uint64_t	fcc;
	int		fp_flags;
	int		pad;
};

/*
 * Optional SIMD extension block embedded in mcontext.  When mcontext flags
 * _MC_FP_SIMD, mc_simd contains valid vector state.
 */
#define	LOONGARCH_SIMD_MAGIC_LSX	0x53580001	/* "SX\1"  */
#define	LOONGARCH_SIMD_MAGIC_LASX	0x41535801	/* "ASX\1" */
struct loongarch_simd_ctx {
	__uint32_t	d_magic;	/* LSX or LASX magic */
	__uint32_t	d_size;		/* sizeof(this struct) */
	__uint32_t	d_pad[2];	/* align payload to 16 bytes */
	__uint8_t	d_regs[32][32];	/* 32 vector regs: low 16 bytes
					 * valid for LSX, full 32 for LASX */
};

struct __mcontext {
	struct gpregs	mc_gpregs;
	struct fpregs	mc_fpregs;
	int		mc_flags;
#define	_MC_FP_VALID 0x1 /* Set when mc_fpregs has valid data */
#define	_MC_FP_SIMD 0x2 /* Set when mc_simd has valid SIMD data */
#define	_MC_SINGLE_STEP 0x4 /* Single-step active across signal */
	int		mc_pad;
	__uint64_t	mc_spare[8];	/* Space for expansion */
	struct loongarch_simd_ctx mc_simd; /* SIMD vector state */
};

typedef struct __mcontext mcontext_t;

#endif	/* !_MACHINE_UCONTEXT_H_ */
