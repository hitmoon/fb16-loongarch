/*-
 * Copyright (c) 2015 The FreeBSD Foundation
 * Copyright (c) 2016 Ruslan Bukin <br@bsdpad.com>
 * All rights reserved.
 *
 * Portions of this software were developed by Andrew Turner under
 * sponsorship from the FreeBSD Foundation.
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

#include "opt_kstack_pages.h"
#include "opt_platform.h"
#include "opt_acpi.h"

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/cpu.h>
#include <sys/cpuset.h>
#include <sys/kernel.h>
#include <sys/ktr.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/pcpu.h>
#include <sys/proc.h>
#include <sys/kdb.h>
#include <sys/sched.h>
#include <sys/smp.h>

#include <vm/vm.h>
#include <vm/pmap.h>
#include <vm/vm_extern.h>
#include <vm/vm_kern.h>
#include <vm/vm_map.h>

#include <machine/intr.h>
#include <machine/machdep.h>
#include <machine/cpufunc.h>
#include <machine/smp.h>
#include <machine/tlb.h>
#include <machine/vmparam.h>
#include <machine/watch.h>

#ifdef FDT
#include <dev/ofw/openfirm.h>
#include <dev/ofw/ofw_cpu.h>
#endif

#define	MP_BOOTSTACK_SIZE	(kstack_pages * PAGE_SIZE)

uint32_t __loongarch_boot_ap[MAXCPU];

static enum {
	CPUS_UNKNOWN,
#ifdef FDT
	CPUS_FDT,
#endif
#ifdef DEV_ACPI
	CPUS_ACPI,
#endif
} cpu_enum_method;

static int ipi_handler(void *);

extern uint32_t boot_cpu;
extern cpuset_t all_cpus;
extern void cpu_exception_handler(void);

#ifdef INVARIANTS
static uint32_t cpu_reg[MAXCPU][2];
#endif

void mpentry(u_long cpuid);
void init_secondary(uint32_t);

static struct mtx ap_boot_mtx;

/* Stacks for AP initialization, discarded once idle threads are started. */
void *bootstack;
static void *bootstacks[MAXCPU];

/* Count of started APs, used to synchronize access to bootstack. */
static volatile int aps_started;

/* Set to 1 once we're ready to let the APs out of the pen. */
static volatile int aps_ready;

/*
 * SMP TLB shootdown state: lock-free per-initiator request slots paired with
 * per-target pending bitmaps and cacheline-isolated ack scoreboards.
 *
 * IE-on path: inside critical_enter(), the initiator writes its request into
 * la_tlb_req[self], stores req->gen + mb() before setting its bit in each
 * target's pending_from bitmap, issues mb() before ipi_selected() so an
 * in-flight ipi_handler() cannot consume IPI_TLB before observing the bit,
 * flushes locally if active, and spins on la_tlb_ack[cpu].gen[self] == mygen
 * followed by atomic_thread_fence_acq().  Because the slot is never reused
 * before all targets ack, targets read la_tlb_req[i] lock-free in parallel.
 * IE remains enabled while spinning so cross-initiated IPI_TLB requests from
 * other CPUs are still serviced without deadlock.
 *
 * IE-off path: callers with interrupts disabled cannot spin-wait for acks
 * (they cannot service incoming IPI_TLB requests).  Only kernel_pmap is
 * permitted (immortal pmap with no page reuse racing ahead of remote flush);
 * the initiator sets la_tlb_target[cpu].flush_gtrue = 1 lock-free instead of
 * touching la_tlb_req[self], avoiding any slot corruption if an IE-off path
 * ever nests or interrupts an active IE-on shootdown on the same CPU.
 */
struct la_tlb_req {
	pmap_t		pmap;
	uint64_t	addr1;
	uint64_t	addr2;
	uint64_t	pm_gen;		/* pmap->pm_tlb_gen captured at post */
	volatile uint64_t gen;		/* initiator's monotonic sequence */
	uint8_t		op;		/* LA_TLB_OP_* */
} __aligned(CACHE_LINE_SIZE);

struct la_tlb_target {
	volatile uint64_t pending_from;	/* bit i: initiator i posted sync req */
	volatile uint32_t flush_gtrue;	/* nonzero: IE-off kernel G=1 flush */
} __aligned(CACHE_LINE_SIZE);

struct la_tlb_ack {
	volatile uint64_t gen[MAXCPU];	/* last acked req->gen per initiator */
} __aligned(CACHE_LINE_SIZE);

_Static_assert(MAXCPU <= 64,
    "la_tlb_target.pending_from is a 64-bit bitmap");

static struct la_tlb_req la_tlb_req[MAXCPU];
static struct la_tlb_target la_tlb_target[MAXCPU];
static struct la_tlb_ack la_tlb_ack[MAXCPU];

