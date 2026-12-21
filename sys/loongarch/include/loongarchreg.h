/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2024-2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 * LoongArch CSR and register definitions.
 */

#ifndef	_MACHINE_LOONGARCH_H_
#define	_MACHINE_LOONGARCH_H_

#define	INSN_SIZE		4

#define	GRLEN				64
#define	GRLEN_BYTES			(GRLEN / 8)

#ifdef __ASSEMBLER__
#define _U(x)	(x)
#define _UL(x)	(x)
#else
#define	_U(x)	(x##U)
#define	_UL(x)	(x##UL)
#endif

/* PRID (CPUCFG 0x0) */
#define	LA_PRID_VENDOR_SHIFT	16
#define	LA_PRID_VENDOR_MASK	_U(0xff)
#define	LA_PRID_VENDOR_LOONGSON	_U(0x14)
#define	LA_PRID_SERIES_SHIFT	12
#define	LA_PRID_SERIES_MASK	_U(0xf)
#define	LA_PRID_SERIES_LA132	_U(0x8)
#define	LA_PRID_SERIES_LA264	_U(0xa)
#define	LA_PRID_SERIES_LA364	_U(0xb)
#define	LA_PRID_SERIES_LA464	_U(0xc)
#define	LA_PRID_SERIES_LA664	_U(0xd)
#define	LA_PRID_MODEL_SHIFT	4
#define	LA_PRID_MODEL_MASK	_U(0xff)
#define	LA_PRID_REV_MASK	_U(0xf)

#define	LA_PRID_VENDOR(id) \
	(((id) >> LA_PRID_VENDOR_SHIFT) & LA_PRID_VENDOR_MASK)
#define	LA_PRID_SERIES(id) \
	(((id) >> LA_PRID_SERIES_SHIFT) & LA_PRID_SERIES_MASK)
#define	LA_PRID_MODEL(id) \
	(((id) >> LA_PRID_MODEL_SHIFT) & LA_PRID_MODEL_MASK)
#define	LA_PRID_REV(id) \
	((id) & LA_PRID_REV_MASK)

/* CPUCFG registers */
#define	LA_CPUCFG_PRID		_U(0x0)
#define	LA_CPUCFG_ARCH		_U(0x1)
#define	LA_CPUCFG_EXT1		_U(0x2)
#define	LA_CPUCFG_EXT2		_U(0x3)
#define	LA_CPUCFG_FREQ		_U(0x4)
#define	LA_CPUCFG_FREQ_SCALE	_U(0x5)
#define	LA_CPUCFG_PMU		_U(0x6)
#define	LA_CPUCFG_CACHE_INFO	_U(0x10)
#define	LA_CPUCFG_CACHE_L1I	_U(0x11)
#define	LA_CPUCFG_CACHE_L1D	_U(0x12)
#define	LA_CPUCFG_CACHE_L2	_U(0x13)
#define	LA_CPUCFG_CACHE_L3	_U(0x14)

#define	LA_CPUCFG1_ISA_MASK	_U(0x3)
#define	LA_ISA_LA32R		_U(0)
#define	LA_ISA_LA32		_U(1)
#define	LA_ISA_LA64		_U(2)
#define	LA_CPUCFG1_PGMMU	(_U(1) << 2)
#define	LA_CPUCFG1_IOCSR	(_U(1) << 3)
#define	LA_CPUCFG1_PALEN_SHIFT	4
#define	LA_CPUCFG1_PALEN_MASK	_U(0xff)
#define	LA_CPUCFG1_VALEN_SHIFT	12
#define	LA_CPUCFG1_VALEN_MASK	_U(0xff)
#define	LA_CPUCFG1_UAL		(_U(1) << 20)
#define	LA_CPUCFG1_RI		(_U(1) << 21)
#define	LA_CPUCFG1_EP		(_U(1) << 22)
#define	LA_CPUCFG1_RPLV		(_U(1) << 23)
#define	LA_CPUCFG1_HUGEPG	(_U(1) << 24)
#define	LA_CPUCFG1_CRC32	(_U(1) << 25)
#define	LA_CPUCFG1_MSGINT	(_U(1) << 26)

