/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2024-2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#ifndef	_MACHINE_CPU_H_
#define	_MACHINE_CPU_H_

#include <machine/atomic.h>
#include <machine/cpufunc.h>
#include <machine/frame.h>
#include <machine/loongarchreg.h>
#include <machine/param.h>

#define	TRAPF_PC(tfp)		((tfp)->tf_era)
#define	TRAPF_USERMODE(tfp) \
	(((tfp)->tf_prmd & LA_CSR_PRMD_PPLV_MASK) == LA_PLV_USER)

#define	cpu_getstack(td)	((td)->td_frame->tf_sp)
#define	cpu_setstack(td, sp)	((td)->td_frame->tf_sp = (sp))
#define	cpu_spinwait()		__asm__ __volatile__("" ::: "memory")
#define	cpu_lock_delay()	DELAY(1)

#define	LA_FEAT_PGMMU		(1ULL << 0)
#define	LA_FEAT_IOCSR		(1ULL << 1)
#define	LA_FEAT_UAL		(1ULL << 2)
#define	LA_FEAT_RI		(1ULL << 3)
#define	LA_FEAT_EP		(1ULL << 4)
#define	LA_FEAT_RPLV		(1ULL << 5)
#define	LA_FEAT_HUGEPG		(1ULL << 6)
#define	LA_FEAT_CRC32		(1ULL << 7)
#define	LA_FEAT_MSGINT		(1ULL << 8)

#define	LA_FEAT_FP		(1ULL << 9)
#define	LA_FEAT_FP_SP		(1ULL << 10)
#define	LA_FEAT_FP_DP		(1ULL << 11)
#define	LA_FEAT_LSX		(1ULL << 12)
#define	LA_FEAT_LASX		(1ULL << 13)
#define	LA_FEAT_COMPLEX		(1ULL << 14)
#define	LA_FEAT_CRYPTO		(1ULL << 15)
#define	LA_FEAT_LVZ		(1ULL << 16)
#define	LA_FEAT_LLFTP		(1ULL << 17)
#define	LA_FEAT_LBT_X86		(1ULL << 18)
#define	LA_FEAT_LBT_ARM		(1ULL << 19)
#define	LA_FEAT_LBT_MIPS	(1ULL << 20)
#define	LA_FEAT_LSPW		(1ULL << 21)
#define	LA_FEAT_LAM		(1ULL << 22)
#define	LA_FEAT_HPTW		(1ULL << 23)
#define	LA_FEAT_FRECIPE		(1ULL << 24)
#define	LA_FEAT_DIV32		(1ULL << 25)
#define	LA_FEAT_LAM_BH		(1ULL << 26)
#define	LA_FEAT_LAMCAS		(1ULL << 27)
#define	LA_FEAT_LLACQ_SCREL	(1ULL << 28)
#define	LA_FEAT_SCQ		(1ULL << 29)

#define	LA_FEAT_CCDMA		(1ULL << 30)
#define	LA_FEAT_SFB		(1ULL << 31)
#define	LA_FEAT_UCACC		(1ULL << 32)
#define	LA_FEAT_LLEXC		(1ULL << 33)
#define	LA_FEAT_SCDLY		(1ULL << 34)
#define	LA_FEAT_LLDBAR		(1ULL << 35)
#define	LA_FEAT_ITLBHMC		(1ULL << 36)
#define	LA_FEAT_ICHMC		(1ULL << 37)
#define	LA_FEAT_RVA		(1ULL << 38)
#define	LA_FEAT_LD_SEQ_SA	(1ULL << 39)

#define	LA_FEAT_PMU		(1ULL << 40)
#define	LA_FEAT_UPM		(1ULL << 41)

#define	LA_FEAT_IO_TEMP		(1ULL << 42)
#define	LA_FEAT_IO_NODECNT	(1ULL << 43)
#define	LA_FEAT_IO_EXTIOI	(1ULL << 44)
#define	LA_FEAT_IO_CSRIPI	(1ULL << 45)
#define	LA_FEAT_IO_FREQCSR	(1ULL << 46)
#define	LA_FEAT_IO_FREQSCALE	(1ULL << 47)
#define	LA_FEAT_IO_DVFS		(1ULL << 48)
#define	LA_FEAT_IO_EIODECODE	(1ULL << 49)
#define	LA_FEAT_IO_FLATMODE	(1ULL << 50)
#define	LA_FEAT_IO_VM		(1ULL << 51)

#if !defined(LOCORE) && !defined(__ASSEMBLER__)

#define	LA_CACHE_MAX_ENTRIES	6
#define	LA_CACHE_TYPE_INST	1U
#define	LA_CACHE_TYPE_DATA	2U
#define	LA_CACHE_TYPE_UNIFIED	3U
#define	LA_CACHE_F_PRIVATE	(1U << 0)
#define	LA_CACHE_F_INCLUSIVE	(1U << 1)
#define	LA_CPU_STR_LEN		8

struct la_cache_info {
	uint8_t		level;
	uint8_t		type;
	uint8_t		flags;
	uint16_t	ways;
	uint32_t	sets;
	uint32_t	line_size;
	uint32_t	total_size;
};

struct la_tlb_info {
	uint8_t		type;
	uint16_t	mtlb_entries;
	uint16_t	stlb_ways;
	uint16_t	stlb_sets;
	uint32_t	total_entries;
};

struct la_cpu_caps {
	uint32_t		prid;
	uint8_t			vendor_id;
	uint8_t			series_id;
	uint8_t			model_id;
	uint8_t			revision;
	uint8_t			isa_class;
	uint8_t			pa_bits;
	uint8_t			va_bits;
	uint8_t			spw_levels;
	uint8_t			rva_max;
	uint8_t			fp_ver;
	uint8_t			lvz_ver;
	uint8_t			timer_ver;
	uint8_t			pmu_ver;
	uint8_t			pmu_cnt;
	uint8_t			pmu_bits;
	uint8_t			asid_bits;
	uint8_t			dwatch_cnt;
	uint8_t			iwatch_cnt;
	uint64_t		asid_mask;
	uint64_t		features;
	u_long			hwcap;
	uint32_t		ksave_avail;
	uint8_t			cache_cnt;
	struct 			la_cache_info	caches[LA_CACHE_MAX_ENTRIES];
	struct 			la_tlb_info	tlb;
	const char		*vendor_name;
	const char		*series_name;
	const char		*isa_name;
	char			vendor[LA_CPU_STR_LEN + 1];
	char			cpuname[LA_CPU_STR_LEN + 1];
};

static __inline uint32_t
la_cpucfg_read(uint32_t idx)
{
	uint64_t val;

	__asm __volatile("cpucfg %0, %1" : "=r" (val) : "r" (idx));
	return ((uint32_t)val);
}

#ifdef _KERNEL

extern struct la_cpu_caps la_cpus[MAXCPU];

extern char btext[];
extern char etext[];

void	cpu_halt(void) __dead2;
void	cpu_reset(void) __dead2;
void	fork_trampoline(void);
void	la_cpu_probe(u_int cpu);
void	la_cpu_report(u_int cpu);

static __inline bool
la_cpu_has_feature(u_int cpu, uint64_t feat)
{
	return ((la_cpus[cpu].features & feat) != 0);
}

static __inline uint64_t
get_cyclecount(void)
{
	return (rdcycle());
}

#endif /* _KERNEL */

#endif /* !LOCORE && !__ASSEMBLER__ */

#endif /* !_MACHINE_CPU_H_ */
