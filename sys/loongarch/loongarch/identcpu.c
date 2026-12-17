/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2024-2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include "opt_platform.h"

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/pcpu.h>
#include <sys/smp.h>
#include <sys/sysctl.h>

#include <machine/cpu.h>
#include <machine/cpufunc.h>
#include <machine/elf.h>
#include <machine/fpe.h>
#include <machine/loongarchreg.h>
#include <machine/md_var.h>

const char machine[] = "loongarch";

SYSCTL_CONST_STRING(_hw, HW_MACHINE, machine, CTLFLAG_RD | CTLFLAG_CAPRD,
    machine, "Machine class");

static char cpu_model[64];

SYSCTL_STRING(_hw, HW_MODEL, model, CTLFLAG_RD | CTLFLAG_CAPRD,
    cpu_model, sizeof(cpu_model), "Machine model");

struct la_cpu_caps la_cpus[MAXCPU];

bool __read_frequently lamcas_supported = false;
static bool la_allow_lamcas = true;
SYSCTL_BOOL(_machdep, OID_AUTO, allow_lamcas, CTLFLAG_RDTUN,
    &la_allow_lamcas, 0, "Allow use of LAMCAS atomic instructions");
SYSCTL_BOOL(_machdep, OID_AUTO, lamcas_supported, CTLFLAG_RD,
    &lamcas_supported, 0, "Whether LAMCAS atomic instructions are enabled");
static bool la_allow_lsx = true;
SYSCTL_BOOL(_machdep, OID_AUTO, allow_lsx, CTLFLAG_RDTUN,
    &la_allow_lsx, 0, "Allow use of LSX (128-bit SIMD) instructions");
static bool la_allow_lasx = true;
SYSCTL_BOOL(_machdep, OID_AUTO, allow_lasx, CTLFLAG_RDTUN,
    &la_allow_lasx, 0, "Allow use of LASX (256-bit SIMD) instructions");

uint64_t __read_frequently la_euen_mask = 0;
void (* __read_frequently la_lsx_save_fn)(void) = NULL;
void (* __read_frequently la_lsx_load_fn)(void) = NULL;
void (* __read_frequently la_lasx_save_fn)(void) = NULL;
void (* __read_frequently la_lasx_load_fn)(void) = NULL;

struct la_feat_name {
	uint64_t	bit;
	const char	*name;
};

struct la_cpucfg_map {
	uint32_t	cfg_bit;
	uint64_t	feat_bit;
	u_long		hwcap_bit;
};

static const struct la_cpucfg_map la_cpucfg1_map[] = {
	{ LA_CPUCFG1_PGMMU,	LA_FEAT_PGMMU,		0 },
	{ LA_CPUCFG1_IOCSR,	LA_FEAT_IOCSR,		0 },
	{ LA_CPUCFG1_UAL,	LA_FEAT_UAL,		LA_HWCAP_UAL },
	{ LA_CPUCFG1_RI,	LA_FEAT_RI,		0 },
	{ LA_CPUCFG1_EP,	LA_FEAT_EP,		0 },
	{ LA_CPUCFG1_RPLV,	LA_FEAT_RPLV,		0 },
	{ LA_CPUCFG1_HUGEPG,	LA_FEAT_HUGEPG,		0 },
	{ LA_CPUCFG1_CRC32,	LA_FEAT_CRC32,		LA_HWCAP_CRC32 },
	{ LA_CPUCFG1_MSGINT,	LA_FEAT_MSGINT,		0 },
};

