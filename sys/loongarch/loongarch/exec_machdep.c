/*-
 * Copyright (c) 2014 Andrew Turner
 * Copyright (c) 2015-2017 Ruslan Bukin <br@bsdpad.com>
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

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/exec.h>
#include <sys/imgact.h>
#include <sys/kdb.h>
#include <sys/kernel.h>
#include <sys/ktr.h>
#include <sys/limits.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/ptrace.h>
#include <sys/reg.h>
#include <sys/rwlock.h>
#include <sys/sched.h>
#include <sys/signalvar.h>
#include <sys/syscallsubr.h>
#include <sys/sysent.h>
#include <sys/sysproto.h>
#include <sys/ucontext.h>

#include <machine/cpu.h>
#include <machine/cpufunc.h>
#include <machine/elf.h>
#include <machine/fpe.h>
#include <machine/kdb.h>
#include <machine/md_var.h>
#include <machine/pcb.h>
#include <machine/pte.h>
#include <machine/loongarchreg.h>
#include <machine/trap.h>
#include <machine/watch.h>
#include <machine/vmparam.h>

#include <vm/vm.h>
#include <vm/vm_param.h>
#include <vm/pmap.h>
#include <vm/vm_map.h>

CTASSERT(PCB_FP_STARTED == LA_CSR_EUEN_FPE);
CTASSERT(PCB_FP_LSX_STARTED == LA_CSR_EUEN_SXE);
CTASSERT(PCB_FP_LASX_STARTED == LA_CSR_EUEN_ASXE);
CTASSERT(offsetof(struct pcb, pcb_onfault) < 2048);

static void get_fpcontext(struct thread *td, mcontext_t *mcp);
static void set_fpcontext(struct thread *td, mcontext_t *mcp);

int
fill_regs(struct thread *td, struct reg *regs)
{
	struct trapframe *frame;

	frame = td->td_frame;
	regs->r0 = frame->r0;
	regs->ra = frame->tf_ra;
	regs->tp = frame->tf_tp;
	regs->sp = frame->tf_sp;
	memcpy(regs->a, frame->tf_a, sizeof(regs->a));
	memcpy(regs->t, frame->tf_t, sizeof(regs->t));
	regs->r21 = frame->r21;
	regs->fp = frame->tf_fp;
	memcpy(regs->s, frame->tf_s, sizeof(regs->s));
	regs->era = frame->tf_era;
	regs->prmd = frame->tf_prmd;

	return (0);
}

int
set_regs(struct thread *td, struct reg *regs)
{
	struct trapframe *frame;

	frame = td->td_frame;
	frame->r0 = regs->r0;
	frame->tf_ra = regs->ra;
	frame->tf_tp = regs->tp;
	frame->tf_sp = regs->sp;
	memcpy(frame->tf_a, regs->a, sizeof(frame->tf_a));
	memcpy(frame->tf_t, regs->t, sizeof(frame->tf_t));
	frame->r21 = regs->r21;
	frame->tf_fp = regs->fp;
	memcpy(frame->tf_s, regs->s, sizeof(frame->tf_s));
	frame->tf_era = regs->era;

	return (0);
}

int
fill_fpregs(struct thread *td, struct fpreg *regs)
{
	struct pcb *pcb;
	int i;

	pcb = td->td_pcb;
	if ((pcb->pcb_fpflags & PCB_FP_STARTED) != 0) {
		if (td == curthread) {
			critical_enter();
			fpe_state_save(td);
			critical_exit();
		}
		for (i = 0; i < 32; i++)
			regs->fpr[i] = pcb->pcb_vregs[i][0];
		regs->fcc = pcb->pcb_fcc;
		regs->fcsr = (uint32_t)pcb->pcb_fcsr0;
	} else
		memset(regs, 0, sizeof(*regs));

	return (0);
}

int
set_fpregs(struct thread *td, struct fpreg *regs)
{
	struct pcb *pcb;
	int i;

	pcb = td->td_pcb;
	critical_enter();
	if (td == curthread &&
	    (pcb->pcb_fpflags & (PCB_FP_LSX_STARTED | PCB_FP_LASX_STARTED)) != 0)
		fpe_state_save(td);
	for (i = 0; i < 32; i++)
		pcb->pcb_vregs[i][0] = regs->fpr[i];
	pcb->pcb_fcc = regs->fcc;
	pcb->pcb_fcsr0 = regs->fcsr;
	pcb->pcb_fpflags |= PCB_FP_STARTED;
	if (td == curthread)
		fpe_state_load(td);
	critical_exit();

	return (0);
}

int
fill_dbregs(struct thread *td, struct dbreg *regs)
{
	struct la_watch_image *img = &td->td_md.md_watch;
	unsigned i, nslots;

	nslots = la_watch_num_slots();
	memset(regs, 0, sizeof(*regs));
	regs->db_revision = 1;
	regs->db_nslots = nslots;
	for (i = 0; i < nslots; i++) {
		if ((img->active_mask & (1u << i)) != 0) {
			regs->db_slots[i].db_addr = img->slot[i].addr;
			regs->db_slots[i].db_ctrl = img->slot[i].ctrl;
		}
	}
	return (0);
}

int
set_dbregs(struct thread *td, struct dbreg *regs)
{
	struct la_watch_image *img = &td->td_md.md_watch;
	uint64_t addr, ctrl;
	uint32_t mask;
	unsigned i, nslots;

	nslots = la_watch_num_slots();

	/*
	 * Validate each requested slot.  ptrace may only arm user-mode
	 * (PLV3) watchpoints on user addresses; strip everything else.
	 */
	for (i = 0; i < LA_WATCH_SLOTS; i++) {
		ctrl = regs->db_slots[i].db_ctrl;
		if (ctrl == 0)
			continue;		/* slot unused */

		if (i >= nslots)
			return (EINVAL);

		addr = regs->db_slots[i].db_addr;
		if (addr >= VM_MAXUSER_ADDRESS)
			return (EINVAL);

		/* Keep only load/store/size, and force PLV3-only. */
		ctrl &= LA_CSR_DBC_LOADEN | LA_CSR_DBC_STOREEN | LA_CSR_DBC_SIZE_MASK;
		ctrl |= LA_CSR_DBC_PLV3;
		if ((ctrl & (LA_CSR_DBC_LOADEN | LA_CSR_DBC_STOREEN)) == 0)
			return (EINVAL);

		regs->db_slots[i].db_addr = addr;
		regs->db_slots[i].db_ctrl = ctrl;
	}

	/* Commit the image. */
	mask = 0;

	for (i = 0; i < LA_WATCH_SLOTS; i++) {
		if (i < nslots && regs->db_slots[i].db_ctrl != 0) {
			img->slot[i].addr = regs->db_slots[i].db_addr;
			img->slot[i].ctrl = regs->db_slots[i].db_ctrl;
			mask |= (1u << i);
		} else {
			img->slot[i].addr = 0;
			img->slot[i].ctrl = 0;
		}
	}
	img->active_mask = mask;

	/* Reload the hardware now if the target is the current thread. */
	if (td == curthread) {
		register_t intr;

		intr = intr_disable();
		la_watch_load(td);
		intr_restore(intr);
	}

	return (0);
}

