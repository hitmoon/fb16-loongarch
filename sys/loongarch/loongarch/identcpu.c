/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2024-2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include "opt_platform.h"

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/ctype.h>
#include <sys/kernel.h>
#include <sys/pcpu.h>
#include <sys/smp.h>
#include <sys/sysctl.h>

#include <machine/cpu.h>
#include <machine/cpufunc.h>
#include <machine/elf.h>
#include <machine/md_var.h>

#ifdef FDT
#include <dev/fdt/fdt_common.h>
#include <dev/ofw/openfirm.h>
#include <dev/ofw/ofw_bus_subr.h>
#endif

const char machine[] = "loongarch";

SYSCTL_CONST_STRING(_hw, HW_MACHINE, machine, CTLFLAG_RD | CTLFLAG_CAPRD,
    machine, "Machine class");

/* Hardware implementation info. These values may be empty. */
register_t mvendorid;	/* The CPU's vendor ID */
register_t marchid;	/* The architecture ID */

struct cpu_desc cpu_desc[MAXCPU];

bool __read_frequently lamcas_supported = false;
static bool allow_lamcas = true;
SYSCTL_BOOL(_machdep, OID_AUTO, allow_lamcas, CTLFLAG_RDTUN,
    &allow_lamcas, 0, "Allow use of LAMCAS atomic instructions");
SYSCTL_BOOL(_machdep, OID_AUTO, lamcas_supported, CTLFLAG_RD,
    &lamcas_supported, 0, "Whether LAMCAS atomic instructions are enabled");

/*
 * Micro-architecture tables.
 */
struct marchid_entry {
	register_t	march_id;
	const char	*march_name;
};

#define MARCHID_LA32 CCFG1_LA32
#define MARCHID_LA64 CCFG1_LA64
#define	MARCHID_END	{ -1ul, NULL }

#define MVENDORID_UNIMPL 0
#define MVENDORID_LOONGSON PRID_COMP_LOONGSON


static const struct marchid_entry loongson_marchids[] = {
	{ MARCHID_LA32, "Loongson-32bit" },
	{ MARCHID_LA64, "Loongson-64bit" },
	MARCHID_END,
};

/*
 * Known CPU vendor/manufacturer table.
 */
static const struct {
	register_t			mvendor_id;
	const char			*mvendor_name;
	const struct marchid_entry	*marchid_table;
} mvendor_ids[] = {
	{ MVENDORID_LOONGSON, "Loongson", loongson_marchids },
	{ MVENDORID_UNIMPL, "Unspecified", NULL },
};