static const struct la_cpucfg_map la_cpucfg2_map[] = {
	{ LA_CPUCFG2_FP,	LA_FEAT_FP,		LA_HWCAP_FPU },
	{ LA_CPUCFG2_FP_SP,	LA_FEAT_FP_SP,		0 },
	{ LA_CPUCFG2_FP_DP,	LA_FEAT_FP_DP,		0 },
	{ LA_CPUCFG2_LSX,	LA_FEAT_LSX,		LA_HWCAP_LSX },
	{ LA_CPUCFG2_LASX,	LA_FEAT_LASX,		LA_HWCAP_LASX },
	{ LA_CPUCFG2_COMPLEX,	LA_FEAT_COMPLEX,	LA_HWCAP_COMPLEX },
	{ LA_CPUCFG2_CRYPTO,	LA_FEAT_CRYPTO,		LA_HWCAP_CRYPTO },
	{ LA_CPUCFG2_LVZ,	LA_FEAT_LVZ,		0 },
	{ LA_CPUCFG2_LLFTP,	LA_FEAT_LLFTP,		0 },
	{ LA_CPUCFG2_LBT_X86,	LA_FEAT_LBT_X86,	0 },
	{ LA_CPUCFG2_LBT_ARM,	LA_FEAT_LBT_ARM,	0 },
	{ LA_CPUCFG2_LBT_MIPS,	LA_FEAT_LBT_MIPS,	0 },
	{ LA_CPUCFG2_LSPW,	LA_FEAT_LSPW,		LA_HWCAP_LSPW },
	{ LA_CPUCFG2_LAM,	LA_FEAT_LAM,		LA_HWCAP_LAM },
	{ LA_CPUCFG2_HPTW,	LA_FEAT_HPTW,		LA_HWCAP_PTW },
	{ LA_CPUCFG2_FRECIPE,	LA_FEAT_FRECIPE,	0 },
	{ LA_CPUCFG2_DIV32,	LA_FEAT_DIV32,		LA_HWCAP_DIV32 },
	{ LA_CPUCFG2_LAM_BH,	LA_FEAT_LAM_BH,		LA_HWCAP_LAM_BH },
	{ LA_CPUCFG2_LAMCAS,	LA_FEAT_LAMCAS,		LA_HWCAP_LAMCAS },
	{ LA_CPUCFG2_LLACQ_SCREL, LA_FEAT_LLACQ_SCREL,	0 },
	{ LA_CPUCFG2_SCQ,	LA_FEAT_SCQ,		LA_HWCAP_SCQ },
};

static const struct la_cpucfg_map la_cpucfg3_map[] = {
	{ LA_CPUCFG3_CCDMA,	LA_FEAT_CCDMA,		0 },
	{ LA_CPUCFG3_SFB,	LA_FEAT_SFB,		0 },
	{ LA_CPUCFG3_UCACC,	LA_FEAT_UCACC,		0 },
	{ LA_CPUCFG3_LLEXC,	LA_FEAT_LLEXC,		0 },
	{ LA_CPUCFG3_SCDLY,	LA_FEAT_SCDLY,		0 },
	{ LA_CPUCFG3_LLDBAR,	LA_FEAT_LLDBAR,		0 },
	{ LA_CPUCFG3_ITLBHMC,	LA_FEAT_ITLBHMC,	0 },
	{ LA_CPUCFG3_ICHMC,	LA_FEAT_ICHMC,		0 },
	{ LA_CPUCFG3_RVA,	LA_FEAT_RVA,		0 },
	{ LA_CPUCFG3_LD_SEQ_SA,	LA_FEAT_LD_SEQ_SA,	0 },
};

static const struct la_cpucfg_map la_iocsr_feat_map[] = {
	{ LA_IOCSRF_TEMP,	LA_FEAT_IO_TEMP,	0 },
	{ LA_IOCSRF_NODECNT,	LA_FEAT_IO_NODECNT,	0 },
	{ LA_IOCSRF_EXTIOI,	LA_FEAT_IO_EXTIOI,	0 },
	{ LA_IOCSRF_CSRIPI,	LA_FEAT_IO_CSRIPI,	0 },
	{ LA_IOCSRF_FREQCSR,	LA_FEAT_IO_FREQCSR,	0 },
	{ LA_IOCSRF_FREQSCALE,	LA_FEAT_IO_FREQSCALE,	0 },
	{ LA_IOCSRF_DVFSV1,	LA_FEAT_IO_DVFS,	0 },
	{ LA_IOCSRF_EIODECODE,	LA_FEAT_IO_EIODECODE,	0 },
	{ LA_IOCSRF_FLATMODE,	LA_FEAT_IO_FLATMODE,	0 },
	{ LA_IOCSRF_VM,		LA_FEAT_IO_VM,		0 },
};