int
exec_setregs(struct thread *td, struct image_params *imgp, uintptr_t stack)
{
	struct trapframe *tf;
	struct pcb *pcb;

	tf = td->td_frame;
	pcb = td->td_pcb;

	memset(tf, 0, sizeof(struct trapframe));

	tf->tf_a[0] = stack;
	tf->tf_sp = STACKALIGN(stack);
	tf->tf_era = imgp->entry_addr;
	tf->tf_ra = imgp->entry_addr;
	tf->tf_prmd |= LA_CSR_PRMD_PIE; /* Enable interrupts. */
	tf->tf_prmd |= LA_PLV_USER << LA_CSR_PRMD_PPLV_SHIFT; /* User mode. */
	tf->tf_prmd |= LA_CSR_PRMD_PWE; /* Enable watchpoints in user mode. */

	/* Exec drops any inherited watchpoints. */
	td->td_md.md_watch.active_mask = 0;
	td->td_md.md_ss_active = 0;
	if (td == curthread) {
		register_t intr;

		intr = intr_disable();
		la_watch_load(td);
		intr_restore(intr);
	}

	if ((pcb->pcb_fpflags & (PCB_FP_STARTED | PCB_FP_LSX_STARTED |
	    PCB_FP_LASX_STARTED)) != 0) {
		pcb->pcb_fpflags &= ~(PCB_FP_STARTED | PCB_FP_LSX_STARTED |
		    PCB_FP_LASX_STARTED);
		critical_enter();
		fpe_state_load(td);
		critical_exit();
	}

	return (0);
}

/* Sanity check these are the same size, they will be memcpy'd to and from */

CTASSERT(sizeof(((struct trapframe *)0)->tf_a) ==
    sizeof((struct gpregs *)0)->gp_a);