/* Temporary variables for init_secondary()  */
void *dpcpu[MAXCPU - 1];

static void
release_aps(void *dummy __unused)
{
	int i;

	if (mp_ncpus == 1)
		return;

	/*
	 * Enable IOCSR IPI delivery and clear any stale pending state before
	 * unmasking IRQ_IPI in ECFG.  Clearing with EN non-zero ensures the
	 * IPI controller deasserts any stale CPU IRQ line on warm reboot.
	 */
	la_iocsr_write32(0xffffffff, LA_IOCSR_IPI_EN);
	la_iocsr_write32(0xffffffff, LA_IOCSR_IPI_CLEAR);
	wbflush();

	/* Setup the IPI handler */
	cpuic_setup_ipi(ipi_handler);

	atomic_store_rel_int(&aps_ready, 1);

	/*
	 * APs busy-wait on aps_ready in init_secondary(), so no IPI is needed
	 * to release them.  (They can't take an IPI yet anyway: mpentry leaves
	 * CRMD.IE=0 and their IPI isn't armed until later in init_secondary.)
	 */
	printf("Release APs\n");

	for (i = 0; i < 2000; i++) {
		if (atomic_load_acq_int(&smp_started))
			return;
		DELAY(1000);
	}

	printf("APs not started\n");
}
SYSINIT(start_aps, SI_SUB_SMP, SI_ORDER_FIRST, release_aps, NULL);

void
init_secondary(uint32_t cpuid)
{
	struct pcpu *pcpup;

	if (cpuid < boot_cpu)
		cpuid += mp_maxid + 1;
	cpuid -= boot_cpu;

	/* Setup the pcpu pointer */
	pcpup = &__pcpu[cpuid];
	__asm __volatile("move $r21, %0" :: "r"(pcpup));

	la_csr_write64((uint64_t)pcpup, PERCPU_BASE_KSAVE);

	/* cpu identify */
	la_cpu_probe(cpuid);
	/* Configure per-CPU CSRs: ASID and page table walker. */
	asid_init(cpuid);
	pt_walker_init(cpuid);

	/* eentry */
	la_csr_write64((uint64_t)cpu_exception_handler, LA_CSR_EENTRY);

	/* No printf can be called before while loop exit
		pc_curthread is NULL !!!
	 */

	/* Signal the BSP and spin until it has released all APs.  Busy-wait */
	atomic_add_int(&aps_started, 1);
	while (!atomic_load_int(&aps_ready))
		cpu_spinwait();

	/*
	 * Enable IOCSR IPI delivery and clear any stale pending state with
	 * EN non-zero so the IPI controller deasserts any stale CPU IRQ line
	 * inherited across a warm reboot.  ECFG unmasking of IRQ_IPI is done
	 * by cpuic_init_secondary() below.
	 */
	la_iocsr_write32(0xffffffff, LA_IOCSR_IPI_EN);
	la_iocsr_write32(0xffffffff, LA_IOCSR_IPI_CLEAR);
	wbflush();

	/* Initialize curthread */
	KASSERT(PCPU_GET(idlethread) != NULL, ("no idle thread"));
	pcpup->pc_curthread = pcpup->pc_idlethread;
	sched_init_ap();

	/* Initialize per-CPU EIOINTC routing */
	eiointc_init_cpu();

	/*
	 * Initialize per-CPU interrupt state for the root PIC.
	 * This re-enables any interrupts that were set up on the BSP.
	 */
	intr_pic_init_secondary();

#ifndef EARLY_AP_STARTUP
	/* Start per-CPU event timers. */
	cpu_initclocks_ap();
#endif

	/* Activate this cpu in the kernel pmap. */
	CPU_SET_ATOMIC(cpuid, &kernel_pmap->pm_active);

	/* Activate process 0's pmap. */
	pmap_activate_boot(vmspace_pmap(proc0.p_vmspace));

	mtx_lock_spin(&ap_boot_mtx);

	atomic_add_rel_32(&smp_cpus, 1);

	if (smp_cpus == mp_ncpus) {
		/* enable IPI's, tlb shootdown, freezes etc */
		atomic_store_rel_int(&smp_started, 1);
	}

	mtx_unlock_spin(&ap_boot_mtx);

	if (bootverbose)
		printf("Secondary CPU %u fully online\n", cpuid);

	sched_ap_entry();

	panic("scheduler returned us to init_secondary");
	/* NOTREACHED */
}

