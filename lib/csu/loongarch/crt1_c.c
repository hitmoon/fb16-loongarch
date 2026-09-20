/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

#include <sys/cdefs.h>

#include "libc_private.h"
#include "csu_common.h"

void __start(int argc, char **argv, char **env, void (*cleanup)(void)) __dead2;

void
__start(int argc, char **argv, char **env, void (*cleanup)(void))
{
#ifdef GCRT
        __libc_start1_gcrt(argc, argv, env, cleanup, main, &eprol, &etext);
#else
        __libc_start1(argc, argv, env, cleanup, main);
#endif
}

#ifdef GCRT
__asm__(".text");
__asm__("eprol:");
__asm__(".previous");
#endif
