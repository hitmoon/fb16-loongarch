/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

static unsigned long elf_hwcap;

static void
ifunc_init(const Elf_Auxinfo *aux)
{
	/* Digest the auxiliary vector. */
	for (; aux->a_type != AT_NULL; aux++) {
		switch (aux->a_type) {
		case AT_HWCAP:
			elf_hwcap = aux->a_un.a_val;
			break;
		}
	}
}

static void
crt1_handle_rela(const Elf_Rela *r)
{
	/*
	 * Pass elf_hwcap and zeros matching call_ifunc_resolver() in rtld's
	 * rtld_machdep.h and DEFINE_UIFUNC() in <machine/ifunc.h>.
	 */
	typedef Elf_Addr (*ifunc_resolver_t)(
	    unsigned long, unsigned long, unsigned long, unsigned long,
	    unsigned long, unsigned long, unsigned long, unsigned long);
	Elf_Addr *ptr, *where, target;

	switch (ELF_R_TYPE(r->r_info)) {
	case R_LARCH_IRELATIVE:
		ptr = (Elf_Addr *)r->r_addend;
		where = (Elf_Addr *)r->r_offset;
		target = ((ifunc_resolver_t)ptr)(elf_hwcap,
		    0, 0, 0, 0, 0, 0, 0);
		*where = target;
		break;
	}
}
