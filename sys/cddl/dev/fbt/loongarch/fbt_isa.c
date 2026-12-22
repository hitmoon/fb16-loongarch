/*
 * CDDL HEADER START
 *
 * The contents of this file are subject to the terms of the
 * Common Development and Distribution License, Version 1.0 only
 * (the "License").  You may not use this file except in compliance
 * with the License.
 *
 * You can obtain a copy of the license at usr/src/OPENSOLARIS.LICENSE
 * or http://www.opensolaris.org/os/licensing.
 * See the License for the specific language governing permissions
 * and limitations under the License.
 *
 * When distributing Covered Code, include this CDDL HEADER in each
 * file and include the License file at usr/src/OPENSOLARIS.LICENSE.
 * If applicable, add the following below this CDDL HEADER, with the
 * fields enclosed by brackets "[]" replaced with your own identifying
 * information: Portions Copyright [yyyy] [name of copyright owner]
 *
 * CDDL HEADER END
 *
 * Portions Copyright 2006-2008 John Birrell jb@freebsd.org
 * Portions Copyright 2013 Justin Hibbits jhibbits@freebsd.org
 * Portions Copyright 2013 Howard Su howardsu@freebsd.org
 * Portions Copyright 2016-2018 Ruslan Bukin <br@bsdpad.com>
 */

/*
 * Copyright 2006 Sun Microsystems, Inc.  All rights reserved.
 * Use is subject to license terms.
 */

#include <sys/param.h>
#include <sys/kdb.h>
#include <sys/smp.h>
#include <sys/systm.h>

#include <sys/dtrace.h>

#include <vm/vm.h>
#include <vm/pmap.h>

#include <machine/atomic.h>
#include <machine/cpufunc.h>
#include <machine/loongarchreg.h>
#include <machine/vmparam.h>

#include "fbt.h"

#define	FBT_PATCHVAL	DTRACE_PATCHVAL
#define	FBT_AFRAMES	5

int
fbt_invop(uintptr_t addr, struct trapframe *frame, uintptr_t rval __unused)
{
	solaris_cpu_t *cpu;
	fbt_probe_t *fbt;

	cpu = &solaris_cpu[curcpu];
	fbt = fbt_probetab[FBT_ADDR2NDX(addr)];

	for (; fbt != NULL; fbt = fbt->fbtp_hashnext) {
		if ((uintptr_t)fbt->fbtp_patchpoint == addr) {
			cpu->cpu_dtrace_caller = frame->tf_ra - INSN_SIZE;

			if (fbt->fbtp_roffset == 0) {
				dtrace_probe(fbt->fbtp_id, frame->tf_a[0],
				    frame->tf_a[1], frame->tf_a[2],
				    frame->tf_a[3], frame->tf_a[4]);
			} else {
				dtrace_probe(fbt->fbtp_id, fbt->fbtp_roffset,
				    frame->tf_a[0], frame->tf_a[1], 0, 0);
			}

			cpu->cpu_dtrace_caller = 0;
			return (fbt->fbtp_savedval);
		}
	}

	return (0);
}

static void
fbt_icache_sync_cb(void *arg __unused)
{

	flush_icache();
}

void
fbt_patch_tracepoint(fbt_probe_t *fbt, fbt_patchval_t val)
{
	vm_paddr_t pa;

	pa = pmap_kextract((vm_offset_t)fbt->fbtp_patchpoint);
	if (!PHYS_IN_DMAP(pa))
		panic("%s: address %p not in DMAP", __func__,
		    fbt->fbtp_patchpoint);

	*(volatile fbt_patchval_t *)PHYS_TO_DMAP(pa) = val;
	mb();
	if (smp_started && mp_ncpus > 1 && !KERNEL_PANICKED() && !kdb_active) {
		smp_rendezvous(smp_no_rendezvous_barrier, fbt_icache_sync_cb,
		    smp_no_rendezvous_barrier, NULL);
	} else {
		flush_icache();
	}
}

