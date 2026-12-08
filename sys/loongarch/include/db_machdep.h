/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2024 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#ifndef	_MACHINE_DB_MACHDEP_H_
#define	_MACHINE_DB_MACHDEP_H_

#include <machine/loongarchreg.h>
#include <machine/frame.h>
#include <machine/trap.h>
#include <machine/watch.h>

#define	T_BREAKPOINT	(EXCCODE_BP)
#define	T_WATCHPOINT	(EXCCODE_WATCH)

#define	HAS_HW_BREAKPOINT
#define	NHBREAKPOINTS	4

typedef vm_offset_t	db_addr_t;
typedef long		db_expr_t;

#define	PC_REGS()	((db_addr_t)kdb_frame->tf_era)

/*
 * LoongArch 'break 0' instruction: 0x002a0000
 * Format: 0000 0000 0010 1010 0000 0000 0000 0000
 *   bits[31:26] = 0b000000
 *   bits[25:21] = 0b00000
 *   bits[20:10] = 0b0101010000
 *   bits[9:5]   = 0b00000
 *   bits[4:0]   = break code (0 for `break 0`)
 */
#define	BKPT_INST	(0x002a0000)
#define	BKPT_SIZE	(INSN_SIZE)		/* Always 4 bytes */
#define	BKPT_SET(inst)	(BKPT_INST)

/*
 * LoongArch has no compressed instructions, skip is always +4.
 */
#define	BKPT_SKIP do {						\
	kdb_frame->tf_era += BKPT_SIZE;				\
} while (0)

#define	db_clear_single_step	kdb_cpu_clear_singlestep
#define	db_set_single_step	kdb_cpu_set_singlestep

#define	IS_BREAKPOINT_TRAP(type, code)	\
	((type) == T_BREAKPOINT ||	\
	 ((type) == T_WATCHPOINT && ((code) & LA_WATCH_TRAP_HBREAK) != 0))
#define	IS_WATCHPOINT_TRAP(type, code)	\
	((type) == T_WATCHPOINT && ((code) & LA_WATCH_TRAP_DATA) != 0)
#define	IS_SSTEP_TRAP(type, code)	\
	((type) == T_WATCHPOINT && ((code) & LA_WATCH_TRAP_SSTEP) != 0)

/*
 * LoongArch instruction recognition for DDB backtrace.
 *
 * ertn (return from exception): 0x06483800
 *   bits[31:26] = 0b000110 (privileged)
 */
#define	inst_trap_return(ins)	((ins) == 0x06483800) /* ertn */

/*
 * ret = jirl $zero, $ra, 0: 0x4c000020
 *   bits[31:26] = 0b010011 (jirl), rd=$zero, rj=$ra, offset=0
 */
#define	inst_return(ins)	((ins) == 0x4c000020)	/* ret */

/*
 * bl   (branch and link):        bits[31:26] = 0b010101
 * jirl (jump and link, rd != 0): bits[31:26] = 0b010011, rd != $zero
 */
#define	inst_call(ins)		((((ins) >> 26) == 0x15) || \
				 ((((ins) >> 26) == 0x13) && \
				  (((ins) & 0x1f) != 0)))	/* bl, jirl (rd!=0) */

#define	inst_load(ins) ({					\
	uint32_t tmp_instr = db_get_value(PC_REGS(),		\
	    sizeof(uint32_t), false);				\
	is_load_instr(tmp_instr);				\
})

#define	inst_store(ins) ({					\
	uint32_t tmp_instr = db_get_value(PC_REGS(),		\
	    sizeof(uint32_t), false);				\
	is_store_instr(tmp_instr);				\
})

/*
 * LoongArch load instructions:
 *   ld.{b,h,w,d} (0x28..0x29), ld.{bu,hu,wu} (0x2a0..0x2a8),
 *   ldptr.{w,d} (0x24, 0x26), ll.{w,d} (0x20, 0x22),
 *   ldx.{b,h,w,d} (0x3800..0x380c), ldx.{bu,hu,wu} (0x3820..0x3828)
 */
#define	is_load_instr(ins)	(				\
	(((ins) >> 24) == 0x28) ||				\
	((((ins) & 0xff000000) == 0x2a000000) &&		\
	 (((ins) & 0x00c00000) != 0x00c00000)) ||		\
	(((ins) & 0xfd000000) == 0x24000000) ||			\
	(((ins) & 0xfd000000) == 0x20000000) ||			\
	((((ins) & 0xfff00000) == 0x38000000) &&		\
	 (((ins) & 0x00038000) == 0)) ||			\
	((((ins) & 0xfff00000) == 0x38200000) &&		\
	 (((ins) & 0x00038000) == 0) &&				\
	 (((ins) & 0x000c0000) != 0x000c0000)))

/*
 * LoongArch store instructions:
 *   st.{b,h,w,d} (0x29), stptr.{w,d} (0x25, 0x27),
 *   sc.{w,d} (0x21, 0x23), stx.{b,h,w,d} (0x3810..0x381c)
 */
#define	is_store_instr(ins)	(				\
	(((ins) >> 24) == 0x29) ||				\
	(((ins) & 0xfd000000) == 0x25000000) ||			\
	(((ins) & 0xfd000000) == 0x21000000) ||			\
	((((ins) & 0xfff00000) == 0x38100000) &&		\
	 (((ins) & 0x00038000) == 0)))

#define	next_instr_address(pc, bd)	((bd) ? (pc) : ((pc) + 4))

#define	DB_ELFSIZE		64

#endif /* !_MACHINE_DB_MACHDEP_H_ */
