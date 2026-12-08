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
 */
/*
 * Copyright 2007 Sun Microsystems, Inc.  All rights reserved.
 * Use is subject to license terms.
 */

#include <sys/fasttrap_isa.h>
#include <sys/fasttrap_impl.h>
#include <sys/dtrace.h>
#include <sys/dtrace_impl.h>
#include <cddl/dev/dtrace/dtrace_cddl.h>
#include <sys/proc.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <sys/ptrace.h>
#include <sys/rmlock.h>
#include <sys/sysent.h>

#include <vm/vm.h>
#include <vm/pmap.h>
#include <vm/vm_map.h>

#include <machine/frame.h>
#include <machine/loongarchreg.h>

static inline int32_t
sext32(uint32_t v, int bits)
{
	uint32_t s = 1u << (bits - 1);

	return ((int32_t)(v ^ s) - (int32_t)s);
}

static uint64_t
fasttrap_getreg(const struct trapframe *frame, uint32_t reg)
{
	switch (reg) {
	case 0:
		return (0);
	case 1:
		return (frame->tf_ra);
	case 2:
		return (frame->tf_tp);
	case 3:
		return (frame->tf_sp);
	case 4 ... 11:
		return (frame->tf_a[reg - 4]);
	case 12 ... 20:
		return (frame->tf_t[reg - 12]);
	case 21:
		return (frame->r21);
	case 22:
		return (frame->tf_fp);
	case 23 ... 31:
		return (frame->tf_s[reg - 23]);
	default:
		return (0);
	}
}

static void
fasttrap_setreg(struct trapframe *frame, uint32_t reg, uint64_t val)
{
	switch (reg) {
	case 0:
		break;
	case 1:
		frame->tf_ra = val;
		break;
	case 2:
		frame->tf_tp = val;
		break;
	case 3:
		frame->tf_sp = val;
		break;
	case 4 ... 11:
		frame->tf_a[reg - 4] = val;
		break;
	case 12 ... 20:
		frame->tf_t[reg - 12] = val;
		break;
	case 21:
		frame->r21 = val;
		break;
	case 22:
		frame->tf_fp = val;
		break;
	case 23 ... 31:
		frame->tf_s[reg - 23] = val;
		break;
	default:
		break;
	}
}

int
fasttrap_tracepoint_install(proc_t *p, fasttrap_tracepoint_t *tp)
{
	fasttrap_instr_t instr = FASTTRAP_INSTR;

	if (uwrite(p, &instr, sizeof(instr), tp->ftt_pc) != 0)
		return (-1);

	pmap_sync_icache(vmspace_pmap(p->p_vmspace), tp->ftt_pc, sizeof(instr));
	return (0);
}

int
fasttrap_tracepoint_remove(proc_t *p, fasttrap_tracepoint_t *tp)
{
	fasttrap_instr_t instr;

	/*
	 * Distinguish between read or write failures and a changed
	 * instruction.
	 */
	if (uread(p, &instr, sizeof(instr), tp->ftt_pc) != 0)
		return (0);
	if (instr != FASTTRAP_INSTR)
		return (0);
	if (uwrite(p, &tp->ftt_instr, sizeof(tp->ftt_instr), tp->ftt_pc) != 0)
		return (-1);

	pmap_sync_icache(vmspace_pmap(p->p_vmspace), tp->ftt_pc,
	    sizeof(tp->ftt_instr));
	return (0);
}