int
fbt_provide_module_function(linker_file_t lf, int symindx,
    linker_symval_t *symval, void *opaque)
{
	fbt_probe_t *fbt, *retfbt;
	uint32_t *start, *instr, *limit, *target;
	const char *name;
	char *modname;
	uint32_t v, s;
	int32_t offs;
	int rval;

	modname = opaque;
	name = symval->name;

	/* Check if function is excluded from instrumentation. */
	if (fbt_excluded(name))
		return (0);

	/*
	 * Some assembly-language exception handlers are not suitable for
	 * instrumentation.
	 */
	if (strcmp(name, "cpu_exception_handler") == 0 ||
	    strcmp(name, "cpu_exception_handler_user") == 0 ||
	    strcmp(name, "cpu_exception_handler_supervisor") == 0 ||
	    strcmp(name, "do_trap_supervisor") == 0 ||
	    strcmp(name, "do_trap_user") == 0)
		return (0);

	start = (uint32_t *)symval->value;
	instr = start;
	limit = (uint32_t *)(symval->value + symval->size);

	if (instr >= limit)
		return (0);

	/*
	 * Support assembly routines explicitly marked with a leading nop, or
	 * scan for standard stack frame allocation / ra save in prologue.
	 */
	rval = 0;
	if (*instr == LA_NOP_INSN) {
		rval = DTRACE_INVOP_NOP;
		goto found;
	}

	for (; instr < limit; instr++) {
		if ((*instr & LA_ADDI_SP_MASK) == LA_ADDI_SP_MATCH) {
			rval = DTRACE_INVOP_ADDI_SP;
			break;
		}
		if ((*instr & LA_STD_RASP_MASK) == LA_STD_RASP_MATCH) {
			rval = DTRACE_INVOP_SD;
			break;
		}
		if (*instr == LA_RET_INSN)
			return (0);
	}

found:
	if (instr >= limit)
		return (0);

	fbt = malloc(sizeof (fbt_probe_t), M_FBT, M_WAITOK | M_ZERO);
	fbt->fbtp_name = name;
	fbt->fbtp_id = dtrace_probe_create(fbt_id, modname,
	    name, FBT_ENTRY, FBT_AFRAMES, fbt);
	fbt->fbtp_patchpoint = instr;
	fbt->fbtp_ctl = lf;
	fbt->fbtp_loadcnt = lf->loadcnt;
	fbt->fbtp_savedval = *instr;
	fbt->fbtp_patchval = FBT_PATCHVAL;
	fbt->fbtp_rval = rval;
	fbt->fbtp_symindx = symindx;

	fbt->fbtp_hashnext = fbt_probetab[FBT_ADDR2NDX(instr)];
	fbt_probetab[FBT_ADDR2NDX(instr)] = fbt;

	lf->fbt_nentries++;

	retfbt = NULL;
	instr++;
again:
	for (; instr < limit; instr++) {
		if (*instr == LA_RET_INSN) {
			rval = DTRACE_INVOP_RET;
			break;
		}
		if ((*instr & LA_B_MASK) == LA_B_MATCH) {
			v = ((*instr >> 10) & 0xffffu) |
			    ((*instr & 0x3ffu) << 16);
			s = 1u << 25;
			offs = (int32_t)(v ^ s) - (int32_t)s;
			target = instr + offs;
			if (target < start || target >= limit) {
				rval = DTRACE_INVOP_B;
				break;
			}
		}
	}

	if (instr >= limit)
		return (0);

	fbt = malloc(sizeof (fbt_probe_t), M_FBT, M_WAITOK | M_ZERO);
	fbt->fbtp_name = name;
	if (retfbt == NULL) {
		fbt->fbtp_id = dtrace_probe_create(fbt_id, modname,
		    name, FBT_RETURN, FBT_AFRAMES, fbt);
	} else {
		retfbt->fbtp_probenext = fbt;
		fbt->fbtp_id = retfbt->fbtp_id;
	}
	retfbt = fbt;

	fbt->fbtp_patchpoint = instr;
	fbt->fbtp_ctl = lf;
	fbt->fbtp_loadcnt = lf->loadcnt;
	fbt->fbtp_symindx = symindx;
	fbt->fbtp_rval = rval;
	fbt->fbtp_roffset = (uintptr_t)instr - (uintptr_t)symval->value;
	fbt->fbtp_savedval = *instr;
	fbt->fbtp_patchval = FBT_PATCHVAL;
	fbt->fbtp_hashnext = fbt_probetab[FBT_ADDR2NDX(instr)];
	fbt_probetab[FBT_ADDR2NDX(instr)] = fbt;

	lf->fbt_nentries++;

	instr++;
	goto again;
}
