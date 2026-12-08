/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2024 Mark Johnston <markj@FreeBSD.org>
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/sdt.h>

#include <vm/vm.h>
#include <vm/pmap.h>

#include <machine/atomic.h>
#include <machine/cpufunc.h>
#include <machine/loongarchreg.h>
#include <machine/stack.h>
#include <machine/vmparam.h>

#define	LA_B_INSN	0x50000000u
#define	LA_NOP_INSN	0x03400000u
#define	LA_B_MAX_OFF	(1LL << 27)

static void *
sdt_writable_addr(uintptr_t va)
{
	vm_paddr_t pa;

	if (!INKERNEL(va))
		return (NULL);
	pa = pmap_kextract((vm_offset_t)va);
	if (!PHYS_IN_DMAP(pa))
		return (NULL);

	return (PHYS_TO_DMAP(pa));
}

/*
 * Return true if we can overwrite a nop at "patchpoint" with a jump to the
 * target address.
 */
bool
sdt_tracepoint_valid(uintptr_t patchpoint, uintptr_t target)
{
	int64_t offset;

	if (sdt_writable_addr(patchpoint) == NULL)
		return (false);

	if (patchpoint == target ||
	    (patchpoint & (INSN_SIZE - 1)) != 0 ||
	    (target & (INSN_SIZE - 1)) != 0)
		return (false);

	offset = (int64_t)target - (int64_t)patchpoint;
	if (offset < -LA_B_MAX_OFF || offset >= LA_B_MAX_OFF)
		return (false);

	return (true);
}

/*
 * Overwrite the copy of _SDT_ASM_PATCH_INSTR at the tracepoint with a jump to
 * the target address.
 */
void
sdt_tracepoint_patch(uintptr_t patchpoint, uintptr_t target)
{
	void *addr;
	uint32_t imm, instr;

	KASSERT(sdt_tracepoint_valid(patchpoint, target),
	    ("%s: invalid tracepoint %#lx -> %#lx",
	    __func__, patchpoint, target));

	addr = sdt_writable_addr(patchpoint);
	if (addr == NULL)
		panic("%s: Unable to write new instruction at %#lx",
		    __func__, patchpoint);

	imm = (uint32_t)(((int64_t)target - (int64_t)patchpoint) >> 2);
	instr = LA_B_INSN | ((imm & 0xffffu) << 10) | ((imm >> 16) & 0x3ffu);

	*(volatile uint32_t *)addr = instr;
	mb();
	flush_icache();
}

/*
 * Overwrite the patchpoint with a nop instruction.
 */
void
sdt_tracepoint_restore(uintptr_t patchpoint)
{
	void *addr;

	addr = sdt_writable_addr(patchpoint);
	if (addr == NULL)
		panic("%s: Unable to write new instruction at %#lx",
		    __func__, patchpoint);

	*(volatile uint32_t *)addr = LA_NOP_INSN;
	mb();
	flush_icache();
}