static void
smp_after_idle_runnable(void *arg __unused)
{
	int cpu;

	if (mp_ncpus == 1)
		return;

	KASSERT(smp_started != 0, ("%s: SMP not started yet", __func__));

	/*
	 * Wait for all APs to handle an interrupt.  After that, we know that
	 * the APs have entered the scheduler at least once, so the boot stacks
	 * are safe to free.
	 */
	smp_rendezvous(smp_no_rendezvous_barrier, NULL,
	    smp_no_rendezvous_barrier, NULL);

	for (cpu = 1; cpu <= mp_maxid; cpu++) {
		if (bootstacks[cpu] != NULL)
			kmem_free(bootstacks[cpu], MP_BOOTSTACK_SIZE);
	}
}
SYSINIT(smp_after_idle_runnable, SI_SUB_SMP, SI_ORDER_ANY,
    smp_after_idle_runnable, NULL);

#define	LA_TLB_PAIR_SIZE	((uint64_t)PAGE_SIZE << 1)
#define	LA_TLB_RANGE_MAX_PAIRS	64

/*
 * Perform the local TLB invalidation described by (pmap, op, addr1, addr2)
 * and advance cpu_tlb_gen[cpuid] when appropriate.
 */
static void
la_tlb_local_flush(pmap_t pmap, uint8_t op, uint64_t addr1, uint64_t addr2,
    uint64_t gen)
{
	uint32_t asid;
	uint64_t va;

	if (pmap == kernel_pmap) {
		asid = la_csr_read32(LA_CSR_ASID) & LA_CSR_ASID_ASID;
		switch (op) {
		case LA_TLB_OP_PAGE:
			invtlb(INVTLB_ADDR_GTRUE_OR_ASID, asid,
			    addr1 & ~(LA_TLB_PAIR_SIZE - 1));
			break;
		case LA_TLB_OP_RANGE:
			va = addr1 & ~(LA_TLB_PAIR_SIZE - 1);
			if (addr2 > va &&
			    (addr2 - va) > LA_TLB_RANGE_MAX_PAIRS *
			    LA_TLB_PAIR_SIZE) {
				invtlb_all(INVTLB_CURRENT_GTRUE);
			} else {
				for (; va < addr2; va += LA_TLB_PAIR_SIZE)
					invtlb(INVTLB_ADDR_GTRUE_OR_ASID, asid,
					    va);
			}
			break;
		default:
			/*
			 * Empty kernel L3 slots preserve PTE_G (V=0, P=0, G=1)
			 * so all kernel TLB entries have TLB.G == 1; flushing
			 * G=1 entries preserves user ASID TLBs.
			 */
			invtlb_all(INVTLB_CURRENT_GTRUE);
			break;
		}
	} else {
		register_t intr;
		int cpuid;
		bool full_flush;

		intr = intr_disable();
		cpuid = PCPU_GET(cpuid);

		/*
		 * Flush the target pmap's entries only if its ASID belongs to
		 * the current ASID generation on this CPU; an expired ASID
		 * number may have been recycled to another live process after
		 * wraparound, and its old entries were already evicted by
		 * flush_tlb_user().
		 */
		if (pmap_asid_valid(pmap, cpuid)) {
			asid = pmap_get_asid(pmap, cpuid);
			full_flush = false;
			switch (op) {
			case LA_TLB_OP_PAGE:
				invtlb(INVTLB_ADDR_GFALSE_AND_ASID,
				    asid, addr1 & ~(LA_TLB_PAIR_SIZE - 1));
				break;
			case LA_TLB_OP_RANGE:
				va = addr1 & ~(LA_TLB_PAIR_SIZE - 1);
				if (addr2 > va && (addr2 - va) <=
				    LA_TLB_RANGE_MAX_PAIRS *
				    LA_TLB_PAIR_SIZE) {
					for (; va < addr2;
					    va += LA_TLB_PAIR_SIZE)
						invtlb(
						    INVTLB_ADDR_GFALSE_AND_ASID,
						    asid, va);
				} else if (addr2 > va) {
					invtlb(INVTLB_GFALSE_AND_ASID, asid, 0);
					full_flush = true;
				}
				break;
			case LA_TLB_OP_RELEASE:
			default:
				invtlb(INVTLB_GFALSE_AND_ASID, asid, 0);
				full_flush = true;
				break;
			}
			/*
			 * Only a whole-ASID flush validates skipping ahead
			 * past missed generations; a partial page/range flush
			 * may only advance cpu_tlb_gen when it is the exact
			 * next generation (+1), preserving the gap so
			 * pmap_activate_sw() flushes the whole ASID on entry.
			 */
			if (gen != 0) {
				if (full_flush) {
					if (gen > pmap->cpu_tlb_gen[cpuid])
						pmap->cpu_tlb_gen[cpuid] = gen;
				} else if (pmap->cpu_tlb_gen[cpuid] + 1 ==
				    gen) {
					pmap->cpu_tlb_gen[cpuid] = gen;
				}
			}
		}

		if (op == LA_TLB_OP_RELEASE ||
		    (PCPU_GET(curpmap) == pmap &&
		    curthread->td_proc != NULL &&
		    curthread->td_proc->p_vmspace != NULL &&
		    vmspace_pmap(curthread->td_proc->p_vmspace) != pmap))
			pmap_deactivate_lazy(pmap, cpuid);

		intr_restore(intr);
	}
}

