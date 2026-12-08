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
 * Copyright 2005 Sun Microsystems, Inc.  All rights reserved.
 * Use is subject to license terms.
 */

#ifndef	_FASTTRAP_ISA_H
#define	_FASTTRAP_ISA_H

#include <sys/types.h>

#ifdef	__cplusplus
extern "C" {
#endif

#define	FASTTRAP_SUNWDTRACE_SIZE	64
#define	FASTTRAP_INSTR			0x002a040eu	/* break 0x40e */
#define	FASTTRAP_RET_INSTR		0x002a040fu	/* break 0x40f */

typedef	uint32_t	fasttrap_instr_t;

typedef struct fasttrap_machtp_t {
	fasttrap_instr_t	ftmt_instr;	/* original instruction */
	uintptr_t		ftmt_dest;	/* branch/pc-rel target */
	uint8_t			ftmt_type;	/* emulation type */
	uint8_t			ftmt_flags;	/* emulation flags */
	uint8_t			ftmt_rd;	/* rd register index */
	uint8_t			ftmt_rj;	/* rj register index */
} fasttrap_machtp_t;

#define	ftt_instr	ftt_mtp.ftmt_instr
#define	ftt_dest	ftt_mtp.ftmt_dest
#define	ftt_type	ftt_mtp.ftmt_type
#define	ftt_flags	ftt_mtp.ftmt_flags
#define	ftt_rd		ftt_mtp.ftmt_rd
#define	ftt_rj		ftt_mtp.ftmt_rj

#define	FASTTRAP_T_COMMON	0x00
#define	FASTTRAP_T_NOP		0x01
#define	FASTTRAP_T_CLR_A0	0x02
#define	FASTTRAP_T_ADDI_SP	0x03
#define	FASTTRAP_T_PCADDI	0x04
#define	FASTTRAP_T_PCALAU12I	0x05
#define	FASTTRAP_T_PCADDU12I	0x06
#define	FASTTRAP_T_PCADDU18I	0x07
#define	FASTTRAP_T_B		0x08
#define	FASTTRAP_T_BL		0x09
#define	FASTTRAP_T_JIRL		0x0a
#define	FASTTRAP_T_BEQZ		0x0b
#define	FASTTRAP_T_BNEZ		0x0c
#define	FASTTRAP_T_BEQ		0x0d
#define	FASTTRAP_T_BNE		0x0e
#define	FASTTRAP_T_BLT		0x0f
#define	FASTTRAP_T_BGE		0x10
#define	FASTTRAP_T_BLTU		0x11
#define	FASTTRAP_T_BGEU		0x12

#define	FASTTRAP_AFRAMES		3
#define	FASTTRAP_RETURN_AFRAMES		4
#define	FASTTRAP_ENTRY_AFRAMES		3
#define	FASTTRAP_OFFSET_AFRAMES		3

#ifdef	__cplusplus
}
#endif

#endif	/* _FASTTRAP_ISA_H */