#define	LA_CPUCFG2_FP		(_U(1) << 0)
#define	LA_CPUCFG2_FP_SP	(_U(1) << 1)
#define	LA_CPUCFG2_FP_DP	(_U(1) << 2)
#define	LA_CPUCFG2_FP_VER_SHIFT	3
#define	LA_CPUCFG2_FP_VER_MASK	_U(0x7)
#define	LA_CPUCFG2_LSX		(_U(1) << 6)
#define	LA_CPUCFG2_LASX		(_U(1) << 7)
#define	LA_CPUCFG2_COMPLEX	(_U(1) << 8)
#define	LA_CPUCFG2_CRYPTO	(_U(1) << 9)
#define	LA_CPUCFG2_LVZ		(_U(1) << 10)
#define	LA_CPUCFG2_LVZ_VER_SHIFT	11
#define	LA_CPUCFG2_LVZ_VER_MASK	_U(0x7)
#define	LA_CPUCFG2_LLFTP	(_U(1) << 14)
#define	LA_CPUCFG2_LLFTP_VER_SHIFT	15
#define	LA_CPUCFG2_LLFTP_VER_MASK	_U(0x7)
#define	LA_CPUCFG2_LBT_X86	(_U(1) << 18)
#define	LA_CPUCFG2_LBT_ARM	(_U(1) << 19)
#define	LA_CPUCFG2_LBT_MIPS	(_U(1) << 20)
#define	LA_CPUCFG2_LSPW		(_U(1) << 21)
#define	LA_CPUCFG2_LAM		(_U(1) << 22)
#define	LA_CPUCFG2_HPTW		(_U(1) << 24)
#define	LA_CPUCFG2_FRECIPE	(_U(1) << 25)
#define	LA_CPUCFG2_DIV32	(_U(1) << 26)
#define	LA_CPUCFG2_LAM_BH	(_U(1) << 27)
#define	LA_CPUCFG2_LAMCAS	(_U(1) << 28)
#define	LA_CPUCFG2_LLACQ_SCREL	(_U(1) << 29)
#define	LA_CPUCFG2_SCQ		(_U(1) << 30)

#define	LA_CPUCFG3_CCDMA	(_U(1) << 0)
#define	LA_CPUCFG3_SFB		(_U(1) << 1)
#define	LA_CPUCFG3_UCACC	(_U(1) << 2)
#define	LA_CPUCFG3_LLEXC	(_U(1) << 3)
#define	LA_CPUCFG3_SCDLY	(_U(1) << 4)
#define	LA_CPUCFG3_LLDBAR	(_U(1) << 5)
#define	LA_CPUCFG3_ITLBHMC	(_U(1) << 6)
#define	LA_CPUCFG3_ICHMC	(_U(1) << 7)
#define	LA_CPUCFG3_SPW_LVL_SHIFT	8
#define	LA_CPUCFG3_SPW_LVL_MASK	_U(0x7)
#define	LA_CPUCFG3_SPW_HP_HF	(_U(1) << 11)
#define	LA_CPUCFG3_RVA		(_U(1) << 12)
#define	LA_CPUCFG3_RVAMAX_SHIFT	13
#define	LA_CPUCFG3_RVAMAX_MASK	_U(0xf)
#define	LA_CPUCFG3_LD_SEQ_SA	(_U(1) << 23)

#define	LA_CPUCFG6_PMP		(_U(1) << 0)
#define	LA_CPUCFG6_PMVER_SHIFT	1
#define	LA_CPUCFG6_PMVER_MASK	_U(0x7)
#define	LA_CPUCFG6_PMNUM_SHIFT	4
#define	LA_CPUCFG6_PMNUM_MASK	_U(0xf)
#define	LA_CPUCFG6_PMBITS_SHIFT	8
#define	LA_CPUCFG6_PMBITS_MASK	_U(0x3f)
#define	LA_CPUCFG6_UPM		(_U(1) << 14)