/*
 * Synchronous TLB shootdown via lock-free per-initiator request slots and a
 * per-target bitmap + ack scoreboard.
 *
 * IE-on path: inside critical_enter(), fill la_tlb_req[self], store the
 * sequence number with mb() before setting each target's pending_from bit,
 * issue mb() before ipi_selected(), flush locally if active, and spin-wait
 * for every target's ack followed by an acquire fence.  IE stays enabled
 * while spinning so incoming IPI_TLB requests are serviced without deadlock.
 *
 * IE-off path: cannot spin for acks; post a lock-free asynchronous G=1
 * kernel flush request (flush_gtrue) to each target and flush locally.
 */
void
smp_targeted_tlb_shootdown(pmap_t pmap, vm_offset_t addr1, vm_offset_t addr2,
    uint8_t op)
{
	struct la_tlb_req *req;
	cpuset_t mask;
	uint64_t gen, mygen;
	int cpu, self;
	bool local_active;

	if (kdb_active || KERNEL_PANICKED() || !smp_started) {
		la_tlb_local_flush(pmap, op, addr1, addr2, 0);
		return;
	}

	/*
	 * Pin to the current CPU before sampling cpuid and before any
	 * per-initiator shootdown state is indexed by self.
	 */
	critical_enter();
	self = PCPU_GET(cpuid);

	/*
	 * Order prior PTE/directory stores and pm_tlb_gen bump before reading
	 * pmap->pm_active, pairing with CPU_SET_ATOMIC(&pmap->pm_active) +
	 * mb() before reading pm_tlb_gen in pmap_activate_sw() (Dekker).
	 */
	if (pmap == kernel_pmap) {
		gen = 0;
		mb();
	} else {
		/* amadd_db.d provides full before-and-after barrier ordering. */
		gen = atomic_fetchadd_64(&pmap->pm_tlb_gen, 1) + 1;
	}
	mask = pmap->pm_active;
	local_active = (pmap == kernel_pmap) || CPU_ISSET(self, &mask);
	CPU_CLR(self, &mask);
	if (CPU_EMPTY(&mask)) {
		if (local_active)
			la_tlb_local_flush(pmap, op, addr1, addr2, gen);
		critical_exit();
		return;
	}

	if ((la_csr_read32(LA_CSR_CRMD) & LA_CSR_CRMD_IE) != 0) {
		req = &la_tlb_req[self];
		mygen = req->gen + 1;
		req->pmap = pmap;
		req->addr1 = addr1;
		req->addr2 = addr2;
		req->pm_gen = gen;
		req->op = op;
		atomic_store_64(&req->gen, mygen);
		/*
		 * atomic_set_64 uses amor_db.d and ipi_selected() writes
		 * pc_pending_ipis with amor_db.w + fence(), ordering
		 * req fields/gen and pending_from before any target doorbell.
		 */
		CPU_FOREACH_ISSET(cpu, &mask)
			atomic_set_64(&la_tlb_target[cpu].pending_from,
			    1UL << self);

		ipi_selected(mask, IPI_TLB);
		if (local_active)
			la_tlb_local_flush(pmap, op, addr1, addr2, gen);

		TLB_DBG("TLB shootdown: cpu%d sync wait mask=%#lx "
		    "op=%d va=%#lx\n",
		    self, (u_long)mask.__bits[0], op, (u_long)addr1);
		CPU_FOREACH_ISSET(cpu, &mask) {
			while (atomic_load_64(&la_tlb_ack[cpu].gen[self]) !=
			    mygen)
				cpu_spinwait();
		}
		atomic_thread_fence_acq();
	} else {
		/*
		 * Interrupts disabled: cannot spin-wait for remote acks.
		 * Only kernel_pmap (immortal, no page freeing behind an
		 * in-flight shootdown) is safe on this fire-and-forget path.
		 */
		KASSERT(pmap == kernel_pmap,
		    ("IE-off TLB shootdown posted for non-kernel pmap %p",
		    pmap));
		CPU_FOREACH_ISSET(cpu, &mask)
			atomic_store_32(&la_tlb_target[cpu].flush_gtrue, 1);
		mb();

		ipi_selected(mask, IPI_TLB);
		la_tlb_local_flush(pmap, op, addr1, addr2, 0);
	}
	critical_exit();
}

