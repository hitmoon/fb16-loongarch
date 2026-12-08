/*-
 * Copyright (c) 2015 The FreeBSD Foundation
 *
 * This software was developed by Semihalf under
 * the sponsorship of the FreeBSD Foundation.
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
 * ARE DISCLAIMED. IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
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
#include <sys/proc.h>
#include <vm/vm.h>
#include <vm/pmap.h>
#include <vm/vm_map.h>

#ifdef KDB
#include <sys/kdb.h>
#endif

#include <ddb/ddb.h>
#include <ddb/db_variables.h>

#include <machine/atomic.h>
#include <machine/cpu.h>
#include <machine/pcb.h>
#include <machine/stack.h>
#include <machine/vmparam.h>

CTASSERT(offsetof(struct pcb, s[8]) == offsetof(struct trapframe, s[8]));

static int
db_frame(struct db_variable *vp, db_expr_t *valuep, int op)
{
	uintptr_t offset;
	long *reg;

	offset = (uintptr_t)vp->valuep;
	if (kdb_thread != curthread) {
		if (kdb_thrctx == NULL ||
		    offset >= offsetof(struct trapframe, tf_crmd)) {
			if (op == DB_VAR_GET)
				*valuep = 0;
			return (0);
		}
		reg = (long *)((uintptr_t)kdb_thrctx + offset);
	} else {
		if (kdb_frame == NULL)
			return (0);
		reg = (long *)((uintptr_t)kdb_frame + offset);
	}

	if (op == DB_VAR_GET)
		*valuep = *reg;
	else if (offset != 0)
		*reg = *valuep;
	return (1);
}

#define DB_OFFSET(x)	(db_expr_t *)offsetof(struct trapframe, x)
struct db_variable db_regs[] = {
	{ "r0",		DB_OFFSET(r0),	db_frame },
	{ "ra",		DB_OFFSET(ra),	db_frame },
	{ "tp",		DB_OFFSET(tp),	db_frame },
	{ "sp",		DB_OFFSET(sp),	db_frame },
	{ "a0",		DB_OFFSET(a[0]),	db_frame },
	{ "a1",		DB_OFFSET(a[1]),	db_frame },
	{ "a2",		DB_OFFSET(a[2]),	db_frame },
	{ "a3",		DB_OFFSET(a[3]),	db_frame },
	{ "a4",		DB_OFFSET(a[4]),	db_frame },
	{ "a5",		DB_OFFSET(a[5]),	db_frame },
	{ "a6",		DB_OFFSET(a[6]),	db_frame },
	{ "a7",		DB_OFFSET(a[7]),	db_frame },
	{ "t0",		DB_OFFSET(t[0]),	db_frame },
	{ "t1",		DB_OFFSET(t[1]),	db_frame },
	{ "t2",		DB_OFFSET(t[2]),	db_frame },
	{ "t3",		DB_OFFSET(t[3]),	db_frame },
	{ "t4",		DB_OFFSET(t[4]),	db_frame },
	{ "t5",		DB_OFFSET(t[5]),	db_frame },
	{ "t6",		DB_OFFSET(t[6]),	db_frame },
	{ "t7",		DB_OFFSET(t[7]),	db_frame },
	{ "t8",		DB_OFFSET(t[8]),	db_frame },
	{ "r21",	DB_OFFSET(r21),	db_frame },
	{ "fp",		DB_OFFSET(fp),	db_frame },
	{ "s0",		DB_OFFSET(s[0]),	db_frame },
	{ "s1",		DB_OFFSET(s[1]),	db_frame },
	{ "s2",		DB_OFFSET(s[2]),	db_frame },
	{ "s3",		DB_OFFSET(s[3]),	db_frame },
	{ "s4",		DB_OFFSET(s[4]),	db_frame },
	{ "s5",		DB_OFFSET(s[5]),	db_frame },
	{ "s6",		DB_OFFSET(s[6]),	db_frame },
	{ "s7",		DB_OFFSET(s[7]),	db_frame },
	{ "s8",		DB_OFFSET(s[8]),	db_frame },
	{ "crmd",	DB_OFFSET(tf_crmd),	db_frame },
	{ "prmd",	DB_OFFSET(tf_prmd),	db_frame },
	{ "euen",	DB_OFFSET(tf_euen),	db_frame },
	{ "misc",	DB_OFFSET(tf_misc),	db_frame },
	{ "ecfg",	DB_OFFSET(tf_ecfg),	db_frame },
	{ "estat",	DB_OFFSET(tf_estat),	db_frame },
	{ "era",	DB_OFFSET(tf_era),	db_frame },
	{ "badvaddr",	DB_OFFSET(tf_badvaddr),	db_frame },
};

struct db_variable *db_eregs = db_regs + nitems(db_regs);

void
db_show_mdpcpu(struct pcpu *pc)
{
	db_printf("curpmap      = %p\n", pc->pc_curpmap);
	db_printf("pending_ipis = %x\n", pc->pc_pending_ipis);
	db_printf("kernel_sp    = 0x%lx\n", pc->pc_kernel_sp);
	db_printf("asid_value   = 0x%lx\n", pc->pc_asid_value);
	db_printf("asid_mask    = 0x%x\n", pc->pc_asid_mask);
	db_printf("acpi_id      = %u\n", pc->pc_acpi_id);
	db_printf("watch_armed  = 0x%x\n", pc->pc_watch_armed);
}

/*
 * Read bytes from kernel address space for debugger.
 */