static const struct la_feat_name la_isa_feat_names[] = {
	{ LA_FEAT_FP,		"FP" },
	{ LA_FEAT_FP_SP,	"FP_SP" },
	{ LA_FEAT_FP_DP,	"FP_DP" },
	{ LA_FEAT_LSX,		"LSX" },
	{ LA_FEAT_LASX,		"LASX" },
	{ LA_FEAT_CRC32,	"CRC32" },
	{ LA_FEAT_COMPLEX,	"COMPLEX" },
	{ LA_FEAT_CRYPTO,	"CRYPTO" },
	{ LA_FEAT_LVZ,		"LVZ" },
	{ LA_FEAT_LLFTP,	"LLFTP" },
	{ LA_FEAT_UAL,		"UAL" },
	{ LA_FEAT_RI,		"RI" },
	{ LA_FEAT_EP,		"EP" },
	{ LA_FEAT_RPLV,		"RPLV" },
	{ LA_FEAT_HUGEPG,	"HUGEPG" },
	{ LA_FEAT_MSGINT,	"MSGINT" },
	{ LA_FEAT_LAM,		"LAM" },
	{ LA_FEAT_LAM_BH,	"LAM_BH" },
	{ LA_FEAT_LAMCAS,	"LAMCAS" },
	{ LA_FEAT_LLACQ_SCREL,	"LLACQ_SCREL" },
	{ LA_FEAT_SCQ,		"SCQ" },
	{ LA_FEAT_FRECIPE,	"FRECIPE" },
	{ LA_FEAT_DIV32,	"DIV32" },
	{ LA_FEAT_HPTW,		"HPTW" },
	{ LA_FEAT_LSPW,		"LSPW" },
	{ LA_FEAT_CCDMA,	"CCDMA" },
	{ LA_FEAT_SFB,		"SFB" },
	{ LA_FEAT_LD_SEQ_SA,	"LD_SEQ_SA" },
	{ LA_FEAT_LBT_X86,	"LBT_X86" },
	{ LA_FEAT_LBT_ARM,	"LBT_ARM" },
	{ LA_FEAT_LBT_MIPS,	"LBT_MIPS" },
	{ LA_FEAT_PMU,		"PMU" },
};

static const struct la_feat_name la_io_feat_names[] = {
	{ LA_FEAT_IO_TEMP,	"TEMP" },
	{ LA_FEAT_IO_NODECNT,	"NODECNT" },
	{ LA_FEAT_IO_EXTIOI,	"EXTIOI" },
	{ LA_FEAT_IO_CSRIPI,	"CSRIPI" },
	{ LA_FEAT_IO_FREQCSR,	"FREQCSR" },
	{ LA_FEAT_IO_FREQSCALE,	"FREQSCALE" },
	{ LA_FEAT_IO_DVFS,	"DVFSV1" },
	{ LA_FEAT_IO_EIODECODE,	"EIODECODE" },
	{ LA_FEAT_IO_FLATMODE,	"FLATMODE" },
	{ LA_FEAT_IO_VM,	"VM" },
};

static const char *
la_decode_vendor(uint8_t vendor_id)
{

	switch (vendor_id) {
	case LA_PRID_VENDOR_LOONGSON:
		return ("Loongson");
	default:
		return ("Unknown");
	}
}

static const char *
la_decode_series(uint8_t vendor_id, uint8_t series_id)
{

	if (vendor_id != LA_PRID_VENDOR_LOONGSON)
		return ("Unknown");

	switch (series_id) {
	case LA_PRID_SERIES_LA132:
		return ("LA132");
	case LA_PRID_SERIES_LA264:
		return ("LA264");
	case LA_PRID_SERIES_LA364:
		return ("LA364");
	case LA_PRID_SERIES_LA464:
		return ("LA464");
	case LA_PRID_SERIES_LA664:
		return ("LA664");
	default:
		return ("Unknown");
	}
}