/*
 * IPI_TLB handler: drain lock-free per-initiator requests in parallel across
 * targets, then service any pending asynchronous IE-off kernel G=1 flush.
 */
static void
la_invlop_handler(void)
{
	struct la_tlb_req *req;
	uint64_t from, reqgen;
	int self, i;

	self = PCPU_GET(cpuid);

	/*
	 * Atomically swap out the pending_from bitmap first, then execute mb()
	 * before loading req->gen/fields so any request whose pending bit was
	 * observed sees the latest slot contents.  A late poster arriving after
	 * the swap re-sets its bit, and its IPI doorbell fence ensures another
	 * IPI_TLB or loop iteration picks it up.  Pass req->pm_gen into
	 * la_tlb_local_flush() so partial flushes strictly preserve +1
	 * contiguous cpu_tlb_gen advancement.
	 */
	from = atomic_readandclear_64(&la_tlb_target[self].pending_from);
	if (from != 0) {
		/* amswap_db.d already provides full barrier ordering. */
		while (from != 0) {
			i = ffsl(from) - 1;
			from &= ~(1UL << i);
			req = &la_tlb_req[i];
			reqgen = atomic_load_64(&req->gen);
			la_tlb_local_flush(req->pmap, req->op,
			    req->addr1, req->addr2, req->pm_gen);
			atomic_store_rel_64(&la_tlb_ack[self].gen[i], reqgen);
		}
	}

	/*
	 * Fast-path load avoids an unconditional RMW atomic on normal IE-on
	 * shootdowns; since this runs with IE=0 and only self clears it,
	 * flush_gtrue cannot transition 1->0 before atomic_readandclear_32.
	 */
	if (__predict_false(
	    atomic_load_32(&la_tlb_target[self].flush_gtrue) != 0)) {
		(void)atomic_readandclear_32(&la_tlb_target[self].flush_gtrue);
		invtlb_all(INVTLB_CURRENT_GTRUE);
	}
}

static int
ipi_handler(void *arg)
{
	u_int ipi_bitmap;
	u_int cpu, ipi;
	int bit;

	cpu = PCPU_GET(cpuid);

	for (;;) {
		/* amswap_db.w provides full barrier ordering around draining. */
		ipi_bitmap = atomic_readandclear_int(PCPU_PTR(pending_ipis));

		if (ipi_bitmap == 0) {
			/*
			 * Clear the hardware IPI status.  Without this
			 * the interrupt line stays asserted and the CPU
			 * would re-enter the handler immediately on ertn.
			 */
			ipi_read_clear(cpu);
			/*
			 * Re-check after clearing: an IPI may have arrived
			 * between the readandclear and the ipi_read_clear.
			 * Its hardware status was just cleared so the
			 * interrupt will not re-fire — we must process it
			 * here to avoid losing it.
			 */
			if (atomic_load_int(PCPU_PTR(pending_ipis)) == 0)
				return (FILTER_HANDLED);
			continue;
		}

		while ((bit = ffs(ipi_bitmap))) {
			bit = (bit - 1);
			ipi = (1 << bit);
			ipi_bitmap &= ~ipi;

			switch (ipi) {
			case IPI_AST:
				CTR0(KTR_SMP, "IPI_AST");
				break;
			case IPI_PREEMPT:
				CTR1(KTR_SMP, "%s: IPI_PREEMPT", __func__);
				sched_preempt(curthread);
				break;
			case IPI_RENDEZVOUS:
				CTR0(KTR_SMP, "IPI_RENDEZVOUS");
				smp_rendezvous_action();
				break;
			case IPI_STOP:
			case IPI_STOP_HARD:
				CTR0(KTR_SMP, (ipi == IPI_STOP) ? "IPI_STOP" :
				    "IPI_STOP_HARD");
				savectx(&stoppcbs[cpu]);

				/* Indicate we are stopped */
				CPU_SET_ATOMIC(cpu, &stopped_cpus);

				/* Wait for restart */
				while (!CPU_ISSET(cpu, &started_cpus))
					cpu_spinwait();

				CPU_CLR_ATOMIC(cpu, &started_cpus);
				CPU_CLR_ATOMIC(cpu, &stopped_cpus);
				CTR0(KTR_SMP, "IPI_STOP (restart)");

				/*
				 * The kernel debugger might have set a
				 * breakpoint or watchpoint, so flush the
				 * instruction cache and sync debug CSRs.
				 */
				la_watch_sync_kern();
				flush_icache();
				break;
			case IPI_HARDCLOCK:
				CTR1(KTR_SMP, "%s: IPI_HARDCLOCK", __func__);
				hardclockintr();
				break;
			case IPI_TLB:
				CTR1(KTR_SMP, "%s: IPI_TLB", __func__);
				la_invlop_handler();
				break;
			default:
				panic("Unknown IPI %#0x on cpu %d",
				    ipi, curcpu);
			}
		}

		/*
		 * Clear hardware IPI status.  An IPI that arrived
		 * during processing set pc_pending_ipis but its
		 * hardware status is cleared here.  Re-check to avoid
		 * losing it.
		 */
		ipi_read_clear(cpu);

		if (atomic_load_int(PCPU_PTR(pending_ipis)) == 0)
			return (FILTER_HANDLED);
	}
}

