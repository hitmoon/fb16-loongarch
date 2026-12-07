/*-
 * Copyright (c) 2016 Ruslan Bukin <br@bsdpad.com>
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

#ifndef	_MACHINE_SMP_H_
#define	_MACHINE_SMP_H_

#include <machine/pcb.h>

#define	IPI_AST		(1 << 0)
#define	IPI_PREEMPT	(1 << 1)
#define	IPI_RENDEZVOUS	(1 << 2)
#define	IPI_STOP	(1 << 3)
#define	IPI_STOP_HARD	(1 << 4)
#define	IPI_HARDCLOCK	(1 << 5)
#define	IPI_TLB		(1 << 6)

/* IPI used to wakeup AP, alias to IPI_AST */
#define	IPI_WAKEUP	IPI_AST

#define	INTR_IPI_COUNT	1

void ipi_all_but_self(u_int ipi);
void ipi_cpu(int cpu, u_int ipi);
void ipi_selected(cpuset_t cpus, u_int ipi);
uint32_t ipi_read_clear(int cpu);
void csr_mail_send(uint64_t data, int cpu, int mailbox);

/* SMP TLB shootdown op codes (stored in a shootdown request slot's op field). */
#define	LA_TLB_OP_PAGE		0
#define	LA_TLB_OP_RANGE		1
#define	LA_TLB_OP_ALL		2
#define	LA_TLB_OP_RELEASE	3

struct pmap;

/*
 * Synchronous TLB shootdown via IPIs: lock-free per-initiator request slots
 * with a per-target pending bitmap and ack scoreboard.  IE-off callers
 * trigger a lock-free asynchronous G=1 kernel TLB flush.
 */
void smp_targeted_tlb_shootdown(struct pmap *pmap, vm_offset_t addr1,
    vm_offset_t addr2, uint8_t op);

#endif /* !_MACHINE_SMP_H_ */