int
fasttrap_tracepoint_init(proc_t *p, fasttrap_tracepoint_t *tp, uintptr_t pc,
    fasttrap_probe_type_t type __unused)
{
	uint32_t instr, v;

	if ((pc & (INSN_SIZE - 1)) != 0)
		return (-1);

	/*
	 * Read the instruction at the given address out of the process's
	 * address space. P_PR_LOCK protects it from concurrent debugger
	 * modification.
	 */
	if (uread(p, &instr, sizeof(instr), pc) != 0)
		return (-1);

	/*
	 * Reject instructions that cannot be safely instrumented or executed
	 * out-of-line (breakpoints, LL/SC atomics, FP condition branches).
	 */
	if ((instr & 0xffff8000u) == 0x002a0000u ||	/* break */
	    (instr & 0xfc000000u) == 0x20000000u ||	/* ll.{w,d}/sc.{w,d} */
	    (instr & 0xfc000000u) == 0x48000000u)	/* bceqz/bcnez */
		return (-1);

	tp->ftt_instr = instr;
	tp->ftt_type = FASTTRAP_T_COMMON;
	tp->ftt_rd = instr & 0x1fu;
	tp->ftt_rj = (instr >> 5) & 0x1fu;
	tp->ftt_dest = 0;

	if (instr == LA_NOP_INSN) {
		tp->ftt_type = FASTTRAP_T_NOP;
	} else if (instr == 0x00150004u) {
		/* or $a0, $zero, $zero (USDT is-enabled sentinel) */
		tp->ftt_type = FASTTRAP_T_CLR_A0;
	} else if ((instr & 0xffc003ffu) == 0x02c00063u) {
		/* addi.d $sp, $sp, si12 */
		tp->ftt_type = FASTTRAP_T_ADDI_SP;
		tp->ftt_dest = (uintptr_t)(int64_t)sext32((instr >> 10) & 0xfffu,
		    12);
	} else if ((instr & 0xfe000000u) == 0x18000000u) {
		/* pcaddi */
		tp->ftt_type = FASTTRAP_T_PCADDI;
		tp->ftt_dest = pc + ((int64_t)sext32((instr >> 5) & 0xfffffu,
		    20) << 2);
	} else if ((instr & 0xfe000000u) == 0x1a000000u) {
		/* pcalau12i */
		tp->ftt_type = FASTTRAP_T_PCALAU12I;
		tp->ftt_dest = (pc & ~0xfffULL) +
		    ((int64_t)sext32((instr >> 5) & 0xfffffu, 20) << 12);
	} else if ((instr & 0xfe000000u) == 0x1c000000u) {
		/* pcaddu12i */
		tp->ftt_type = FASTTRAP_T_PCADDU12I;
		tp->ftt_dest = pc + ((int64_t)sext32((instr >> 5) & 0xfffffu,
		    20) << 12);
	} else if ((instr & 0xfe000000u) == 0x1e000000u) {
		/* pcaddu18i */
		tp->ftt_type = FASTTRAP_T_PCADDU18I;
		tp->ftt_dest = pc + ((int64_t)sext32((instr >> 5) & 0xfffffu,
		    20) << 18);
	} else if ((instr & 0xfc000000u) == 0x50000000u) {
		/* b offs26 */
		tp->ftt_type = FASTTRAP_T_B;
		v = ((instr >> 10) & 0xffffu) | ((instr & 0x3ffu) << 16);
		tp->ftt_dest = pc + ((int64_t)sext32(v, 26) << 2);
	} else if ((instr & 0xfc000000u) == 0x54000000u) {
		/* bl offs26 */
		tp->ftt_type = FASTTRAP_T_BL;
		v = ((instr >> 10) & 0xffffu) | ((instr & 0x3ffu) << 16);
		tp->ftt_dest = pc + ((int64_t)sext32(v, 26) << 2);
	} else if ((instr & 0xfc000000u) == 0x4c000000u) {
		/* jirl rd, rj, offs16 (signed byte offset stored in ftt_dest) */
		tp->ftt_type = FASTTRAP_T_JIRL;
		tp->ftt_dest = (uintptr_t)((int64_t)sext32(
		    (instr >> 10) & 0xffffu, 16) << 2);
	} else if ((instr & 0xfc000000u) == 0x40000000u) {
		/* beqz rj, offs21 */
		tp->ftt_type = FASTTRAP_T_BEQZ;
		v = ((instr >> 10) & 0xffffu) | ((instr & 0x1fu) << 16);
		tp->ftt_dest = pc + ((int64_t)sext32(v, 21) << 2);
	} else if ((instr & 0xfc000000u) == 0x44000000u) {
		/* bnez rj, offs21 */
		tp->ftt_type = FASTTRAP_T_BNEZ;
		v = ((instr >> 10) & 0xffffu) | ((instr & 0x1fu) << 16);
		tp->ftt_dest = pc + ((int64_t)sext32(v, 21) << 2);
	} else {
		switch (instr & 0xfc000000u) {
		case 0x58000000u:	/* beq */
			tp->ftt_type = FASTTRAP_T_BEQ;
			break;
		case 0x5c000000u:	/* bne */
			tp->ftt_type = FASTTRAP_T_BNE;
			break;
		case 0x60000000u:	/* blt */
			tp->ftt_type = FASTTRAP_T_BLT;
			break;
		case 0x64000000u:	/* bge */
			tp->ftt_type = FASTTRAP_T_BGE;
			break;
		case 0x68000000u:	/* bltu */
			tp->ftt_type = FASTTRAP_T_BLTU;
			break;
		case 0x6c000000u:	/* bgeu */
			tp->ftt_type = FASTTRAP_T_BGEU;
			break;
		default:
			return (0);
		}
		tp->ftt_dest = pc + ((int64_t)sext32((instr >> 10) & 0xffffu,
		    16) << 2);
	}

	return (0);
}