struct cpu_group *
cpu_topo(void)
{
#ifdef DEV_ACPI
	struct cpu_group *root, *pkgs, *cores, *cur_core;
	uint32_t cpu_pkg[MAXCPU], cpu_core[MAXCPU];
	uint32_t pkg_ids[MAXCPU], core_ids[MAXCPU];
	cpuset_t pkg_masks[MAXCPU], core_masks[MAXCPU];
	int pkg_ncores[MAXCPU];
	int npkgs, ncores, cpu, p, c, cnt;
	bool has_smt, is_thread;

	if (mp_ncpus <= 1 || cpu_enum_method != CPUS_ACPI)
		return (smp_topo_none());

	npkgs = 0;
	ncores = 0;
	has_smt = false;
	CPU_FOREACH(cpu) {
		if (!loongarch_acpi_pptt_cpu_topo(
		    pcpu_find(cpu)->pc_acpi_id, &cpu_pkg[cpu], &cpu_core[cpu],
		    &is_thread))
			return (smp_topo_none());

		for (p = 0; p < npkgs; p++) {
			if (pkg_ids[p] == cpu_pkg[cpu])
				break;
		}
		if (p == npkgs) {
			pkg_ids[npkgs] = cpu_pkg[cpu];
			CPU_ZERO(&pkg_masks[npkgs]);
			pkg_ncores[npkgs] = 0;
			npkgs++;
		}
		CPU_SET(cpu, &pkg_masks[p]);

		for (c = 0; c < ncores; c++) {
			if (core_ids[c] == cpu_core[cpu])
				break;
		}
		if (c == ncores) {
			core_ids[ncores] = cpu_core[cpu];
			CPU_ZERO(&core_masks[ncores]);
			pkg_ncores[p]++;
			ncores++;
		}
		CPU_SET(cpu, &core_masks[c]);
		if (CPU_COUNT(&core_masks[c]) > 1)
			has_smt = true;
	}

	if (npkgs == 1 && !has_smt)
		return (smp_topo_none());

	root = smp_topo_alloc(1 + npkgs + (has_smt ? ncores : 0));
	pkgs = root + 1;
	cores = pkgs + npkgs;

	root->cg_parent = NULL;
	root->cg_child = pkgs;
	root->cg_children = npkgs;
	root->cg_level = CG_SHARE_NONE;
	root->cg_flags = 0;
	CPU_COPY(&all_cpus, &root->cg_mask);
	root->cg_count = mp_ncpus;

	cur_core = cores;
	for (p = 0; p < npkgs; p++) {
		pkgs[p].cg_parent = root;
		pkgs[p].cg_level = CG_SHARE_L3;
		pkgs[p].cg_flags = 0;
		CPU_COPY(&pkg_masks[p], &pkgs[p].cg_mask);
		pkgs[p].cg_count = CPU_COUNT(&pkg_masks[p]);
		if (has_smt) {
			pkgs[p].cg_child = cur_core;
			pkgs[p].cg_children = pkg_ncores[p];
			for (c = 0; c < ncores; c++) {
				if (!CPU_OVERLAP(&pkg_masks[p],
				    &core_masks[c]))
					continue;
				cnt = CPU_COUNT(&core_masks[c]);
				cur_core->cg_parent = &pkgs[p];
				cur_core->cg_child = NULL;
				cur_core->cg_children = 0;
				CPU_COPY(&core_masks[c], &cur_core->cg_mask);
				cur_core->cg_count = cnt;
				cur_core->cg_level = cnt > 1 ? CG_SHARE_L1 :
				    CG_SHARE_NONE;
				cur_core->cg_flags = cnt > 1 ? CG_FLAG_SMT : 0;
				cur_core++;
			}
		} else {
			pkgs[p].cg_child = NULL;
			pkgs[p].cg_children = 0;
		}
	}

	return (root);
#else
	return (smp_topo_none());
#endif
}

/* Determine if we running MP machine */
int
cpu_mp_probe(void)
{

	return (mp_ncpus > 1);
}

