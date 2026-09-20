/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

static void
ifunc_init(const Elf_Auxinfo *aux __unused)
{
}

static void
crt1_handle_rela(const Elf_Rela *r)
{
	/*
	 * LoongArch ifunc resolvers take no arguments, matching the
	 * call_ifunc_resolver() convention in rtld's rtld_machdep.h.
	 */
	typedef Elf_Addr (*ifunc_resolver_t)(void);
	Elf_Addr *ptr, *where, target;

	switch (ELF_R_TYPE(r->r_info)) {
	case R_LARCH_IRELATIVE:
		ptr = (Elf_Addr *)r->r_addend;
		where = (Elf_Addr *)r->r_offset;
		target = ((ifunc_resolver_t)ptr)();
		*where = target;
		break;
	}
}