static uint64_t
fasttrap_anarg(const struct trapframe *frame, int argno)
{
	uint64_t value;

	if (frame == NULL)
		return (0);

	if (argno < 8)
		return (frame->tf_a[argno]);

	DTRACE_CPUFLAG_SET(CPU_DTRACE_NOFAULT);
	value = dtrace_fuword64((void *)(frame->tf_sp +
	    (argno - 8) * sizeof(uint64_t)));
	DTRACE_CPUFLAG_CLEAR(CPU_DTRACE_NOFAULT | CPU_DTRACE_BADADDR);

	return (value);
}

uint64_t
fasttrap_pid_getarg(void *arg __unused, dtrace_id_t id __unused,
    void *parg __unused, int argno, int aframes __unused)
{

	return (fasttrap_anarg(curthread->td_frame, argno));
}

uint64_t
fasttrap_usdt_getarg(void *arg __unused, dtrace_id_t id __unused,
    void *parg __unused, int argno, int aframes __unused)
{

	return (fasttrap_anarg(curthread->td_frame, argno));
}

static void
fasttrap_usdt_args(fasttrap_probe_t *probe, const struct trapframe *frame,
    int argc, uintptr_t *argv)
{
	int i, x, cap = MIN(argc, probe->ftp_nargs);

	for (i = 0; i < cap; i++) {
		x = probe->ftp_argmap[i];
		argv[i] = fasttrap_anarg(frame, x);
	}

	for (; i < argc; i++)
		argv[i] = 0;
}

static void
fasttrap_return_common(struct trapframe *frame, uintptr_t pc, pid_t pid,
    uintptr_t new_pc)
{
	struct rm_priotracker tracker;
	fasttrap_tracepoint_t *tp;
	fasttrap_bucket_t *bucket;
	fasttrap_id_t *id;

	rm_rlock(&fasttrap_tp_lock, &tracker);
	bucket = &fasttrap_tpoints.fth_table[FASTTRAP_TPOINTS_INDEX(pid, pc)];

	for (tp = bucket->ftb_data; tp != NULL; tp = tp->ftt_next) {
		if (pid == tp->ftt_pid && pc == tp->ftt_pc &&
		    tp->ftt_proc->ftpc_acount != 0)
			break;
	}

	if (tp == NULL) {
		rm_runlock(&fasttrap_tp_lock, &tracker);
		return;
	}

	for (id = tp->ftt_retids; id != NULL; id = id->fti_next) {
		/* Skip function-local branches. */
		if ((new_pc - id->fti_probe->ftp_faddr) <
		    id->fti_probe->ftp_fsize)
			continue;

		dtrace_probe(id->fti_probe->ftp_id,
		    pc - id->fti_probe->ftp_faddr,
		    frame->tf_a[0], frame->tf_a[1], 0, 0);
	}
	rm_runlock(&fasttrap_tp_lock, &tracker);
}