#ifdef FDT
static bool
cpu_init_fdt(u_int id, phandle_t node, u_int addr_size, pcell_t *reg)
{
	struct pcpu *pcpup;
	u_int cpuid;
	uint64_t reg_data;
	int naps;
	uint64_t addr;

	KASSERT(id < MAXCPU, ("Too many CPUs"));

	KASSERT(addr_size == 1 || addr_size == 2, ("Invalid register size"));
#ifdef INVARIANTS
	cpu_reg[id][0] = reg[0];
	if (addr_size == 2)
		cpu_reg[id][1] = reg[1];
#endif

	reg_data = reg[0];
	if (addr_size == 2) {
		reg_data <<= 32;
		reg_data |= reg[1];
	}

	cpuid = (u_int)reg_data;

	KASSERT(cpuid < MAXCPU, ("Too many cpus."));

	/* We are already running on this cpu */
	if (cpuid == boot_cpu)
		return (true);

	/*
	 * Rotate the CPU IDs to put the boot CPU as CPU 0.
	 * We keep the other CPUs ordered.
	 */
	if (cpuid < boot_cpu)
		cpuid += mp_maxid + 1;
	cpuid -= boot_cpu;

	/* Check if we are able to start this cpu */
	if (cpuid > mp_maxid)
		return (false);

	pcpup = &__pcpu[cpuid];
	pcpu_init(pcpup, cpuid, sizeof(struct pcpu));

	dpcpu[cpuid - 1] = kmem_malloc(DPCPU_SIZE, M_WAITOK | M_ZERO);
	dpcpu_init(dpcpu[cpuid - 1], cpuid);

	bootstacks[cpuid] = kmem_malloc(MP_BOOTSTACK_SIZE, M_WAITOK | M_ZERO);

	naps = atomic_load_int(&aps_started);
	bootstack = (char *)bootstacks[cpuid] + MP_BOOTSTACK_SIZE;

	if (bootverbose)
		printf("Starting CPU %u\n", cpuid);

	addr = pmap_extract(pmap_kernel(), (vm_offset_t)mpentry);
	printf("secondary cpu entry: %p\n", (void*)addr);
	/*
	 * Address the AP by its hardware id (the raw FDT reg value in
	 * reg_data), not the renumbered 0-based cpuid: csr_mail_send targets a
	 * physical CPU, and the AP side (locore.S mpentry) indexes
	 * __loongarch_boot_ap by LA_CSR_CPUID == reg_data.  ipi_cpu() takes the
	 * 0-based cpuid (it indexes cpuid_to_pcpu[]), so it keeps cpuid.
	 */
	csr_mail_send(addr, (u_int)reg_data, 0);
	ipi_cpu(cpuid, IPI_WAKEUP);

	atomic_store_32(&__loongarch_boot_ap[(u_int)reg_data], 1);

	/* Wait for the AP to switch to its boot stack. */
	while (atomic_load_int(&aps_started) < naps + 1)
		cpu_spinwait();

	CPU_SET(cpuid, &all_cpus);

	return (true);
}
#endif

#ifdef DEV_ACPI
/*
 * ACPI twin of cpu_init_fdt: start one AP identified by its hardware core id
 * (the MADT CORE_PIC CoreId, == LA_CSR_CPUID).  The AP is woken the same way as
 * on FDT (csr_mail_send of the mpentry address + IPI); only the enumeration
 * source differs.
 */
static bool
cpu_init_acpi(u_int coreid, u_int acpi_id)
{
	struct pcpu *pcpup;
	u_int cpuid;
	int naps;
	uint64_t addr;

	if (coreid == boot_cpu) {
		__pcpu[0].pc_acpi_id = acpi_id;
		return (true);
	}

	cpuid = coreid;
	if (cpuid < boot_cpu)
		cpuid += mp_maxid + 1;
	cpuid -= boot_cpu;

	if (cpuid > mp_maxid)
		return (false);

	pcpup = &__pcpu[cpuid];
	pcpu_init(pcpup, cpuid, sizeof(struct pcpu));
	pcpup->pc_acpi_id = acpi_id;

	dpcpu[cpuid - 1] = kmem_malloc(DPCPU_SIZE, M_WAITOK | M_ZERO);
	dpcpu_init(dpcpu[cpuid - 1], cpuid);

	bootstacks[cpuid] = kmem_malloc(MP_BOOTSTACK_SIZE, M_WAITOK | M_ZERO);

	naps = atomic_load_int(&aps_started);
	bootstack = (char *)bootstacks[cpuid] + MP_BOOTSTACK_SIZE;

	if (bootverbose)
		printf("Starting CPU %u\n", cpuid);

	addr = pmap_extract(pmap_kernel(), (vm_offset_t)mpentry);
	csr_mail_send(0, coreid, 0);
	csr_mail_send(addr, coreid, 0);
	ipi_write_action(coreid, IPI_WAKEUP);

	atomic_store_32(&__loongarch_boot_ap[coreid], 1);

	/* Wait for the AP to switch to its boot stack. */
	while (atomic_load_int(&aps_started) < naps + 1)
		cpu_spinwait();

	/*
	 * Mark the AP present: CPU_ABSENT() tests all_cpus, and without this
	 * cpu_initclocks_ap()->hardclock_sync() panics "Absent CPU N" on every
	 * AP (concurrent panics garble the console).  Matches cpu_init_fdt().
	 */
	CPU_SET(cpuid, &all_cpus);

	return (true);
}
#endif