#define	LA_CPUCFG16_L1_IU_PRESENT	(_U(1) << 0)
#define	LA_CPUCFG16_L1_IU_UNIFY		(_U(1) << 1)
#define	LA_CPUCFG16_L1_D_PRESENT	(_U(1) << 2)
#define	LA_CPUCFG16_L2_IU_PRESENT	(_U(1) << 3)
#define	LA_CPUCFG16_L2_IU_UNIFY		(_U(1) << 4)
#define	LA_CPUCFG16_L2_IU_PRIV		(_U(1) << 5)
#define	LA_CPUCFG16_L2_IU_INCL		(_U(1) << 6)
#define	LA_CPUCFG16_L2_D_PRESENT	(_U(1) << 7)
#define	LA_CPUCFG16_L2_D_PRIV		(_U(1) << 8)
#define	LA_CPUCFG16_L2_D_INCL		(_U(1) << 9)
#define	LA_CPUCFG16_L3_IU_PRESENT	(_U(1) << 10)
#define	LA_CPUCFG16_L3_IU_UNIFY		(_U(1) << 11)
#define	LA_CPUCFG16_L3_IU_PRIV		(_U(1) << 12)
#define	LA_CPUCFG16_L3_IU_INCL		(_U(1) << 13)
#define	LA_CPUCFG16_L3_D_PRESENT	(_U(1) << 14)
#define	LA_CPUCFG16_L3_D_PRIV		(_U(1) << 15)
#define	LA_CPUCFG16_L3_D_INCL		(_U(1) << 16)

#define	LA_CACHE_WAYS_MASK	_U(0xffff)
#define	LA_CACHE_SETS_SHIFT	16
#define	LA_CACHE_SETS_MASK	_U(0xff)
#define	LA_CACHE_LINE_SHIFT	24
#define	LA_CACHE_LINE_MASK	_U(0x7f)

/* CSR registers */
#define	LA_CSR_CRMD		0x0
#define	LA_CSR_CRMD_PLV_SHIFT	0
#define	LA_CSR_CRMD_PLV_MASK	_UL(0x3)
#define	LA_CSR_CRMD_IE_SHIFT	2
#define	LA_CSR_CRMD_IE		(_UL(1) << LA_CSR_CRMD_IE_SHIFT)
#define	LA_CSR_CRMD_WE_SHIFT	9
#define	LA_CSR_CRMD_WE		(_UL(1) << LA_CSR_CRMD_WE_SHIFT)

#define	LA_PLV_USER			3

#define	LA_CSR_PRMD		0x1
#define	LA_CSR_PRMD_PPLV_SHIFT	0
#define	LA_CSR_PRMD_PPLV_MASK	_UL(0x3)
#define	LA_CSR_PRMD_PIE_SHIFT	2
#define	LA_CSR_PRMD_PIE		(_UL(1) << LA_CSR_PRMD_PIE_SHIFT)
#define	LA_CSR_PRMD_PWE_SHIFT	3
#define	LA_CSR_PRMD_PWE		(_UL(1) << LA_CSR_PRMD_PWE_SHIFT)

#define	LA_CSR_EUEN		0x2
#define	LA_CSR_EUEN_FPE_SHIFT	0
#define	LA_CSR_EUEN_FPE		(_UL(1) << LA_CSR_EUEN_FPE_SHIFT)
#define	LA_CSR_EUEN_SXE_SHIFT	1
#define	LA_CSR_EUEN_SXE		(_UL(1) << LA_CSR_EUEN_SXE_SHIFT)
#define	LA_CSR_EUEN_ASXE_SHIFT	2
#define	LA_CSR_EUEN_ASXE		(_UL(1) << LA_CSR_EUEN_ASXE_SHIFT)

#define	LA_CSR_MISC		0x3

#define	LA_CSR_ECFG		0x4
#define	LA_CSR_ECFG_LIE_MASK	_UL(0x3fff)

