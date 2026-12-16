/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 *
 * LoongArch data-watchpoint debug facility (Phase 1: core).
 */
#ifndef	_MACHINE_WATCH_H_
#define	_MACHINE_WATCH_H_

#include <sys/_types.h>

/*
 * Number of hardware data-watchpoint slots tracked per thread.  Must match
 * LA_WATCH_SLOTS (the ptrace struct dbreg slot count) -- asserted in watch.c.
 */
#define	LA_WATCH_NSLOTS	8

/* One armed (or unused) watchpoint slot: address + DBnCTRL control word. */
struct la_watch_slot {
	__uint64_t	addr;		/* watched VA */
	__uint32_t	ctrl; /* DBnCTRL bits (CSR_DBC_*); 0 = unused */
	__uint32_t	_pad;
};

/* Per-thread desired watchpoint state, stored in struct mdthread. */
struct la_watch_image {
	struct la_watch_slot	slot[LA_WATCH_NSLOTS];
	__uint32_t		active_mask;	/* bit i set iff slot[i].ctrl != 0 */
	__uint32_t		_pad;
};

/* Kernel EXCCODE_WATCH reason flags returned by la_watch_kern_handler(). */
#define	LA_WATCH_TRAP_NONE	0
#define	LA_WATCH_TRAP_SSTEP	(1 << 0)	/* IB0 single-step */
#define	LA_WATCH_TRAP_HBREAK	(1 << 1)	/* IB1..IBn hw breakpoint */
#define	LA_WATCH_TRAP_DATA	(1 << 2)	/* DB0..DBn data watchpoint */

struct thread;
struct trapframe;

void	la_watch_init(void);
unsigned int la_watch_num_slots(void);
void	la_watch_load(struct thread *td);
void	la_watch_handler(struct thread *td, struct trapframe *frame);
int	la_watch_kern_handler(struct trapframe *frame);
void	la_watch_sync_kern(void);

#endif /* !_MACHINE_WATCH_H_ */
