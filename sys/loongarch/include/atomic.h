/*-
 * Copyright (c) 2015 Ruslan Bukin <br@bsdpad.com>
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

#ifndef	_MACHINE_ATOMIC_H_
#define	_MACHINE_ATOMIC_H_

#include <sys/atomic_common.h>

/*
 * Hint encoding:
 *
 * Bit4: ordering or completion (0: completion, 1: ordering)
 * Bit3: barrier for previous read (0: true, 1: false)
 * Bit2: barrier for previous write (0: true, 1: false)
 * Bit1: barrier for succeeding read (0: true, 1: false)
 * Bit0: barrier for succeeding write (0: true, 1: false)
 *
 * Hint 0x700: barrier for "read after read" from the same address
 */

#define DBAR(hint) __asm__ __volatile__("dbar %0 " : : "I"(hint) : "memory")

#define crwrw   0b00000
#define cr_r_   0b00101
#define c_w_w   0b01010

#define orwrw   0b10000
#define or_r_   0b10101
#define o_w_w   0b11010

#define orw_w   0b10010
#define or_rw   0b10100

#define c_sync()  DBAR(crwrw)
#define c_rsync() DBAR(cr_r_)
#define c_wsync() DBAR(c_w_w)

#define o_sync()  DBAR(orwrw)
#define o_rsync() DBAR(or_r_)
#define o_wsync() DBAR(o_w_w)

#define ldacq_mb()  DBAR(or_rw)
#define strel_mb()  DBAR(orw_w)

#define mb()    c_sync()
#define rmb()   c_rsync()
#define wmb()   c_wsync()
#define iob()   c_sync()
#define wbflush() c_sync()

#define __smp_mb()  o_sync()
#define __smp_rmb() o_rsync()
#define __smp_wmb() o_wsync()

#ifdef SMP
#define	__WEAK_LLSC_MB	"	dbar 0x700	\n"
#else
#define	__WEAK_LLSC_MB	"			\n"
#endif

#define fence() c_sync()

static __inline int atomic_cmpset_8(__volatile uint8_t *, uint8_t, uint8_t);
static __inline int atomic_fcmpset_8(__volatile uint8_t *, uint8_t *, uint8_t);
static __inline int atomic_cmpset_16(__volatile uint16_t *, uint16_t, uint16_t);
static __inline int atomic_fcmpset_16(__volatile uint16_t *, uint16_t *,
    uint16_t);

/*
 * All 32-bit and 64-bit set/clear/add/subtract primitives below use _db AMOs,
 * which already provide full before-and-after memory ordering.
 */
#define	ATOMIC_ACQ_REL(NAME, WIDTH)				\
static __inline  void							\
atomic_##NAME##_acq_##WIDTH(__volatile uint##WIDTH##_t *p, uint##WIDTH##_t v)\
{									\
	atomic_##NAME##_##WIDTH(p, v);					\
}									\
									\
static __inline  void							\
atomic_##NAME##_rel_##WIDTH(__volatile uint##WIDTH##_t *p, uint##WIDTH##_t v)\
{									\
	atomic_##NAME##_##WIDTH(p, v);					\
}

#define	ATOMIC_CMPSET_ACQ_REL(WIDTH)				\
static __inline  int							\
atomic_cmpset_acq_##WIDTH(__volatile uint##WIDTH##_t *p,		\
    uint##WIDTH##_t cmpval, uint##WIDTH##_t newval)			\
{									\
	int retval;							\
									\
	retval = atomic_cmpset_##WIDTH(p, cmpval, newval);		\
	if (retval)							\
		ldacq_mb();						\
	return (retval);						\
}									\
									\