#define	LA_CSR_ESTAT		0x5
#define	LA_CSR_ESTAT_IS_MASK	_UL(0x3fff)
#define	LA_CSR_ESTAT_ECODE_SHIFT	16
#define	LA_CSR_ESTAT_ECODE_MASK	(_UL(0x3f) << LA_CSR_ESTAT_ECODE_SHIFT)
#define	LA_CSR_ESTAT_ESUBCODE_SHIFT	22
#define	LA_CSR_ESTAT_ESUBCODE_MASK	(_UL(0x1ff) << LA_CSR_ESTAT_ESUBCODE_SHIFT)

#define	LA_CSR_ERA			0x6
#define	LA_CSR_BADV		0x7
#define	LA_CSR_BADI		0x8
#define	LA_CSR_EENTRY		0xc

#define	LA_CSR_TLBIDX		0x10
#define	LA_CSR_TLBIDX_PS_SHIFT	24
#define	LA_CSR_TLBIDX_PS		(_UL(0x3f) << LA_CSR_TLBIDX_PS_SHIFT)
#define	LA_CSR_TLBIDX_NE_SHIFT	31
#define	LA_CSR_TLBIDX_NE		(_UL(1) << LA_CSR_TLBIDX_NE_SHIFT)

#define	LA_CSR_TLBEHI		0x11
#define	LA_CSR_TLBELO0		0x12
#define	LA_CSR_TLBELO1		0x13

#define	LA_CSR_ASID		0x18
#define	LA_CSR_ASID_ASID_SHIFT	0
#define	LA_CSR_ASID_ASID		(_UL(0x3ff) << LA_CSR_ASID_ASID_SHIFT)
#define	LA_CSR_ASID_BITS_SHIFT	16
#define	LA_CSR_ASID_BITS		(_UL(0xff) << LA_CSR_ASID_BITS_SHIFT)

#define	LA_CSR_PGDL		0x19
#define	LA_CSR_PGDH		0x1a
#define	LA_CSR_PGD			0x1b

#define	LA_CSR_PWCL		0x1c
#define	LA_CSR_PWCH		0x1d
#define	LA_CSR_PWCH_HPTW_SHIFT	24
#define	LA_CSR_PWCH_HPTW		(_UL(1) << LA_CSR_PWCH_HPTW_SHIFT)

#define	LA_CSR_STLBPS 			0x1e

#define	LA_CSR_CPUID			0x20

#define	LA_CSR_PRCFG1			0x21
#define	LA_CSR_PRCFG1_SAVENUM_MASK		_UL(0xf)

#define	LA_CSR_PRCFG3			0x23
#define	LA_CSR_PRCFG3_TLBTYPE_SHIFT	0
#define	LA_CSR_PRCFG3_TLBTYPE		(_UL(0xf) << LA_CSR_PRCFG3_TLBTYPE_SHIFT)
#define	LA_CSR_PRCFG3_MTLBSIZE_SHIFT 	4
#define	LA_CSR_PRCFG3_MTLBSIZE		(_UL(0xff) << LA_CSR_PRCFG3_MTLBSIZE_SHIFT)
#define	LA_CSR_PRCFG3_STLBWAYS_SHIFT 	12
#define	LA_CSR_PRCFG3_STLBWAYS		(_UL(0xff) << LA_CSR_PRCFG3_STLBWAYS_SHIFT)
#define	LA_CSR_PRCFG3_STLBSETS_SHIFT	20
#define	LA_CSR_PRCFG3_STLBSETS		(_UL(0x3f) << LA_CSR_PRCFG3_STLBSETS_SHIFT)

#define	LA_CSR_SAVE0	0x30
#define	LA_CSR_SAVE1	0x31
#define	LA_CSR_SAVE2	0x32
#define	LA_CSR_SAVE3	0x33
#define	LA_CSR_SAVE4	0x34
#define	LA_CSR_SAVE5	0x35