static const char *
la_decode_isa(uint8_t isa_class)
{

	switch (isa_class) {
	case LA_ISA_LA32R:
		return ("LA32R");
	case LA_ISA_LA32:
		return ("LA32");
	case LA_ISA_LA64:
		return ("LA64");
	default:
		return ("Unknown");
	}
}

static void
la_apply_cpucfg_map(struct la_cpu_caps *caps, uint32_t word,
    const struct la_cpucfg_map *map, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++) {
		if ((word & map[i].cfg_bit) != 0) {
			caps->features |= map[i].feat_bit;
			caps->hwcap |= map[i].hwcap_bit;
		}
	}
}

static void
la_probe_id(struct la_cpu_caps *caps)
{
	uint32_t w1;

	caps->prid = la_cpucfg_read(LA_CPUCFG_PRID);
	caps->vendor_id = LA_PRID_VENDOR(caps->prid);
	caps->series_id = LA_PRID_SERIES(caps->prid);
	caps->model_id = LA_PRID_MODEL(caps->prid);
	caps->revision = LA_PRID_REV(caps->prid);

	w1 = la_cpucfg_read(LA_CPUCFG_ARCH);
	caps->isa_class = w1 & LA_CPUCFG1_ISA_MASK;

	caps->vendor_name = la_decode_vendor(caps->vendor_id);
	caps->series_name = la_decode_series(caps->vendor_id, caps->series_id);
	caps->isa_name = la_decode_isa(caps->isa_class);
}

static void
la_probe_isa_features(struct la_cpu_caps *caps)
{
	uint32_t w1, w2, w3, w6;

	caps->hwcap = LA_HWCAP_CPUCFG;

	w1 = la_cpucfg_read(LA_CPUCFG_ARCH);
	caps->pa_bits = (uint8_t)(((w1 >> LA_CPUCFG1_PALEN_SHIFT) &
	    LA_CPUCFG1_PALEN_MASK) + 1U);
	caps->va_bits = (uint8_t)(((w1 >> LA_CPUCFG1_VALEN_SHIFT) &
	    LA_CPUCFG1_VALEN_MASK) + 1U);
	la_apply_cpucfg_map(caps, w1, la_cpucfg1_map, nitems(la_cpucfg1_map));

	w2 = la_cpucfg_read(LA_CPUCFG_EXT1);
	caps->fp_ver = (uint8_t)((w2 >> LA_CPUCFG2_FP_VER_SHIFT) &
	    LA_CPUCFG2_FP_VER_MASK);
	caps->lvz_ver = (uint8_t)((w2 >> LA_CPUCFG2_LVZ_VER_SHIFT) &
	    LA_CPUCFG2_LVZ_VER_MASK);
	caps->timer_ver = (uint8_t)((w2 >> LA_CPUCFG2_LLFTP_VER_SHIFT) &
	    LA_CPUCFG2_LLFTP_VER_MASK);
	la_apply_cpucfg_map(caps, w2, la_cpucfg2_map, nitems(la_cpucfg2_map));

	w3 = la_cpucfg_read(LA_CPUCFG_EXT2);
	caps->spw_levels = (uint8_t)((w3 >> LA_CPUCFG3_SPW_LVL_SHIFT) &
	    LA_CPUCFG3_SPW_LVL_MASK);
	caps->rva_max = (uint8_t)((w3 >> LA_CPUCFG3_RVAMAX_SHIFT) &
	    LA_CPUCFG3_RVAMAX_MASK);
	la_apply_cpucfg_map(caps, w3, la_cpucfg3_map, nitems(la_cpucfg3_map));

	w6 = la_cpucfg_read(LA_CPUCFG_PMU);
	if ((w6 & LA_CPUCFG6_PMP) != 0) {
		caps->features |= LA_FEAT_PMU;
		caps->pmu_ver = (uint8_t)((w6 >> LA_CPUCFG6_PMVER_SHIFT) &
		    LA_CPUCFG6_PMVER_MASK);
		caps->pmu_cnt = (uint8_t)(((w6 >> LA_CPUCFG6_PMNUM_SHIFT) &
		    LA_CPUCFG6_PMNUM_MASK) + 1U);
		caps->pmu_bits = (uint8_t)(((w6 >> LA_CPUCFG6_PMBITS_SHIFT) &
		    LA_CPUCFG6_PMBITS_MASK) + 1U);
		if ((w6 & LA_CPUCFG6_UPM) != 0)
			caps->features |= LA_FEAT_UPM;
	}
}