CTASSERT(sizeof(((struct trapframe *)0)->tf_s) ==
    sizeof((struct gpregs *)0)->gp_s);
CTASSERT(sizeof(((struct trapframe *)0)->tf_t) ==
    sizeof((struct gpregs *)0)->gp_t);
CTASSERT(sizeof(((struct trapframe *)0)->tf_a) ==
    sizeof((struct reg *)0)->a);
CTASSERT(sizeof(((struct trapframe *)0)->tf_s) ==
    sizeof((struct reg *)0)->s);
CTASSERT(sizeof(((struct trapframe *)0)->tf_t) ==
    sizeof((struct reg *)0)->t);

int
get_mcontext(struct thread *td, mcontext_t *mcp, int clear_ret)
{
	struct trapframe *tf = td->td_frame;

	mcp->mc_gpregs.r0 = tf->r0;
	mcp->mc_gpregs.ra = tf->tf_ra;
	mcp->mc_gpregs.tp = tf->tf_tp;
	mcp->mc_gpregs.sp = tf->tf_sp;
	memcpy(mcp->mc_gpregs.gp_a, tf->tf_a, sizeof(mcp->mc_gpregs.gp_a));
	memcpy(mcp->mc_gpregs.gp_t, tf->tf_t, sizeof(mcp->mc_gpregs.gp_t));
	mcp->mc_gpregs.r21 = tf->r21;
	mcp->mc_gpregs.fp = tf->tf_fp;
	memcpy(mcp->mc_gpregs.gp_s, tf->tf_s, sizeof(mcp->mc_gpregs.gp_s));

	if (clear_ret & GET_MC_CLEAR_RET) {
		mcp->mc_gpregs.gp_a[0] = 0;
		mcp->mc_gpregs.gp_t[0] = 0; /* clear syscall error */
	}

	mcp->mc_gpregs.gp_era = tf->tf_era;
	mcp->mc_gpregs.gp_prmd = tf->tf_prmd;
	if (td->td_md.md_ss_active != 0)
		mcp->mc_flags |= _MC_SINGLE_STEP;
	else
		mcp->mc_flags &= ~_MC_SINGLE_STEP;
	get_fpcontext(td, mcp);

	return (0);
}

int
set_mcontext(struct thread *td, mcontext_t *mcp)
{
	struct trapframe *tf;

	tf = td->td_frame;

	/*
	 * PRMD supplies the privilege level and the interrupt/watchpoint
	 * state for the ertn return to user mode.  PPLV must remain PLV3 and
	 * PIE/PWE must match the current values; changing PIE would return to
	 * user mode with interrupts disabled and changing PWE would bypass
	 * watchpoints.
	 */
	if ((mcp->mc_gpregs.gp_prmd & LA_CSR_PRMD_PPLV_MASK) != LA_PLV_USER ||
	    (mcp->mc_gpregs.gp_prmd ^ tf->tf_prmd) != 0)
		return (EINVAL);

	if ((mcp->mc_flags & _MC_FP_SIMD) != 0) {
		if (mcp->mc_simd.d_size != sizeof(mcp->mc_simd))
			return (EINVAL);
		if (mcp->mc_simd.d_magic == LOONGARCH_SIMD_MAGIC_LASX) {
			if ((elf_hwcap & LA_HWCAP_LASX) == 0)
				return (EINVAL);
		} else if (mcp->mc_simd.d_magic == LOONGARCH_SIMD_MAGIC_LSX) {
			if ((elf_hwcap & LA_HWCAP_LSX) == 0)
				return (EINVAL);
		} else {
			return (EINVAL);
		}
	}

	tf->r0 = mcp->mc_gpregs.r0;
	tf->tf_ra = mcp->mc_gpregs.ra;
	/*
	 * Do not restore tf_tp: tp holds the current thread's TLS base
	 * pointer and must not be overwritten by setcontext/swapcontext.
	 */
	tf->tf_sp = mcp->mc_gpregs.sp;
	memcpy(tf->tf_a, mcp->mc_gpregs.gp_a, sizeof(tf->tf_a));
	memcpy(tf->tf_t, mcp->mc_gpregs.gp_t, sizeof(tf->tf_t));
	tf->r21 = mcp->mc_gpregs.r21;
	tf->tf_fp = mcp->mc_gpregs.fp;
	memcpy(tf->tf_s, mcp->mc_gpregs.gp_s, sizeof(tf->tf_s));

	tf->tf_era = mcp->mc_gpregs.gp_era;
	tf->tf_prmd = mcp->mc_gpregs.gp_prmd;
	set_fpcontext(td, mcp);

	if ((mcp->mc_flags & _MC_SINGLE_STEP) != 0) {
		register_t intr;

		intr = intr_disable();
		td->td_md.md_ss_addr = tf->tf_era;
		td->td_md.md_ss_active = 1;
		if (td == curthread)
			la_watch_load(td);
		intr_restore(intr);
	} else if (td->td_md.md_ss_active != 0) {
		register_t intr;

		intr = intr_disable();
		td->td_md.md_ss_active = 0;
		if (td == curthread)
			la_watch_load(td);
		intr_restore(intr);
	}

	return (0);
}