static void cpu_probe_common(struct cpuinfo_loongarch *c)
{
	unsigned int config;
	unsigned long asid_mask;

	c->options = LOONGARCH_CPU_CPUCFG | LOONGARCH_CPU_CSR |
		LOONGARCH_CPU_TLB | LOONGARCH_CPU_VINT | LOONGARCH_CPU_WATCH;

	c->hwcap = HWCAP_LOONGARCH_CPUCFG;

	config = read_cpucfg(CPUCFG1);
	if (config & CCFG1_UAL) {
		c->options |= LOONGARCH_CPU_UAL;
		c->hwcap |= HWCAP_LOONGARCH_UAL;
	}
	if (config & CCFG1_CRC) {
		c->options |= LOONGARCH_CPU_CRC32;
		c->hwcap |= HWCAP_LOONGARCH_CRC32;
	}

	config = read_cpucfg(CPUCFG2);
	if (config & CCFG2_LAM) {
		c->options |= LOONGARCH_CPU_LAM;
		c->hwcap |= HWCAP_LOONGARCH_LAM;
	}
	if (config & CCFG2_FP) {
		c->options |= LOONGARCH_CPU_FPU;
		c->hwcap |= HWCAP_LOONGARCH_FPU;
	}
	if (config & CCFG2_LSX) {
		c->options |= LOONGARCH_CPU_LSX;
		c->hwcap |= HWCAP_LOONGARCH_LSX;
	}
	if (config & CCFG2_LASX) {
		c->options |= LOONGARCH_CPU_LASX;
		c->hwcap |= HWCAP_LOONGARCH_LASX;
	}
	if (config & CCFG2_COMPLEX) {
		c->options |= LOONGARCH_CPU_COMPLEX;
		c->hwcap |= HWCAP_LOONGARCH_COMPLEX;
	}
	if (config & CCFG2_CRYPTO) {
		c->options |= LOONGARCH_CPU_CRYPTO;
		c->hwcap |= HWCAP_LOONGARCH_CRYPTO;
	}
	if (config & CCFG2_HPTW) {
		c->options |= LOONGARCH_CPU_PTW;
		c->hwcap |= HWCAP_LOONGARCH_PTW;
	}
	if (config & CCFG2_LVZ) {
		c->options |= LOONGARCH_CPU_LVZ;
		c->hwcap |= HWCAP_LOONGARCH_LVZ;
	}
	if (config & CCFG2_LAMCAS)
		c->options |= LOONGARCH_CPU_LAMCAS;
#ifdef CONFIG_CPU_HAS_LBT
	if (config & CCFG2_LBT_X86) {
		c->options |= LOONGARCH_CPU_LBT_X86;
		c->hwcap |= HWCAP_LOONGARCH_LBT_X86;
	}
	if (config & CCFG2_LBT_ARM) {
		c->options |= LOONGARCH_CPU_LBT_ARM;
		c->hwcap |= HWCAP_LOONGARCH_LBT_ARM;
	}
	if (config & CCFG2_LBT_MIPS) {
		c->options |= LOONGARCH_CPU_LBT_MIPS;
		c->hwcap |= HWCAP_LOONGARCH_LBT_MIPS;
	}
#endif

	config = read_cpucfg(CPUCFG6);
	if (config & CCFG6_PMP)
		c->options |= LOONGARCH_CPU_PMP;

	config = la_iocsr_read32(LA_IOCSR_FEATURES);
	if (config & LA_IOCSRF_CSRIPI)
		c->options |= LOONGARCH_CPU_CSRIPI;
	if (config & LA_IOCSRF_EXTIOI)
		c->options |= LOONGARCH_CPU_EXTIOI;
	if (config & LA_IOCSRF_FREQSCALE)
		c->options |= LOONGARCH_CPU_SCALEFREQ;
	if (config & LA_IOCSRF_FLATMODE)
		c->options |= LOONGARCH_CPU_FLATMODE;
	if (config & LA_IOCSRF_EIODECODE)
		c->options |= LOONGARCH_CPU_EIODECODE;
	if (config & LA_IOCSRF_VM)
		c->options |= LOONGARCH_CPU_HYPERVISOR;

	config = la_csr_read32(LA_CSR_ASID);
	config = (config & LA_CSR_ASID_BITS) >> LA_CSR_ASID_BITS_SHIFT;
	asid_mask = _GENMASK(config - 1, 0);
	c->asid_mask = asid_mask;

	config = la_csr_read64(LA_CSR_PRCFG1);
	c->ksave_mask = _GENMASK((config & LA_CSR_PRCFG1_SAVENUM_MASK) - 1, 0);
	c->ksave_mask &= ~(EXP_KSAVE_MASK | PERCPU_BASE_KSAVE_MASK | (1U << 5));

	config = la_csr_read64(LA_CSR_PRCFG3);
	switch (config & LA_CSR_PRCFG3_TLBTYPE) {
		case 0:
			c->tlbsizemtlb = 0;
			c->tlbsizestlbsets = 0;
			c->tlbsizestlbways = 0;
			c->tlbsize = 0;
			break;
		case 1:
			c->tlbsizemtlb =
			    ((config & LA_CSR_PRCFG3_MTLBSIZE) >>
			    LA_CSR_PRCFG3_MTLBSIZE_SHIFT) + 1;
			c->tlbsizestlbsets = 0;
			c->tlbsizestlbways = 0;
			c->tlbsize = c->tlbsizemtlb +
			    c->tlbsizestlbsets * c->tlbsizestlbways;
			break;
		case 2:
			c->tlbsizemtlb =
			    ((config & LA_CSR_PRCFG3_MTLBSIZE) >>
			    LA_CSR_PRCFG3_MTLBSIZE_SHIFT) + 1;
			c->tlbsizestlbsets = 1 <<
			    ((config & LA_CSR_PRCFG3_STLBSETS) >>
			    LA_CSR_PRCFG3_STLBSETS_SHIFT);
			c->tlbsizestlbways =
			    ((config & LA_CSR_PRCFG3_STLBWAYS) >>
			    LA_CSR_PRCFG3_STLBWAYS_SHIFT) + 1;
			c->tlbsize = c->tlbsizemtlb +
			    c->tlbsizestlbsets * c->tlbsizestlbways;
			break;
		default:
			break;
	}
}