static void
la_read_iocsr_str(uint32_t reg, char *dst, size_t maxlen)
{
	uint64_t raw;
	size_t i, n;

	if (maxlen == 0)
		return;

	raw = la_iocsr_read64(reg);
	n = maxlen - 1;
	if (n > sizeof(raw))
		n = sizeof(raw);

	memcpy(dst, &raw, n);
	dst[n] = '\0';

	for (i = 0; i < n; i++) {
		if ((unsigned char)dst[i] < 0x20 ||
		    (unsigned char)dst[i] > 0x7e) {
			dst[i] = '\0';
			break;
		}
	}
	while (i > 0 && dst[i - 1] == ' ')
		dst[--i] = '\0';
}

static void
la_probe_iocsr_features(struct la_cpu_caps *caps)
{
	uint64_t iofeat;
	size_t i;

	if ((caps->features & LA_FEAT_IOCSR) == 0)
		return;

	la_read_iocsr_str(LA_IOCSR_VENDOR, caps->vendor, sizeof(caps->vendor));
	la_read_iocsr_str(LA_IOCSR_CPUNAME, caps->cpuname,
	    sizeof(caps->cpuname));

	iofeat = la_iocsr_read64(LA_IOCSR_FEATURES);
	for (i = 0; i < nitems(la_iocsr_feat_map); i++) {
		if ((iofeat & la_iocsr_feat_map[i].cfg_bit) != 0)
			caps->features |= la_iocsr_feat_map[i].feat_bit;
	}
}

static void
la_probe_csr_geometry(struct la_cpu_caps *caps)
{
	uint64_t asid_reg, prcfg1, prcfg3;
	uint32_t savenum, sets_log2;

	asid_reg = la_csr_read64(LA_CSR_ASID);
	caps->asid_bits = (uint8_t)((asid_reg & LA_CSR_ASID_BITS) >>
	    LA_CSR_ASID_BITS_SHIFT);
	if (caps->asid_bits == 0)
		caps->asid_mask = 0;
	else if (caps->asid_bits >= 64)
		caps->asid_mask = ~0ULL;
	else
		caps->asid_mask = (1ULL << caps->asid_bits) - 1ULL;

	prcfg1 = la_csr_read64(LA_CSR_PRCFG1);
	savenum = (uint32_t)(prcfg1 & LA_CSR_PRCFG1_SAVENUM_MASK);
	if (savenum > 0 && savenum <= 16) {
		caps->ksave_avail = ((1U << savenum) - 1U) &
		    ~(uint32_t)(EXP_KSAVE_MASK | PERCPU_BASE_KSAVE_MASK |
		    (1U << 5));
	} else {
		caps->ksave_avail = 0;
	}

	prcfg3 = la_csr_read64(LA_CSR_PRCFG3);
	caps->tlb.type = (uint8_t)(prcfg3 & LA_CSR_PRCFG3_TLBTYPE);
	switch (caps->tlb.type) {
	case 1:
		caps->tlb.mtlb_entries = (uint16_t)(((prcfg3 &
		    LA_CSR_PRCFG3_MTLBSIZE) >> LA_CSR_PRCFG3_MTLBSIZE_SHIFT) +
		    1U);
		caps->tlb.stlb_sets = 0;
		caps->tlb.stlb_ways = 0;
		caps->tlb.total_entries = caps->tlb.mtlb_entries;
		break;
	case 2:
		caps->tlb.mtlb_entries = (uint16_t)(((prcfg3 &
		    LA_CSR_PRCFG3_MTLBSIZE) >> LA_CSR_PRCFG3_MTLBSIZE_SHIFT) +
		    1U);
		sets_log2 = (uint32_t)((prcfg3 & LA_CSR_PRCFG3_STLBSETS) >>
		    LA_CSR_PRCFG3_STLBSETS_SHIFT);
		caps->tlb.stlb_sets = (sets_log2 < 16) ?
		    (uint16_t)(1U << sets_log2) : 0;
		caps->tlb.stlb_ways = (uint16_t)(((prcfg3 &
		    LA_CSR_PRCFG3_STLBWAYS) >> LA_CSR_PRCFG3_STLBWAYS_SHIFT) +
		    1U);
		caps->tlb.total_entries = (uint32_t)caps->tlb.mtlb_entries +
		    (uint32_t)caps->tlb.stlb_sets * caps->tlb.stlb_ways;
		break;
	default:
		caps->tlb.mtlb_entries = 0;
		caps->tlb.stlb_sets = 0;
		caps->tlb.stlb_ways = 0;
		caps->tlb.total_entries = 0;
		break;
	}

	caps->dwatch_cnt = (uint8_t)(la_csr_read64(LA_CSR_MWPC) &
	    LA_CSR_MWPC_SLOTS);
	caps->iwatch_cnt = (uint8_t)(la_csr_read64(LA_CSR_FWPC) &
	    LA_CSR_MWPC_SLOTS);
}