static void
get_fpcontext(struct thread *td, mcontext_t *mcp)
{
	struct pcb *pcb;
	int i;

	pcb = td->td_pcb;
	memset(&mcp->mc_simd, 0, sizeof(mcp->mc_simd));
	mcp->mc_flags &= ~_MC_FP_SIMD;
	if ((pcb->pcb_fpflags & PCB_FP_STARTED) != 0) {
		KASSERT((pcb->pcb_fpflags & ~(PCB_FP_USERMASK |
		    PCB_FP_LSX_STARTED | PCB_FP_LASX_STARTED)) == 0,
		    ("Non-userspace FPE flags set in get_fpcontext"));
		if (td == curthread) {
			critical_enter();
			fpe_state_save(td);
			critical_exit();
		}
		for (i = 0; i < 32; i++)
			mcp->mc_fpregs.fp_regs[i] = pcb->pcb_vregs[i][0];
		mcp->mc_fpregs.fp_fcsr = pcb->pcb_fcsr0;
		mcp->mc_fpregs.fcc = pcb->pcb_fcc;
		mcp->mc_fpregs.fp_flags = pcb->pcb_fpflags;
		mcp->mc_flags |= _MC_FP_VALID;
		if ((pcb->pcb_fpflags & (PCB_FP_LSX_STARTED |
		    PCB_FP_LASX_STARTED)) != 0) {
			size_t vlen;

			if ((pcb->pcb_fpflags & PCB_FP_LASX_STARTED) != 0) {
				mcp->mc_simd.d_magic =
				    LOONGARCH_SIMD_MAGIC_LASX;
				vlen = 32;
			} else {
				mcp->mc_simd.d_magic =
				    LOONGARCH_SIMD_MAGIC_LSX;
				vlen = 16;
			}
			mcp->mc_simd.d_size = sizeof(mcp->mc_simd);
			for (i = 0; i < 32; i++)
				memcpy(mcp->mc_simd.d_regs[i],
				    pcb->pcb_vregs[i], vlen);
			mcp->mc_flags |= _MC_FP_SIMD;
		}
	}
}

static void
set_fpcontext(struct thread *td, mcontext_t *mcp)
{
	struct pcb *pcb;
	int i;

	pcb = td->td_pcb;
	critical_enter();

	if ((mcp->mc_flags & _MC_FP_VALID) != 0) {
		for (i = 0; i < 32; i++) {
			pcb->pcb_vregs[i][0] = mcp->mc_fpregs.fp_regs[i];
			pcb->pcb_vregs[i][1] = 0;
			pcb->pcb_vregs[i][2] = 0;
			pcb->pcb_vregs[i][3] = 0;
		}
		pcb->pcb_fcsr0 = mcp->mc_fpregs.fp_fcsr;
		pcb->pcb_fcc = mcp->mc_fpregs.fcc;
		pcb->pcb_fpflags =
		    mcp->mc_fpregs.fp_flags & PCB_FP_USERMASK;
	} else {
		pcb->pcb_fpflags &= ~(PCB_FP_STARTED |
		    PCB_FP_LSX_STARTED | PCB_FP_LASX_STARTED);
	}
	if ((mcp->mc_flags & _MC_FP_SIMD) != 0) {
		if ((pcb->pcb_fpflags & PCB_FP_STARTED) == 0) {
			pcb->pcb_fcsr0 = 0;
			pcb->pcb_fcc = 0;
		}
		if (mcp->mc_simd.d_magic == LOONGARCH_SIMD_MAGIC_LASX) {
			for (i = 0; i < 32; i++)
				memcpy(pcb->pcb_vregs[i],
				    mcp->mc_simd.d_regs[i], 32);
			pcb->pcb_fpflags |= PCB_FP_STARTED |
			    PCB_FP_LSX_STARTED | PCB_FP_LASX_STARTED;
		} else {
			for (i = 0; i < 32; i++) {
				memcpy(pcb->pcb_vregs[i],
				    mcp->mc_simd.d_regs[i], 16);
				pcb->pcb_vregs[i][2] = 0;
				pcb->pcb_vregs[i][3] = 0;
			}
			pcb->pcb_fpflags |=
			    PCB_FP_STARTED | PCB_FP_LSX_STARTED;
		}
	}
	if (td == curthread)
		fpe_state_load(td);

	critical_exit();
}