/* Exception allocated Save0, Save1, Save2, and Save3 statically */
#define	EXP_SAVE0		LA_CSR_SAVE0
#define	EXP_SAVE1		LA_CSR_SAVE1
#define	EXP_SAVE2		LA_CSR_SAVE2
#define	EXP_SAVE3		LA_CSR_SAVE3
#define	EXP_KSAVE_MASK		(_UL(1) << 0 | _UL(1) << 1 | _UL(1) << 2 | _UL(1) << 3)

/* Percpu-data base allocated Save4 statically */
#define	PERCPU_BASE_KSAVE		LA_CSR_SAVE4
#define	PERCPU_BASE_KSAVE_MASK		(_UL(1) << 4)

#define	LA_CSR_TMID		0x40

#define	LA_CSR_TCFG		0x41
#define	LA_CSR_TCFG_EN		_UL(1)
#define	LA_CSR_TCFG_PERIOD_SHIFT	1
#define	LA_CSR_TCFG_PERIOD		(_UL(1) << LA_CSR_TCFG_PERIOD_SHIFT)
#define	LA_CSR_TCFG_VAL_SHIFT	2
#define	LA_CSR_TCFG_VAL		(_UL(0x3fffffffffff) << LA_CSR_TCFG_VAL_SHIFT)

#define	LA_CSR_TINTCLR		0x44

#define	LA_CSR_IMPCTL1		0x80
#define	LA_CSR_STFILL_SHIFT	8
#define	LA_CSR_STFILL		(_UL(1) << LA_CSR_STFILL_SHIFT)

#define	LA_CSR_TLBRENTRY	0x88
#define	LA_CSR_TLBRBADV		0x89
#define	LA_CSR_TLBRERA		0x8a
#define	LA_CSR_TLBRSAVE		0x8b
#define	LA_CSR_TLBRELO0		0x8c
#define	LA_CSR_TLBRELO1		0x8d
#define	LA_CSR_TLBREHI		0x8e
#define	LA_CSR_TLBRPRMD		0x8f

#define	LA_CSR_DMWIN0		0x180
#define	LA_DMW_PABITS		48

#define	LA_CSR_DMW0_PLV0		(_UL(1) << 0)
#define	LA_CSR_DMW0_VSEG		_UL(0x8000)
#define	LA_CSR_DMW0_BASE		(LA_CSR_DMW0_VSEG << LA_DMW_PABITS)
#define	LA_CSR_DMW0_INIT		(LA_CSR_DMW0_BASE | LA_CSR_DMW0_PLV0)

#define	LA_CSR_MWPC	0x300
#define	LA_CSR_MWPS	0x301

#define	LA_CSR_DB0ADDR	0x310
#define	LA_CSR_DB0MASK	0x311
#define	LA_CSR_DB0CTRL	0x312
#define	LA_CSR_DB0ASID	0x313

#define	LA_CSR_DB1ADDR	0x318
#define	LA_CSR_DB1MASK	0x319
#define	LA_CSR_DB1CTRL	0x31a
#define	LA_CSR_DB1ASID	0x31b

#define	LA_CSR_DB2ADDR	0x320
#define	LA_CSR_DB2MASK	0x321
#define	LA_CSR_DB2CTRL	0x322
#define	LA_CSR_DB2ASID	0x323

#define	LA_CSR_DB3ADDR	0x328
#define	LA_CSR_DB3MASK	0x329
#define	LA_CSR_DB3CTRL	0x32a
#define	LA_CSR_DB3ASID	0x32b

#define	LA_CSR_DB4ADDR	0x330
#define	LA_CSR_DB4MASK	0x331
#define	LA_CSR_DB4CTRL	0x332
#define	LA_CSR_DB4ASID	0x333

#define	LA_CSR_DB5ADDR	0x338
#define	LA_CSR_DB5MASK	0x339
#define	LA_CSR_DB5CTRL	0x33a
#define	LA_CSR_DB5ASID	0x33b

#define	LA_CSR_DB6ADDR	0x340
#define	LA_CSR_DB6MASK	0x341
#define	LA_CSR_DB6CTRL	0x342
#define	LA_CSR_DB6ASID	0x343