/* Initialize and fire up non-boot processors */
void
cpu_mp_start(void)
{
	mtx_init(&ap_boot_mtx, "ap boot", NULL, MTX_SPIN);

	CPU_SET(boot_cpu, &all_cpus);

#ifdef DEV_ACPI
	/*
	 * On ACPI/3A6000: enable all IOCSR IPI vectors and the extended I/O
	 * interrupt controller before waking the APs.  Firmware on QEMU leaves
	 * these enabled (and its FDT eioic driver attaches), but on 3A6000 they
	 * are masked and the eioic driver never attaches, so do it here.
	 */
	la_iocsr_write32(0xffffffff, LA_IOCSR_IPI_EN);
	/*
	 * EXTIOI was already enabled + the EIOINTC router programmed once
	 * in eioic_attach() (BUS_PASS_INTERRUPT, before device probe).
	 * Do NOT re-enable here: eiointc_enable_extioi() resets the global
	 * ROUTE to 0, creating a window where all device interrupts are
	 * dropped.  eiointc_enable() is called only on the first CPU of
	 * each node.
	 */
#endif

	switch(cpu_enum_method) {
#ifdef FDT
	case CPUS_FDT:
		ofw_cpu_early_foreach(cpu_init_fdt, true);
		break;
#endif
#ifdef DEV_ACPI
	case CPUS_ACPI:
		loongarch_acpi_madt_foreach_cpu(cpu_init_acpi);
		break;
#endif
	case CPUS_UNKNOWN:
		break;
	}
}

/* Introduce rest of cores to the world */
void
cpu_mp_announce(void)
{
	u_int cpu;

	CPU_FOREACH(cpu) {
		/* Already announced. */
		if (cpu == 0)
			continue;

		la_cpu_report(cpu);
	}
}

void
cpu_mp_setmaxid(void)
{
	int cores;
	int maxcpus = MAXCPU;

	/*
	 * Honor the kern.maxcpus loader tunable to limit the number of CPUs
	 * brought online (for SMP debugging).  Without this, all cores found in
	 * the MADT/FDT are started regardless.
	 */
	TUNABLE_INT_FETCH("kern.maxcpus", &maxcpus);
	if (maxcpus < 1)
		maxcpus = 1;

#ifdef DEV_ACPI
	if (loongarch_efi_acpi_rsdp() != 0) {
		cores = loongarch_acpi_madt_cpu_count();
		if (cores > 0) {
			cores = MIN(cores, MAXCPU);
			cores = MIN(cores, maxcpus);
			if (bootverbose)
				printf("Found %d CPUs in the MADT\n", cores);
			mp_ncpus = cores;
			mp_maxid = cores - 1;
			cpu_enum_method = CPUS_ACPI;
		} else {
			if (bootverbose)
				printf("No CPUs in MADT, limiting to 1 core\n");
			mp_ncpus = 1;
			mp_maxid = 0;
		}
	} else
#endif
#ifdef FDT
	{
		cores = ofw_cpu_early_foreach(NULL, true);
		if (cores > 0) {
			cores = MIN(cores, MAXCPU);
			cores = MIN(cores, maxcpus);
			if (bootverbose)
				printf("Found %d CPUs in the device "
				    "tree\n", cores);
			mp_ncpus = cores;
			mp_maxid = cores - 1;
			cpu_enum_method = CPUS_FDT;
		} else {
			if (bootverbose)
				printf("No CPU data, limiting to 1 core\n");
			mp_ncpus = 1;
			mp_maxid = 0;
		}
	}
#else
	{
		if (bootverbose)
			printf("No CPU data, limiting to 1 core\n");
		mp_ncpus = 1;
		mp_maxid = 0;
	}
#endif

	if (TUNABLE_INT_FETCH("hw.ncpu", &cores)) {
		if (cores > 0 && cores < mp_ncpus) {
			mp_ncpus = cores;
			mp_maxid = cores - 1;
		}
	}
}