int
sys_sigreturn(struct thread *td, struct sigreturn_args *uap)
{
	ucontext_t uc;
	int error;

	if (copyin(uap->sigcntxp, &uc, sizeof(uc)))
		return (EFAULT);

	error = set_mcontext(td, &uc.uc_mcontext);
	if (error != 0)
		return (error);

	/* Restore signal mask. */
	kern_sigprocmask(td, SIG_SETMASK, &uc.uc_sigmask, NULL, 0);

	return (EJUSTRETURN);
}

void
sendsig(sig_t catcher, ksiginfo_t *ksi, sigset_t *mask)
{
	struct sigframe *fp, frame;
	struct sysentvec *sysent;
	struct trapframe *tf;
	struct sigacts *psp;
	struct thread *td;
	struct proc *p;
	int onstack;
	int sig;

	td = curthread;
	p = td->td_proc;
	PROC_LOCK_ASSERT(p, MA_OWNED);

	sig = ksi->ksi_signo;
	psp = p->p_sigacts;
	mtx_assert(&psp->ps_mtx, MA_OWNED);

	tf = td->td_frame;
	onstack = sigonstack(tf->tf_sp);

	CTR4(KTR_SIG, "sendsig: td=%p (%s) catcher=%p sig=%d", td, p->p_comm,
	    catcher, sig);

	/* Allocate and validate space for the signal handler context. */
	if ((td->td_pflags & TDP_ALTSTACK) != 0 && !onstack &&
	    SIGISMEMBER(psp->ps_sigonstack, sig)) {
		fp = (struct sigframe *)((uintptr_t)td->td_sigstk.ss_sp +
		    td->td_sigstk.ss_size);
	} else {
		fp = (struct sigframe *)td->td_frame->tf_sp;
	}

	/* Make room, keeping the stack aligned */
	fp--;
	fp = (struct sigframe *)STACKALIGN(fp);

	/* Fill in the frame to copy out */
	bzero(&frame, sizeof(frame));
	get_mcontext(td, &frame.sf_uc.uc_mcontext, 0);
	frame.sf_si = ksi->ksi_info;
	frame.sf_uc.uc_sigmask = *mask;
	frame.sf_uc.uc_stack = td->td_sigstk;
	frame.sf_uc.uc_stack.ss_flags = (td->td_pflags & TDP_ALTSTACK) != 0 ?
	    (onstack ? SS_ONSTACK : 0) : SS_DISABLE;
	mtx_unlock(&psp->ps_mtx);
	PROC_UNLOCK(td->td_proc);

	/* Copy the sigframe out to the user's stack. */
	if (copyout(&frame, fp, sizeof(*fp)) != 0) {
		/* Process has trashed its stack. Kill it. */
		CTR2(KTR_SIG, "sendsig: sigexit td=%p fp=%p", td, fp);
		PROC_LOCK(p);
		sigexit(td, SIGILL);
	}

	/* Do not single-step through the signal handler. */
	if (td->td_md.md_ss_active != 0) {
		register_t intr;

		intr = intr_disable();
		td->td_md.md_ss_active = 0;
		la_watch_load(td);
		intr_restore(intr);
	}

	tf->tf_a[0] = sig;
	tf->tf_a[1] = (register_t)&fp->sf_si;
	tf->tf_a[2] = (register_t)&fp->sf_uc;

	tf->tf_sp = (register_t)fp;

	sysent = p->p_sysent;
	if (PROC_HAS_SHP(p))
		tf->tf_ra = (register_t)PROC_SIGCODE(p);
	else
		tf->tf_ra = (register_t)(PROC_PS_STRINGS(p) -
		    *(sysent->sv_szsigcode));

	tf->tf_era = (register_t)catcher;

	CTR3(KTR_SIG, "sendsig: return td=%p pc=%#x sp=%#x", td, tf->tf_era,
	    tf->tf_sp);

	PROC_LOCK(p);
	mtx_lock(&psp->ps_mtx);
}