static void
la_parse_cache_word(struct la_cpu_caps *caps, uint8_t level, uint8_t type,
    uint8_t flags, uint32_t word_idx)
{
	struct la_cache_info *ci;
	uint32_t raw, sets_log2, line_log2;

	if (caps->cache_cnt >= LA_CACHE_MAX_ENTRIES)
		return;

	raw = la_cpucfg_read(word_idx);
	sets_log2 = (raw >> LA_CACHE_SETS_SHIFT) & LA_CACHE_SETS_MASK;
	line_log2 = (raw >> LA_CACHE_LINE_SHIFT) & LA_CACHE_LINE_MASK;
	if (sets_log2 >= 31 || line_log2 >= 31)
		return;

	ci = &caps->caches[caps->cache_cnt++];
	ci->level = level;
	ci->type = type;
	ci->flags = flags;
	ci->ways = (uint16_t)((raw & LA_CACHE_WAYS_MASK) + 1U);
	ci->sets = 1U << sets_log2;
	ci->line_size = 1U << line_log2;
	ci->total_size = (uint32_t)ci->ways * ci->sets * ci->line_size;
}

static void
la_probe_caches(struct la_cpu_caps *caps)
{
	uint32_t info;
	uint8_t type, flags;

	info = la_cpucfg_read(LA_CPUCFG_CACHE_INFO);
	caps->cache_cnt = 0;

	if ((info & LA_CPUCFG16_L1_IU_PRESENT) != 0) {
		type = ((info & LA_CPUCFG16_L1_IU_UNIFY) != 0) ?
		    LA_CACHE_TYPE_UNIFIED : LA_CACHE_TYPE_INST;
		la_parse_cache_word(caps, 1, type, LA_CACHE_F_PRIVATE,
		    LA_CPUCFG_CACHE_L1I);
	}
	if ((info & LA_CPUCFG16_L1_D_PRESENT) != 0) {
		la_parse_cache_word(caps, 1, LA_CACHE_TYPE_DATA,
		    LA_CACHE_F_PRIVATE, LA_CPUCFG_CACHE_L1D);
	}

	if ((info & LA_CPUCFG16_L2_IU_PRESENT) != 0) {
		type = ((info & LA_CPUCFG16_L2_IU_UNIFY) != 0) ?
		    LA_CACHE_TYPE_UNIFIED : LA_CACHE_TYPE_INST;
		flags = 0;
		if ((info & LA_CPUCFG16_L2_IU_PRIV) != 0)
			flags |= LA_CACHE_F_PRIVATE;
		if ((info & LA_CPUCFG16_L2_IU_INCL) != 0)
			flags |= LA_CACHE_F_INCLUSIVE;
		la_parse_cache_word(caps, 2, type, flags, LA_CPUCFG_CACHE_L2);
	}

	if ((info & LA_CPUCFG16_L3_IU_PRESENT) != 0) {
		type = ((info & LA_CPUCFG16_L3_IU_UNIFY) != 0) ?
		    LA_CACHE_TYPE_UNIFIED : LA_CACHE_TYPE_INST;
		flags = 0;
		if ((info & LA_CPUCFG16_L3_IU_PRIV) != 0)
			flags |= LA_CACHE_F_PRIVATE;
		if ((info & LA_CPUCFG16_L3_IU_INCL) != 0)
			flags |= LA_CACHE_F_INCLUSIVE;
		la_parse_cache_word(caps, 3, type, flags, LA_CPUCFG_CACHE_L3);
	}
}