static void
identify_cpu_features(u_int cpu, struct cpu_desc *desc)
{
	cpu_probe_common(&desc->cpuinfo);
}

/*
 * Update kernel/user global state based on the feature parsing results, stored
 * in desc.
 *
 * We keep only the subset of values common to all CPUs.
 */
static void
update_global_capabilities(u_int cpu, struct cpu_desc *desc)
{
#define UPDATE_CAP(t, v)				\
	do {						\
		if (cpu == 0) {				\
			(t) = (v);			\
		} else {				\
			(t) &= (v);			\
		}					\
	} while (0)

	/* Update the capabilities exposed to userspace via AT_HWCAP. */
	UPDATE_CAP(elf_hwcap, (u_long)desc->cpuinfo.hwcap);
#undef UPDATE_CAP
}

static void
identify_cpu_ids(struct cpu_desc *desc)
{
	const struct marchid_entry *table = NULL;
	int i;

	desc->cpu_mvendor_name = "Unknown";
	desc->cpu_march_name = "Unknown";

	mvendorid = desc->cpuinfo.processor_id & PRID_COMP_MASK;
	marchid = desc->cpuinfo.arch & LOONGARCH_ARCH_MASK;

	/*
	 * Search for a recognized vendor, and possibly obtain the secondary
	 * table for marchid lookup.
	 */
	for (i = 0; i < nitems(mvendor_ids); i++) {
		if (mvendorid == mvendor_ids[i].mvendor_id) {
			desc->cpu_mvendor_name = mvendor_ids[i].mvendor_name;
			table = mvendor_ids[i].marchid_table;
			break;
		}
	}

	for (i = 0; table[i].march_name != NULL; i++) {
		if (marchid == table[i].march_id) {
			desc->cpu_march_name = table[i].march_name;
			break;
		}
	}
}

void
identify_cpu(u_int cpu)
{
	struct cpu_desc *desc = &cpu_desc[cpu];

	desc->cpuinfo.processor_id = read_cpucfg(CPUCFG0);
	desc->cpuinfo.arch = read_cpucfg(CPUCFG1);

	identify_cpu_ids(desc);
	identify_cpu_features(cpu, desc);

	update_global_capabilities(cpu, desc);
}

void
printcpuinfo(u_int cpu)
{
	struct cpu_desc *desc;

	desc = &cpu_desc[cpu];

	/* Always print summary line. */
	printf("CPU %-3u: Vendor=%s Core=%s \n", cpu,
	    desc->cpu_mvendor_name, desc->cpu_march_name);

	/* These values are global. */
	if (cpu == 0)
		printf("  marchid=%#lx\n", marchid);
}

static void
identify_cpu_sysinit(void *dummy __unused)
{
	int cpu;
	bool lamcas;

	lamcas = allow_lamcas;
	CPU_FOREACH(cpu) {
		if ((cpu_desc[cpu].cpuinfo.options & LOONGARCH_CPU_LAMCAS) == 0) {
			lamcas = false;
			break;
		}
	}
	if (lamcas) {
		lamcas_supported = true;
		if (bootverbose)
			printf("Enabling LAMCAS atomics in the kernel\n");
	}
}
SYSINIT(identify_cpu, SI_SUB_CPU, SI_ORDER_FOURTH,
    identify_cpu_sysinit, NULL);