#define	LA_CSR_DB7ADDR	0x348
#define	LA_CSR_DB7MASK	0x349
#define	LA_CSR_DB7CTRL	0x34a
#define	LA_CSR_DB7ASID	0x34b

/*
 * Data watchpoint control (DBnCTRL) bit layout.  A slot is armed by setting a
 * PLV-enable bit (selects which privilege levels trigger); cleared by writing
 * DBnCTRL = 0.  Size 0=8B,1=4B,2=2B,3=1B.
 */
#define	LA_CSR_DBC_LOADEN		(_UL(1) << 8)	/* trigger on loads */
#define	LA_CSR_DBC_STOREEN		(_UL(1) << 9)	/* trigger on stores */
#define	LA_CSR_DBC_SIZE_SHIFT	10
#define	LA_CSR_DBC_SIZE_MASK	(_UL(3) << LA_CSR_DBC_SIZE_SHIFT)
#define	LA_CSR_DBC_LEN_8		(_UL(0) << LA_CSR_DBC_SIZE_SHIFT)
#define	LA_CSR_DBC_LEN_4		(_UL(1) << LA_CSR_DBC_SIZE_SHIFT)
#define	LA_CSR_DBC_LEN_2		(_UL(2) << LA_CSR_DBC_SIZE_SHIFT)
#define	LA_CSR_DBC_LEN_1		(_UL(3) << LA_CSR_DBC_SIZE_SHIFT)
#define	LA_CSR_DBC_PLV0		(_UL(1) << 1)
#define	LA_CSR_DBC_PLV3		(_UL(1) << 4)
/* MWPC low bits = number of data watchpoint slots. */
#define	LA_CSR_MWPC_SLOTS		_UL(0x3f)

#define	LA_CSR_FWPC	0x380
#define	LA_CSR_FWPS	0x381

#define	LA_CSR_IB0ADDR	0x390
#define	LA_CSR_IB0MASK	0x391
#define	LA_CSR_IB0CTRL	0x392
#define	LA_CSR_IB0ASID	0x393

#define	LA_CSR_IB1ADDR	0x398
#define	LA_CSR_IB1MASK	0x399
#define	LA_CSR_IB1CTRL	0x39a
#define	LA_CSR_IB1ASID	0x39b

#define	LA_CSR_IB2ADDR	0x3a0
#define	LA_CSR_IB2MASK	0x3a1
#define	LA_CSR_IB2CTRL	0x3a2
#define	LA_CSR_IB2ASID	0x3a3

#define	LA_CSR_IB3ADDR	0x3a8
#define	LA_CSR_IB3MASK	0x3a9
#define	LA_CSR_IB3CTRL	0x3aa
#define	LA_CSR_IB3ASID	0x3ab

#define	LA_CSR_IB4ADDR	0x3b0
#define	LA_CSR_IB4MASK	0x3b1
#define	LA_CSR_IB4CTRL	0x3b2
#define	LA_CSR_IB4ASID	0x3b3

#define	LA_CSR_IB5ADDR	0x3b8
#define	LA_CSR_IB5MASK	0x3b9
#define	LA_CSR_IB5CTRL	0x3ba
#define	LA_CSR_IB5ASID	0x3bb

#define	LA_CSR_IB6ADDR	0x3c0
#define	LA_CSR_IB6MASK	0x3c1
#define	LA_CSR_IB6CTRL	0x3c2
#define	LA_CSR_IB6ASID	0x3c3

#define	LA_CSR_IB7ADDR	0x3c8
#define	LA_CSR_IB7MASK	0x3c9
#define	LA_CSR_IB7CTRL	0x3ca
#define	LA_CSR_IB7ASID	0x3cb

#define	LA_CSR_FWPS_SKIP_SHIFT	16
#define	LA_CSR_FWPS_SKIP		(_UL(1) << LA_CSR_FWPS_SKIP_SHIFT)