static void
la_format_cpu_model(const struct la_cpu_caps *caps, char *buf, size_t len)
{
	const char *vendor, *cpuname;
	size_t off;
	int n;

	if (len == 0)
		return;

	vendor = (caps->vendor[0] != '\0') ? caps->vendor :
	    (caps->vendor_name != NULL &&
	    strcmp(caps->vendor_name, "Unknown") != 0 ?
	    caps->vendor_name : NULL);
	cpuname = (caps->cpuname[0] != '\0') ? caps->cpuname :
	    (caps->series_name != NULL &&
	    strcmp(caps->series_name, "Unknown") != 0 ?
	    caps->series_name : NULL);

	if (vendor == NULL && cpuname == NULL) {
		snprintf(buf, len, "Unknown LoongArch CPU (PRID 0x%08x)",
		    caps->prid);
		return;
	}

	off = 0;
	buf[0] = '\0';
	if (vendor != NULL) {
		n = snprintf(buf + off, len - off, "%s", vendor);
		if (n > 0) {
			if ((size_t)n >= len - off)
				off = len - 1;
			else
				off += (size_t)n;
		}
	}
	if (cpuname != NULL && off < len - 1) {
		snprintf(buf + off, len - off, "%s%s",
		    off > 0 ? " " : "", cpuname);
	} else if (cpuname == NULL && off < len - 1) {
		snprintf(buf + off, len - off, " (PRID 0x%08x)", caps->prid);
	}
}

void
la_cpu_probe(u_int cpu)
{
	struct la_cpu_caps *caps;

	KASSERT(cpu < MAXCPU, ("%s: invalid cpu %u", __func__, cpu));

	caps = &la_cpus[cpu];
	memset(caps, 0, sizeof(*caps));

	la_probe_id(caps);
	la_probe_isa_features(caps);
	la_probe_iocsr_features(caps);
	la_probe_csr_geometry(caps);
	la_probe_caches(caps);

	if (cpu == 0) {
		elf_hwcap = caps->hwcap;
		la_format_cpu_model(caps, cpu_model, sizeof(cpu_model));
	}
}

static void
la_print_feature_list(const char *label, uint64_t mask,
    const struct la_feat_name *tbl, size_t n)
{
	size_t i;
	bool first;

	printf("  %s: <", label);
	first = true;
	for (i = 0; i < n; i++) {
		if ((mask & tbl[i].bit) != 0) {
			printf("%s%s", first ? "" : ",", tbl[i].name);
			first = false;
		}
	}
	printf(">\n");
}

static const char *
la_cache_type_str(uint8_t type)
{

	switch (type) {
	case LA_CACHE_TYPE_INST:
		return ("I");
	case LA_CACHE_TYPE_DATA:
		return ("D");
	case LA_CACHE_TYPE_UNIFIED:
		return ("U");
	default:
		return ("?");
	}
}

