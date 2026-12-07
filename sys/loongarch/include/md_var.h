/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2024-2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#ifndef	_MACHINE_MD_VAR_H_
#define	_MACHINE_MD_VAR_H_

extern long Maxmem;
extern char sigcode[];
extern int szsigcode;
extern u_long elf_hwcap;
extern register_t mvendorid;
extern register_t marchid;

struct dumperinfo;
struct minidumpstate;

int cpu_minidumpsys(struct dumperinfo *, const struct minidumpstate *);
void pagezero(void *p);
void pagecopy(void *s, void *d);

#endif /* !_MACHINE_MD_VAR_H_ */