#define	LA_ECFG_LIE(hwirq)		(_UL(1) << hwirq)

#define	LA_IOCSR_FEATURES 		0x8
#define	LA_IOCSRF_TEMP		(_UL(1) << 0)
#define	LA_IOCSRF_NODECNT		(_UL(1) << 1)
#define	LA_IOCSRF_EXTIOI		(_UL(1) << 3)
#define	LA_IOCSRF_CSRIPI		(_UL(1) << 4)
#define	LA_IOCSRF_FREQCSR		(_UL(1) << 5)
#define	LA_IOCSRF_FREQSCALE	(_UL(1) << 6)
#define	LA_IOCSRF_DVFSV1		(_UL(1) << 7)
#define	LA_IOCSRF_EIODECODE	(_UL(1) << 9)
#define	LA_IOCSRF_FLATMODE		(_UL(1) << 10)
#define	LA_IOCSRF_VM		(_UL(1) << 11)

#define LA_IOCSR_VENDOR     0x10
#define LA_IOCSR_CPUNAME    0x20

#define	LA_IOCSR_NODECNT		0x408
#define	LA_IOCSR_MISC_FUNC 	0x420
#define	LA_IOCSR_MISC_FUNC_SOFT_INT 	(_UL(1) << 10)
#define	LA_IOCSR_MISC_FUNC_EXT_IOI_EN 	(_UL(1) << 48)

#define	LA_IOCSR_CPUTEMP	0x428
#define	LA_IOCSR_SMCMBX	0x51c

#define	LA_IOCSR_IPI_STATUS	0x1000
#define	LA_IOCSR_IPI_EN		0x1004
#define	LA_IOCSR_IPI_CLEAR 	0x100c

#define	LA_IOCSR_IPI_SEND			0x1040
#define	LA_IOCSR_IPI_SEND_CPU_SHIFT 	16
#define	LA_IOCSR_IPI_SEND_BLOCKING		(_U(1) << 31)

#define	LA_IOCSR_MBUF_SEND 		0x1048
#define	LA_IOCSR_MBUF_SEND_BLOCKING 	(_UL(1) << 31)
#define	LA_IOCSR_MBUF_SEND_BOX_SHIFT 	2
#define	LA_IOCSR_MBUF_SEND_BOX_LO(box)	(box << 1)
#define	LA_IOCSR_MBUF_SEND_BOX_HI(box)	((box << 1) + 1)
#define	LA_IOCSR_MBUF_SEND_CPU_SHIFT 	16
#define	LA_IOCSR_MBUF_SEND_BUF_SHIFT 	32
#define	LA_IOCSR_MBUF_SEND_H32_MASK	_UL(0xFFFFFFFF00000000)

#define	LA_IOCSR_EXTIOI_NODEMAP_BASE 	0x14a0
#define	LA_IOCSR_EXTIOI_IPMAP_BASE 	0x14c0
#define	LA_IOCSR_EXTIOI_EN_BASE 		0x1600
#define	LA_IOCSR_EXTIOI_BOUNCE_BASE 	0x1680
#define	LA_IOCSR_EXTIOI_ISR_BASE 		0x1800
#define	LA_IOCSR_EXTIOI_ROUTE_BASE 	0x1c00

/* Virtual EIOINTC (QEMU/KVM v-eiointc) IOCSR extension registers */
#define	LA_IOCSR_EXTIOI_VIRT_BASE	0x40000000U
#define	LA_IOCSR_EXTIOI_VIRT_FEATURES	(LA_IOCSR_EXTIOI_VIRT_BASE + 0x0)
#define	LA_EXTIOI_HAS_VIRT_EXTENSION	(_U(1) << 0)
#define	LA_EXTIOI_HAS_ENABLE_OPTION	(_U(1) << 1)
#define	LA_EXTIOI_HAS_INT_ENCODE	(_U(1) << 2)
#define	LA_EXTIOI_HAS_CPU_ENCODE	(_U(1) << 3)
#define	LA_IOCSR_EXTIOI_VIRT_CONFIG	(LA_IOCSR_EXTIOI_VIRT_BASE + 0x4)
#define	LA_EXTIOI_ENABLE		(_U(1) << 1)
#define	LA_EXTIOI_ENABLE_INT_ENCODE	(_U(1) << 2)
#define	LA_EXTIOI_ENABLE_CPU_ENCODE	(_U(1) << 3)