static __inline  int							\
atomic_cmpset_rel_##WIDTH(__volatile uint##WIDTH##_t *p,		\
    uint##WIDTH##_t cmpval, uint##WIDTH##_t newval)			\
{									\
	strel_mb();							\
	return (atomic_cmpset_##WIDTH(p, cmpval, newval));		\
}

#define	ATOMIC_FCMPSET_ACQ_REL(WIDTH)				\
static __inline  int							\
atomic_fcmpset_acq_##WIDTH(__volatile uint##WIDTH##_t *p,		\
    uint##WIDTH##_t *cmpval, uint##WIDTH##_t newval)			\
{									\
	int retval;							\
									\
	retval = atomic_fcmpset_##WIDTH(p, cmpval, newval);		\
	if (retval)							\
		ldacq_mb();						\
	return (retval);						\
}									\
									\
static __inline  int							\
atomic_fcmpset_rel_##WIDTH(__volatile uint##WIDTH##_t *p,		\
    uint##WIDTH##_t *cmpval, uint##WIDTH##_t newval)			\
{									\
	strel_mb();							\
	return (atomic_fcmpset_##WIDTH(p, cmpval, newval));		\
}

ATOMIC_CMPSET_ACQ_REL(8);
ATOMIC_FCMPSET_ACQ_REL(8);
ATOMIC_CMPSET_ACQ_REL(16);
ATOMIC_FCMPSET_ACQ_REL(16);

#define	atomic_cmpset_char		atomic_cmpset_8
#define	atomic_cmpset_acq_char		atomic_cmpset_acq_8
#define	atomic_cmpset_rel_char		atomic_cmpset_rel_8
#define	atomic_fcmpset_char		atomic_fcmpset_8
#define	atomic_fcmpset_acq_char		atomic_fcmpset_acq_8
#define	atomic_fcmpset_rel_char		atomic_fcmpset_rel_8

#define	atomic_cmpset_short		atomic_cmpset_16
#define	atomic_cmpset_acq_short		atomic_cmpset_acq_16
#define	atomic_cmpset_rel_short		atomic_cmpset_rel_16
#define	atomic_fcmpset_short		atomic_fcmpset_16
#define	atomic_fcmpset_acq_short	atomic_fcmpset_acq_16
#define	atomic_fcmpset_rel_short	atomic_fcmpset_rel_16

/*
 * LA664 can lose updates when non-barrier AMOs race with memory reads on
 * another core.  Use the DB forms even for relaxed operations.  Stronger
 * ordering is permitted by the atomic API and avoids that erratum without
 * relying on firmware to enable a processor-specific workaround.
 * Use an early-clobber destination even if the result is discarded: rd
 * must differ from rj and rk, including when rk is the zero register.
 */
static __inline void
atomic_add_32(volatile uint32_t *p, uint32_t val)
{
	uint32_t old;

	__asm __volatile("amadd_db.w %0, %2, %1"
			: "=&r" (old), "+ZB" (*p)
			: "r" (val)
			: "memory");
}

static __inline void
atomic_subtract_32(volatile uint32_t *p, uint32_t val)
{
	uint32_t old;

	__asm __volatile("amadd_db.w %0, %2, %1"
			: "=&r" (old), "+ZB" (*p)
			: "r" (-val)
			: "memory");
}

static __inline void
atomic_set_32(volatile uint32_t *p, uint32_t val)
{
	uint32_t old;

	__asm __volatile("amor_db.w %0, %2, %1"
			: "=&r" (old), "+ZB" (*p)
			: "r" (val)
			: "memory");
}

static __inline void
atomic_clear_32(volatile uint32_t *p, uint32_t val)
{
	uint32_t old;

	__asm __volatile("amand_db.w %0, %2, %1"
			: "=&r" (old), "+ZB" (*p)
			: "r" (~val)
			: "memory");
}

static __inline int
atomic_cmpset_32(volatile uint32_t *p, uint32_t cmpval, uint32_t newval)
{
	uint32_t tmp;
	int res;

	__asm __volatile(
			"li.w   %1, 0\n"	/* Preset to fail */
		"0:"
			"ll.w %0, %2\n"		/* tmp = *p */
			"bne  %0, %z3, 1f\n"	/* cmpval == *p ? */
			"move %1, %z4\n"
			"sc.w %1, %2\n"		/* *p = newval */
			"beqz %1, 0b\n"		/* loop */
		"1:"
			__WEAK_LLSC_MB
			: "=&r" (tmp), "=&r" (res), "+ZB" (*p)
			: "rJ" ((long)(int32_t)cmpval), "rJ" (newval)
			: "memory");

	return (res);
}

static __inline int
atomic_fcmpset_32(volatile uint32_t *p, uint32_t *cmpval, uint32_t newval)
{
	uint32_t tmp;
	int res;

	__asm __volatile(
			"li.w   %1, 0\n"	/* Preset to fail */
		"0:"
			"ll.w   %0, %2\n"	/* Load old value */
			"bne    %0, %z4, 1f\n"	/* Compare */
			"move   %1, %z5\n"	/* newval to res */
			"sc.w   %1, %2\n"	/* Try to store new value */
			"beqz   %1, 0b\n"	/* Retry on sc failure */
			"b      2f\n"
		"1:"
			"st.w   %0, %3\n"	/* Save old value */
		"2:"
			__WEAK_LLSC_MB
			: "=&r" (tmp), "=&r" (res), "+ZB" (*p), "+ZB" (*cmpval)
			: "rJ" ((long)(int32_t)*cmpval), "rJ" (newval)
			: "memory");

	return (res);
}

static __inline uint32_t
atomic_fetchadd_32(volatile uint32_t *p, uint32_t val)
{
	uint32_t ret;

	__asm __volatile("amadd_db.w %0, %2, %1"
			: "=&r" (ret), "+ZB" (*p)
			: "r" (val)
			: "memory");

	return (ret);
}

static __inline uint32_t
atomic_readandclear_32(volatile uint32_t *p)
{
	uint32_t ret;
	uint32_t val;

	val = 0;

	__asm __volatile("amswap_db.w %0, %2, %1"
			: "=&r"(ret), "+ZB" (*p)
			: "r" (val)
			: "memory");

	return (ret);
}

static __inline int
atomic_testandset_32(volatile uint32_t *p, u_int val)
{
	uint32_t mask, old;

	mask = 1u << (val & 31);
	__asm __volatile("amor_db.w %0, %2, %1"
			: "=&r"(old), "+ZB" (*p)
			: "r" (mask)
			: "memory");

	return ((old & mask) != 0);
}

static __inline int
atomic_testandclear_32(volatile uint32_t *p, u_int val)
{
	uint32_t mask, old;

	mask = 1u << (val & 31);
	__asm __volatile("amand_db.w %0, %2, %1"
			: "=&r"(old), "+ZB" (*p)
			: "r" (~mask)
			: "memory");

	return ((old & mask) != 0);
}

#define	atomic_add_int		atomic_add_32
#define	atomic_clear_int	atomic_clear_32
#define	atomic_cmpset_int	atomic_cmpset_32
#define	atomic_fcmpset_int	atomic_fcmpset_32
#define	atomic_fetchadd_int	atomic_fetchadd_32
#define	atomic_readandclear_int	atomic_readandclear_32
#define	atomic_set_int		atomic_set_32
#define	atomic_subtract_int	atomic_subtract_32
#define	atomic_testandclear_int	atomic_testandclear_32
#define	atomic_testandset_int	atomic_testandset_32

ATOMIC_ACQ_REL(set, 32)
ATOMIC_ACQ_REL(clear, 32)
ATOMIC_ACQ_REL(add, 32)
ATOMIC_ACQ_REL(subtract, 32)

ATOMIC_CMPSET_ACQ_REL(32);
ATOMIC_FCMPSET_ACQ_REL(32);

static __inline uint32_t
atomic_load_acq_32(const volatile uint32_t *p)
{
	uint32_t ret;

	ret = *p;

	ldacq_mb();

	return (ret);
}

static __inline void
atomic_store_rel_32(volatile uint32_t *p, uint32_t val)
{

	strel_mb();

	*p = val;
}

#define	atomic_add_acq_int	atomic_add_acq_32
#define	atomic_clear_acq_int	atomic_clear_acq_32
#define	atomic_cmpset_acq_int	atomic_cmpset_acq_32
#define	atomic_fcmpset_acq_int	atomic_fcmpset_acq_32
#define	atomic_load_acq_int	atomic_load_acq_32
#define	atomic_set_acq_int	atomic_set_acq_32
#define	atomic_subtract_acq_int	atomic_subtract_acq_32

#define	atomic_add_rel_int	atomic_add_rel_32
#define	atomic_clear_rel_int	atomic_clear_rel_32
#define	atomic_cmpset_rel_int	atomic_cmpset_rel_32
#define	atomic_fcmpset_rel_int	atomic_fcmpset_rel_32
#define	atomic_set_rel_int	atomic_set_rel_32
#define	atomic_subtract_rel_int	atomic_subtract_rel_32
#define	atomic_store_rel_int	atomic_store_rel_32

static __inline void
atomic_add_64(volatile uint64_t *p, uint64_t val)
{
	uint64_t old;

	__asm __volatile("amadd_db.d %0, %2, %1"
			: "=&r" (old), "+ZB" (*p)
			: "r" (val)
			: "memory");
}

static __inline void
atomic_subtract_64(volatile uint64_t *p, uint64_t val)
{
	uint64_t old;

	__asm __volatile("amadd_db.d %0, %2, %1"
			: "=&r" (old), "+ZB" (*p)
			: "r" (-val)
			: "memory");
}

static __inline void
atomic_set_64(volatile uint64_t *p, uint64_t val)
{
	uint64_t old;

	__asm __volatile("amor_db.d %0, %2, %1"
			: "=&r" (old), "+ZB" (*p)
			: "r" (val)
			: "memory");
}

static __inline void
atomic_clear_64(volatile uint64_t *p, uint64_t val)
{
	uint64_t old;

	__asm __volatile("amand_db.d %0, %2, %1"
			: "=&r" (old), "+ZB" (*p)
			: "r" (~val)
			: "memory");
}

static __inline int
atomic_cmpset_64(volatile uint64_t *p, uint64_t cmpval, uint64_t newval)
{
	uint64_t tmp;
	uint64_t res;

	__asm __volatile(
			"li.d %1, 0\n"		/* Preset to fail */
		"0:"
			"ll.d %0, %2\n"		/* tmp = *p */
			"bne  %0, %z3, 1f\n"	/* *p == cmpval */
			"move %1, %z4\n"
			"sc.d %1, %2\n"		/* *p = newval */
			"beqz %1, 0b\n"
		"1:"
			__WEAK_LLSC_MB
			: "=&r" (tmp), "=&r" (res), "+ZB" (*p)
			: "rJ" (cmpval), "rJ" (newval)
			: "memory");

	return (res);
}

static __inline int
atomic_fcmpset_64(volatile uint64_t *p, uint64_t *cmpval, uint64_t newval)
{
	uint64_t tmp;
	uint64_t res;

	__asm __volatile(
			"li.d   %1, 0\n"	/* Preset to fail */
		"0:"
			"ll.d   %0, %2\n"	/* Load old value */
			"bne    %0, %z4, 1f\n"	/* Compare */
			"move   %1, %z5\n"
			"sc.d   %1, %2\n"	/* Try to store new value */
			"beqz   %1, 0b\n"	/* Retry on sc failure */
			"b      2f\n"
		"1:"
			"st.d   %0, %3\n"	/* Save old value */
		"2:"
			__WEAK_LLSC_MB
			: "=&r" (tmp), "=&r" (res), "+ZB" (*p), "+ZB" (*cmpval)
			: "rJ" (*cmpval), "rJ" (newval)
			: "memory");

	return (res);
}

static __inline uint64_t
atomic_fetchadd_64(volatile uint64_t *p, uint64_t val)
{
	uint64_t ret;

	__asm __volatile("amadd_db.d %0, %2, %1"
			: "=&r" (ret), "+ZB" (*p)
			: "r" (val)
			: "memory");

	return (ret);
}

static __inline uint64_t
atomic_readandclear_64(volatile uint64_t *p)
{
	uint64_t ret;
	uint64_t val;

	val = 0;

	__asm __volatile("amswap_db.d %0, %2, %1"
			: "=&r"(ret), "+ZB" (*p)
			: "r" (val)
			: "memory");

	return (ret);
}

static __inline uint32_t
atomic_swap_32(volatile uint32_t *p, uint32_t val)
{
	uint32_t old;

	__asm __volatile("amswap_db.w %0, %2, %1"
			: "=&r"(old), "+ZB" (*p)
			: "r" (val)
			: "memory");

	return (old);
}

static __inline uint64_t
atomic_swap_64(volatile uint64_t *p, uint64_t val)
{
	uint64_t old;

	__asm __volatile("amswap_db.d %0, %2, %1"
			: "=&r"(old), "+ZB" (*p)
			: "r" (val)
			: "memory");

	return (old);
}

static __inline int
atomic_testandset_64(volatile uint64_t *p, u_int val)
{
	uint64_t mask, old;

	mask = 1ul << (val & 63);
	__asm __volatile("amor_db.d %0, %2, %1"
			: "=&r"(old), "+ZB" (*p)
			: "r" (mask)
			: "memory");

	return ((old & mask) != 0);
}

static __inline int
atomic_testandclear_64(volatile uint64_t *p, u_int val)
{
	uint64_t mask, old;

	mask = 1ul << (val & 63);
	__asm __volatile("amand_db.d %0, %2, %1"
			: "=&r"(old), "+ZB" (*p)
			: "r" (~mask)
			: "memory");

	return ((old & mask) != 0);
}

#define	atomic_swap_int			atomic_swap_32

#define	atomic_add_long			atomic_add_64
#define	atomic_clear_long		atomic_clear_64
#define	atomic_cmpset_long		atomic_cmpset_64
#define	atomic_fcmpset_long		atomic_fcmpset_64
#define	atomic_fetchadd_long		atomic_fetchadd_64
#define	atomic_readandclear_long	atomic_readandclear_64
#define	atomic_set_long			atomic_set_64
#define	atomic_subtract_long		atomic_subtract_64
#define	atomic_swap_long		atomic_swap_64
#define	atomic_testandclear_long	atomic_testandclear_64
#define	atomic_testandset_long		atomic_testandset_64

#define	atomic_add_ptr			atomic_add_64
#define	atomic_clear_ptr		atomic_clear_64
#define	atomic_cmpset_ptr		atomic_cmpset_64
#define	atomic_fcmpset_ptr		atomic_fcmpset_64
#define	atomic_fetchadd_ptr		atomic_fetchadd_64
#define	atomic_readandclear_ptr		atomic_readandclear_64
#define	atomic_set_ptr			atomic_set_64
#define	atomic_subtract_ptr		atomic_subtract_64
#define	atomic_swap_ptr			atomic_swap_64
#define	atomic_testandclear_ptr		atomic_testandclear_64
#define	atomic_testandset_ptr		atomic_testandset_64

ATOMIC_ACQ_REL(set, 64)
ATOMIC_ACQ_REL(clear, 64)
ATOMIC_ACQ_REL(add, 64)
ATOMIC_ACQ_REL(subtract, 64)

ATOMIC_CMPSET_ACQ_REL(64);
ATOMIC_FCMPSET_ACQ_REL(64);

/* amor_db.d / amand_db.d already provide full barrier ordering. */
static __inline int
atomic_testandset_acq_64(volatile uint64_t *p, u_int val)
{

	return (atomic_testandset_64(p, val));
}

static __inline int
atomic_testandclear_acq_64(volatile uint64_t *p, u_int val)
{

	return (atomic_testandclear_64(p, val));
}

static __inline uint64_t
atomic_load_acq_64(const volatile uint64_t *p)
{
	uint64_t ret;

	ret = *p;

	ldacq_mb();

	return (ret);
}

static __inline void
atomic_store_rel_64(volatile uint64_t *p, uint64_t val)
{

	strel_mb();

	*p = val;
}

static __inline int
atomic_testandset_rel_64(volatile uint64_t *p, u_int val)
{

	return (atomic_testandset_64(p, val));
}

static __inline int
atomic_testandclear_rel_64(volatile uint64_t *p, u_int val)
{

	return (atomic_testandclear_64(p, val));
}

#define	atomic_add_acq_long		atomic_add_acq_64
#define	atomic_clear_acq_long		atomic_clear_acq_64
#define	atomic_cmpset_acq_long		atomic_cmpset_acq_64
#define	atomic_fcmpset_acq_long		atomic_fcmpset_acq_64
#define	atomic_load_acq_long		atomic_load_acq_64
#define	atomic_set_acq_long		atomic_set_acq_64
#define	atomic_subtract_acq_long	atomic_subtract_acq_64
#define	atomic_testandclear_acq_long	atomic_testandclear_acq_64
#define	atomic_testandset_acq_long	atomic_testandset_acq_64

#define	atomic_add_acq_ptr		atomic_add_acq_64
#define	atomic_clear_acq_ptr		atomic_clear_acq_64
#define	atomic_cmpset_acq_ptr		atomic_cmpset_acq_64
#define	atomic_fcmpset_acq_ptr		atomic_fcmpset_acq_64
#define	atomic_load_acq_ptr		atomic_load_acq_64
#define	atomic_set_acq_ptr		atomic_set_acq_64
#define	atomic_subtract_acq_ptr		atomic_subtract_acq_64
#define	atomic_testandclear_acq_ptr	atomic_testandclear_acq_64
#define	atomic_testandset_acq_ptr	atomic_testandset_acq_64

#undef ATOMIC_ACQ_REL

static __inline void
atomic_thread_fence_acq(void)
{

	ldacq_mb();
}

static __inline void
atomic_thread_fence_rel(void)
{

	strel_mb();
}

static __inline void
atomic_thread_fence_acq_rel(void)
{

	__smp_mb();
}

static __inline void
atomic_thread_fence_seq_cst(void)
{

	mb();
}

#define	atomic_add_rel_long		atomic_add_rel_64
#define	atomic_clear_rel_long		atomic_clear_rel_64
#define	atomic_cmpset_rel_long		atomic_cmpset_rel_64
#define	atomic_fcmpset_rel_long		atomic_fcmpset_rel_64
#define	atomic_set_rel_long		atomic_set_rel_64
#define	atomic_subtract_rel_long	atomic_subtract_rel_64
#define	atomic_store_rel_long		atomic_store_rel_64
#define	atomic_testandclear_rel_long	atomic_testandclear_rel_64
#define	atomic_testandset_rel_long	atomic_testandset_rel_64

#define	atomic_add_rel_ptr		atomic_add_rel_64
#define	atomic_clear_rel_ptr		atomic_clear_rel_64
#define	atomic_cmpset_rel_ptr		atomic_cmpset_rel_64
#define	atomic_fcmpset_rel_ptr		atomic_fcmpset_rel_64
#define	atomic_set_rel_ptr		atomic_set_rel_64
#define	atomic_subtract_rel_ptr		atomic_subtract_rel_64
#define	atomic_store_rel_ptr		atomic_store_rel_64
#define	atomic_testandclear_rel_ptr	atomic_testandclear_rel_64
#define	atomic_testandset_rel_ptr	atomic_testandset_rel_64

#include <sys/_atomic_subword.h>

#endif /* _MACHINE_ATOMIC_H_ */