int
fasttrap_pid_probe(struct trapframe *frame)
{
	struct rm_priotracker tracker;
	proc_t *p = curproc;
	uintptr_t pc, target;
	uintptr_t new_pc = 0;
	fasttrap_bucket_t *bucket;
	fasttrap_tracepoint_t *tp, tp_local;
	fasttrap_scrspace_t *scrspc;
	uint64_t rj, rd;
	pid_t pid;
	dtrace_icookie_t cookie;
	uint_t is_enabled = 0;

	pc = frame->tf_era;

	if (curthread->t_dtrace_step) {
		ASSERT(curthread->t_dtrace_on);
		fasttrap_sigtrap(p, curthread, pc);
		return (0);
	}

	curthread->t_dtrace_ft = 0;
	curthread->t_dtrace_pc = 0;
	curthread->t_dtrace_npc = 0;
	curthread->t_dtrace_scrpc = 0;
	curthread->t_dtrace_astpc = 0;

	rm_rlock(&fasttrap_tp_lock, &tracker);
	pid = p->p_pid;
	bucket = &fasttrap_tpoints.fth_table[FASTTRAP_TPOINTS_INDEX(pid, pc)];

	for (tp = bucket->ftb_data; tp != NULL; tp = tp->ftt_next) {
		if (pid == tp->ftt_pid && pc == tp->ftt_pc &&
		    tp->ftt_proc->ftpc_acount != 0)
			break;
	}

	if (tp == NULL) {
		rm_runlock(&fasttrap_tp_lock, &tracker);
		return (-1);
	}

	if (tp->ftt_ids != NULL) {
		fasttrap_id_t *id;

		for (id = tp->ftt_ids; id != NULL; id = id->fti_next) {
			fasttrap_probe_t *probe = id->fti_probe;

			if (id->fti_ptype == DTFTP_ENTRY) {
				cookie = dtrace_interrupt_disable();
				DTRACE_CPUFLAG_SET(CPU_DTRACE_ENTRY);
				dtrace_probe(probe->ftp_id, frame->tf_a[0],
				    frame->tf_a[1], frame->tf_a[2],
				    frame->tf_a[3], frame->tf_a[4]);
				DTRACE_CPUFLAG_CLEAR(CPU_DTRACE_ENTRY);
				dtrace_interrupt_enable(cookie);
			} else if (id->fti_ptype == DTFTP_IS_ENABLED) {
				is_enabled = 1;
			} else if (probe->ftp_argmap == NULL) {
				dtrace_probe(probe->ftp_id, frame->tf_a[0],
				    frame->tf_a[1], frame->tf_a[2],
				    frame->tf_a[3], frame->tf_a[4]);
			} else {
				uintptr_t t[5];

				fasttrap_usdt_args(probe, frame,
				    nitems(t), t);

				dtrace_probe(probe->ftp_id, t[0], t[1],
				    t[2], t[3], t[4]);
			}
		}
	}

	tp_local = *tp;
	rm_runlock(&fasttrap_tp_lock, &tracker);
	tp = &tp_local;

	if (is_enabled) {
		frame->tf_a[0] = 1;
		new_pc = pc + INSN_SIZE;
		goto done;
	}

	switch (tp->ftt_type) {
	case FASTTRAP_T_NOP:
		new_pc = pc + INSN_SIZE;
		break;
	case FASTTRAP_T_CLR_A0:
		frame->tf_a[0] = 0;
		new_pc = pc + INSN_SIZE;
		break;
	case FASTTRAP_T_ADDI_SP:
		frame->tf_sp += (int64_t)tp->ftt_dest;
		new_pc = pc + INSN_SIZE;
		break;
	case FASTTRAP_T_PCADDI:
	case FASTTRAP_T_PCALAU12I:
	case FASTTRAP_T_PCADDU12I:
	case FASTTRAP_T_PCADDU18I:
		fasttrap_setreg(frame, tp->ftt_rd, tp->ftt_dest);
		new_pc = pc + INSN_SIZE;
		break;
	case FASTTRAP_T_B:
		new_pc = tp->ftt_dest;
		break;
	case FASTTRAP_T_BL:
		frame->tf_ra = pc + INSN_SIZE;
		new_pc = tp->ftt_dest;
		break;
	case FASTTRAP_T_JIRL:
		target = fasttrap_getreg(frame, tp->ftt_rj) +
		    (int64_t)tp->ftt_dest;
		fasttrap_setreg(frame, tp->ftt_rd, pc + INSN_SIZE);
		new_pc = target;
		break;
	case FASTTRAP_T_BEQZ:
		new_pc = (fasttrap_getreg(frame, tp->ftt_rj) == 0) ?
		    tp->ftt_dest : pc + INSN_SIZE;
		break;
	case FASTTRAP_T_BNEZ:
		new_pc = (fasttrap_getreg(frame, tp->ftt_rj) != 0) ?
		    tp->ftt_dest : pc + INSN_SIZE;
		break;
	case FASTTRAP_T_BEQ:
	case FASTTRAP_T_BNE:
	case FASTTRAP_T_BLT:
	case FASTTRAP_T_BGE:
	case FASTTRAP_T_BLTU:
	case FASTTRAP_T_BGEU: {
		bool taken = false;

		rj = fasttrap_getreg(frame, tp->ftt_rj);
		rd = fasttrap_getreg(frame, tp->ftt_rd);
		switch (tp->ftt_type) {
		case FASTTRAP_T_BEQ:
			taken = (rj == rd);
			break;
		case FASTTRAP_T_BNE:
			taken = (rj != rd);
			break;
		case FASTTRAP_T_BLT:
			taken = ((int64_t)rj < (int64_t)rd);
			break;
		case FASTTRAP_T_BGE:
			taken = ((int64_t)rj >= (int64_t)rd);
			break;
		case FASTTRAP_T_BLTU:
			taken = (rj < rd);
			break;
		case FASTTRAP_T_BGEU:
			taken = (rj >= rd);
			break;
		}
		new_pc = taken ? tp->ftt_dest : pc + INSN_SIZE;
		break;
	}
	case FASTTRAP_T_COMMON: {
		uint32_t scratch[2];
		uintptr_t addr;

		scrspc = fasttrap_scraddr(curthread, tp->ftt_proc);
		if (scrspc == NULL) {
			fasttrap_sigtrap(p, curthread, pc);
			new_pc = pc;
			break;
		}

		addr = scrspc->ftss_addr;
		scratch[0] = tp->ftt_instr;
		scratch[1] = FASTTRAP_RET_INSTR;

		if (uwrite(p, scratch, sizeof(scratch), addr) != 0) {
			fasttrap_sigtrap(p, curthread, pc);
			new_pc = pc;
			break;
		}

		pmap_sync_icache(vmspace_pmap(p->p_vmspace), addr,
		    sizeof(scratch));

		curthread->t_dtrace_pc = pc;
		curthread->t_dtrace_npc = pc + INSN_SIZE;
		curthread->t_dtrace_scrpc = addr;
		curthread->t_dtrace_astpc = addr;
		curthread->t_dtrace_on = 1;
		curthread->t_dtrace_step = 1;
		curthread->t_dtrace_ret = (tp->ftt_retids != NULL);
		new_pc = addr;
		break;
	}
	default:
		panic("fasttrap: mishandled instruction type %u", tp->ftt_type);
	}

done:
	if (tp->ftt_retids != NULL && tp->ftt_type != FASTTRAP_T_COMMON) {
		frame->tf_era = pc;
		fasttrap_return_common(frame, pc, pid, new_pc);
	}

	frame->tf_era = new_pc;
	return (0);
}

int
fasttrap_return_probe(struct trapframe *frame)
{
	proc_t *p = curproc;
	uintptr_t pc, npc;
	uint8_t do_ret;

	if (curthread->t_dtrace_step == 0 ||
	    frame->tf_era != curthread->t_dtrace_astpc + INSN_SIZE)
		return (-1);

	pc = curthread->t_dtrace_pc;
	npc = curthread->t_dtrace_npc;
	do_ret = curthread->t_dtrace_ret;

	curthread->t_dtrace_ft = 0;
	curthread->t_dtrace_pc = 0;
	curthread->t_dtrace_npc = 0;
	curthread->t_dtrace_scrpc = 0;
	curthread->t_dtrace_astpc = 0;

	if (do_ret != 0) {
		frame->tf_era = pc;
		fasttrap_return_common(frame, pc, p->p_pid, npc);
	}

	frame->tf_era = npc;
	return (0);
}