/* ESTAT Ecode */
#define	ECODE_INT		0
#define	ECODE_PIL		1
#define	ECODE_PIS		2
#define	ECODE_PIF		3
#define	ECODE_PME		4
#define	ECODE_PNR		5
#define	ECODE_PNX		6
#define	ECODE_PPI		7
#define	ECODE_ADE		8
#define	ECODE_ALE		9
#define	ECODE_BCE		10
#define	ECODE_SYS		11
#define	ECODE_BRK		12
#define	ECODE_INE		13
#define	ECODE_IPE		14
#define	ECODE_FPD		15
#define	ECODE_SXD		16
#define	ECODE_ASXD		17
#define	ECODE_FPE		18
#define	ESUBCODE_FPE		0
#define	ESUBCODE_VFPE		1
#define	ECODE_WPE		19
#define	ECODE_BTD		20
#define	ECODE_BTE		21
#define	ECODE_GSPR		22
#define	ECODE_HVC		23
#define	ECODE_GCSE		24

#define	LA_FPU_CSR_ALL_X		_UL(0x1f000000)
#define	LA_FPU_CSR_INV_X		_UL(0x10000000)
#define	LA_FPU_CSR_DIV_X		_UL(0x08000000)
#define	LA_FPU_CSR_OVF_X		_UL(0x04000000)
#define	LA_FPU_CSR_UDF_X		_UL(0x02000000)
#define	LA_FPU_CSR_INE_X		_UL(0x01000000)
#define	LA_FPU_CSR_ALL_E		_UL(0x0000001f)

#ifdef _KERNEL

/* CSR operations */
#define	la_csrrd(reg) \
({ u_long val;        \
  __asm __volatile("csrrd %0, " #reg : "=r" (val)); \
  val;                \
})

#define	la_csrwr(val, reg) \
({                    \
	uint64_t __temp = val; \
  __asm __volatile( \
  "csrwr %0, " #reg : "+r" (__temp) \
	:: "memory" \
	); \
})

#define	la_csr_read32(reg)		la_csrrd(reg)
#define	la_csr_read64(reg)		la_csrrd(reg)
#define	la_csr_write32(val, reg)	la_csrwr(val, reg)
#define	la_csr_write64(val, reg)	la_csrwr(val, reg)

/* IOCSR operations */

#define	la_iocsrrd_w(reg) \
({ uint32_t val;        \
  __asm __volatile(			\
      "iocsrrd.w %0, %1" \
     : "=r"(val) \
     : "r"(reg)); \
  val; \
})

#define	la_iocsrrd_d(reg) \
({ uint64_t val;        \
  __asm __volatile(			\
      "iocsrrd.d %0, %1" \
     : "=r"(val)	\
     : "r" (reg)); \
  val; \
})

#define	la_iocsrwr_w(val, reg) \
({                  \
  __asm __volatile(	\
      "iocsrwr.w %0, %1\n" \
     :: "r"(val), "r"(reg)); \
})

#define	la_iocsrwr_d(val, reg) \
({                  \
  __asm __volatile(	\
      "iocsrwr.d %0, %1\n" \
     :: "r" (val), "r"(reg)); \
})

#define	la_iocsr_read32(reg)	la_iocsrrd_w(reg)
#define	la_iocsr_read64(reg)	la_iocsrrd_d(reg)
#define	la_iocsr_write32(val, reg)	la_iocsrwr_w(val, reg)
#define	la_iocsr_write64(val, reg)	la_iocsrwr_d(val, reg)

#endif /* _KERNEL */


#endif /* !_MACHINE_LOONGARCH_H_ */