void
la_cpu_report(u_int cpu)
{
	const struct la_cpu_caps *caps;
	const struct la_cache_info *ci;
	char model[sizeof(cpu_model)];
	uint8_t i;

	KASSERT(cpu < MAXCPU, ("%s: invalid cpu %u", __func__, cpu));

	caps = &la_cpus[cpu];
	la_format_cpu_model(caps, model, sizeof(model));
	printf("CPU %-3u: %s (rev %u, PA=%ub VA=%ub)\n",
	    cpu, model, caps->revision, caps->pa_bits, caps->va_bits);

	if (cpu != 0 && !bootverbose)
		return;

	la_print_feature_list("Features", caps->features, la_isa_feat_names,
	    nitems(la_isa_feat_names));

	printf("  MMU: TLB=%u (MTLB=%u, STLB=%ux%u), ASID=%ub, Watch=(D:%u I:%u)\n",
	    caps->tlb.total_entries, caps->tlb.mtlb_entries,
	    caps->tlb.stlb_sets, caps->tlb.stlb_ways,
	    caps->asid_bits, caps->dwatch_cnt, caps->iwatch_cnt);

	if (caps->cache_cnt > 0) {
		printf("  Cache:");
		for (i = 0; i < caps->cache_cnt; i++) {
			ci = &caps->caches[i];
			if (ci->total_size >= (1024U * 1024U)) {
				printf(" L%u%s=%uMiB(%uw,%uB)", ci->level,
				    la_cache_type_str(ci->type),
				    ci->total_size / (1024U * 1024U),
				    ci->ways, ci->line_size);
			} else {
				printf(" L%u%s=%uKiB(%uw,%uB)", ci->level,
				    la_cache_type_str(ci->type),
				    ci->total_size / 1024U,
				    ci->ways, ci->line_size);
			}
		}
		printf("\n");
	}

	if (bootverbose) {
		if ((caps->features & LA_FEAT_PMU) != 0) {
			printf("  PMU: ver=%u counters=%u width=%ub%s\n",
			    caps->pmu_ver, caps->pmu_cnt, caps->pmu_bits,
			    (caps->features & LA_FEAT_UPM) != 0 ?
			    " (UPM)" : "");
		}
		if ((caps->features & LA_FEAT_IOCSR) != 0) {
			la_print_feature_list("IOCSR", caps->features,
			    la_io_feat_names, nitems(la_io_feat_names));
		}
	}
}

static void
la_cpu_finalize(void *dummy __unused)
{
	u_long common_hwcap;
	uint64_t euen_mask;
	u_int cpu;
	bool lamcas, first;

	common_hwcap = 0;
	euen_mask = 0;
	first = true;
	lamcas = la_allow_lamcas;

	CPU_FOREACH(cpu) {
		if (first) {
			common_hwcap = la_cpus[cpu].hwcap;
			first = false;
		} else {
			common_hwcap &= la_cpus[cpu].hwcap;
		}
		if (!la_cpu_has_feature(cpu, LA_FEAT_LAMCAS))
			lamcas = false;
	}

	if (!la_allow_lsx)
		common_hwcap &= ~(LA_HWCAP_LSX | LA_HWCAP_LASX);
	else if (!la_allow_lasx)
		common_hwcap &= ~LA_HWCAP_LASX;

	if (!first)
		elf_hwcap = common_hwcap;

	if ((elf_hwcap & LA_HWCAP_FPU) != 0)
		euen_mask |= LA_CSR_EUEN_FPE;
	if ((elf_hwcap & LA_HWCAP_LSX) != 0) {
		la_lsx_save_fn = la_lsx_save_pcb;
		la_lsx_load_fn = la_lsx_load_pcb;
		euen_mask |= LA_CSR_EUEN_SXE;
	}
	if ((elf_hwcap & LA_HWCAP_LASX) != 0) {
		la_lasx_save_fn = la_lasx_save_pcb;
		la_lasx_load_fn = la_lasx_load_pcb;
		euen_mask |= LA_CSR_EUEN_ASXE;
	}
	la_euen_mask = euen_mask;

	if (lamcas) {
		lamcas_supported = true;
		if (bootverbose)
			printf("Enabling LAMCAS atomics in the kernel\n");
	}
}
SYSINIT(la_cpu_finalize, SI_SUB_CPU, SI_ORDER_FOURTH, la_cpu_finalize, NULL);