int
db_read_bytes(vm_offset_t addr, size_t size, char *data)
{
	jmp_buf jb;
	void *prev_jb;
	const char *src;
	uint64_t tmp64;
	uint32_t tmp32;
	uint16_t tmp16;
	int ret;

	prev_jb = kdb_jmpbuf(jb);
	ret = setjmp(jb);

	if (ret == 0) {
		src = (const char *)addr;

		/*
		 * Perform a native-sized memory access, if possible. This
		 * enables reading from MMIO devices that don't support single
		 * byte access.
		 */
		if (size == 8 && (addr & 7) == 0) {
			tmp64 = *((const volatile uint64_t *)(const void *)src);
			src = (const char *)&tmp64;
		} else if (size == 4 && (addr & 3) == 0) {
			tmp32 = *((const volatile uint32_t *)(const void *)src);
			src = (const char *)&tmp32;
		} else if (size == 2 && (addr & 1) == 0) {
			tmp16 = *((const volatile uint16_t *)(const void *)src);
			src = (const char *)&tmp16;
		}
		while (size-- > 0)
			*data++ = *src++;
	}
	(void)kdb_jmpbuf(prev_jb);

	return (ret);
}

/*
 * Write bytes to kernel address space for debugger.
 */
int
db_write_bytes(vm_offset_t addr, size_t size, char *data)
{
	jmp_buf jb;
	void *prev_jb;
	char *dst;
	uint64_t tmp64;
	uint32_t tmp32;
	uint16_t tmp16;
	int ret;

	prev_jb = kdb_jmpbuf(jb);
	ret = setjmp(jb);
	if (ret == 0) {
		dst = (char *)addr;

		/*
		 * Perform a native-sized memory access, if possible. This
		 * enables writing to MMIO devices that don't support single
		 * byte access.
		 */
		if (size == 8 && (addr & 7) == 0) {
			memcpy(&tmp64, data, sizeof(tmp64));
			*((volatile uint64_t *)(void *)dst) = tmp64;
		} else if (size == 4 && (addr & 3) == 0) {
			memcpy(&tmp32, data, sizeof(tmp32));
			*((volatile uint32_t *)(void *)dst) = tmp32;
		} else if (size == 2 && (addr & 1) == 0) {
			memcpy(&tmp16, data, sizeof(tmp16));
			*((volatile uint16_t *)(void *)dst) = tmp16;
		} else {
			while (size-- > 0)
				*dst++ = *data++;
		}

		mb();
		/* Invalidate I-cache */
		flush_icache();
	}
	(void)kdb_jmpbuf(prev_jb);

	return (ret);
}
