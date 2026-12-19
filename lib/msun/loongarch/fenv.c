/*-
 * Copyright (c) 2004 David Schultz <das@FreeBSD.ORG>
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

#include "fenv.h"

/*
 * Hopefully the system ID byte is immutable, so it's valid to use
 * this as a default environment.
 */
const fenv_t __fe_dfl_env = 0;
const femode_t __fe_dfl_mode = 0;

int
(feclearexcept)(int excepts)
{
	return (__feclearexcept_int(excepts));
}

int
(fegetexceptflag)(fexcept_t *flagp, int excepts)
{
	return (__fegetexceptflag_int(flagp, excepts));
}

int
(fesetexceptflag)(const fexcept_t *flagp, int excepts)
{
	return (__fesetexceptflag_int(flagp, excepts));
}

int
feraiseexcept(int excepts)
{
	fexcept_t fcsr, enabled, trapping;

	excepts &= FE_ALL_EXCEPT;
	if (excepts == 0)
		return (0);

	__rfs(fcsr);
	enabled = (fcsr & _ENABLE_MASK) << _ENABLE_SHIFT;
	trapping = excepts & enabled;

	/*
	 * Set masked exception flags directly in FCSR0 so raising
	 * FE_OVERFLOW or FE_UNDERFLOW while masked does not spuriously
	 * set FE_INEXACT.
	 */
	if ((excepts & ~trapping) != 0) {
		fcsr |= (excepts & ~trapping);
		__wfs(fcsr);
	}

	if (trapping == 0)
		return (0);

	/*
	 * On LoongArch, writing FCSR0 Flag/Cause bits via movgr2fcsr does
	 * not trigger an FPE trap.  Execute real IEEE-754 FP operations
	 * for enabled exceptions, raising overflow/underflow before
	 * inexact per C99 7.6.2.3.
	 */
	if ((trapping & FE_INVALID) != 0) {
		double zero = 0.0;
		__asm __volatile("fdiv.d %0, %0, %0" : "+f"(zero));
	}
	if ((trapping & FE_DIVBYZERO) != 0) {
		double one = 1.0, zero = 0.0;
		__asm __volatile("fdiv.d %0, %0, %1" : "+f"(one) : "f"(zero));
	}
	if ((trapping & FE_OVERFLOW) != 0) {
		double big = 0x1.fffffffffffffp+1023;
		__asm __volatile("fmul.d %0, %0, %0" : "+f"(big));
	}
	if ((trapping & FE_UNDERFLOW) != 0) {
		double tiny = 0x1.0p-1022;
		__asm __volatile("fmul.d %0, %0, %0" : "+f"(tiny));
	}
	if ((trapping & FE_INEXACT) != 0) {
		double one = 1.0, three = 3.0;
		__asm __volatile("fdiv.d %0, %0, %1" : "+f"(one) : "f"(three));
	}

	return (0);
}

int
(fetestexcept)(int excepts)
{
	return (__fetestexcept_int(excepts));
}

int
(fegetround)(void)
{
	return (__fegetround_int());
}

int
(fesetround)(int round)
{
	return (__fesetround_int(round));
}

int
(fegetmode)(femode_t *modep)
{
	return (__fegetmode_int(modep));
}

int
(fesetmode)(const femode_t *modep)
{
	return (__fesetmode_int(modep));
}

int
(fegetenv)(fenv_t *envp)
{
	return (__fegetenv_int(envp));
}

int
(feholdexcept)(fenv_t *envp)
{
	return (__feholdexcept_int(envp));
}

int
(fesetenv)(const fenv_t *envp)
{
	return (__fesetenv_int(envp));
}

int
(feupdateenv)(const fenv_t *envp)
{
	return (__feupdateenv_int(envp));
}

int
(feenableexcept)(int mask)
{
	return (__feenableexcept_int(mask));
}

int
(fedisableexcept)(int mask)
{
	return (__fedisableexcept_int(mask));
}
