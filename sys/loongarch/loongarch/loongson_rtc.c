/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2024 xiaoqiang zhao <zxq_yx_007@163.com>
 *
 * Loongson time-of-day clock (RTC) driver.
 *
 * The Loongson 3A6000 exposes its RTC as an ACPI device with _HID "LOON0001".
 * Time is kept in two 32-bit "TOY" (time-of-year) counters: a low word holding
 * binary second/minute/hour/day/month bitfields, and a high word holding the
 * year.  Separate write-only and read-only register pairs exist for set/get.
 * This mirrors Linux's drivers/rtc/rtc-loongson.c (ACPI path).
 *
 * Registers (32-bit MMIO, from the device's ACPI _CRS):
 *   0x24 TOY_WRITE0  set sec/min/hour/day/mon (write-only)
 *   0x28 TOY_WRITE1  set year (write-only)
 *   0x2c TOY_READ0   get sec/min/hour/day/mon (read-only)
 *   0x30 TOY_READ1   get year (read-only)
 *   0x40 RTC_CTRL    control; bit 11 = TOY enable, bit 8 = oscillator enable
 * The year register holds years-since-1900 (matching Linux's tm_year and what
 * UEFI writes), so convert to/from the 4-digit year FreeBSD's clocktime uses.
 */

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/clock.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/rman.h>

#include <machine/bus.h>
#include <machine/resource.h>

#include <contrib/dev/acpica/include/acpi.h>
#include <dev/acpica/acpivar.h>

#include "clock_if.h"

#define	TOY_WRITE0	0x24
#define	TOY_WRITE1	0x28
#define	TOY_READ0	0x2c
#define	TOY_READ1	0x30
#define	RTC_CTRL	0x40
#define	RTC_CTRL_TOY_ENABLE	(1u << 11)
#define	RTC_CTRL_OSC_ENABLE	(1u << 8)
#define	RTC_CTRL_ENABLE_MASK	(RTC_CTRL_TOY_ENABLE | RTC_CTRL_OSC_ENABLE)

/* TOY_READ0 / TOY_WRITE0 binary bitfields (not BCD). */
#define	TOY_SEC_SHIFT	4
#define	TOY_SEC_MASK	0x3f
#define	TOY_MIN_SHIFT	10
#define	TOY_MIN_MASK	0x3f
#define	TOY_HOUR_SHIFT	16
#define	TOY_HOUR_MASK	0x1f
#define	TOY_DAY_SHIFT	21
#define	TOY_DAY_MASK	0x1f
#define	TOY_MON_SHIFT	26
#define	TOY_MON_MASK	0x3f

struct loongson_rtc_softc {
	struct resource	*mem;
	int		mem_rid;
};

static device_probe_t		loongson_rtc_probe;
static device_attach_t		loongson_rtc_attach;
static device_detach_t		loongson_rtc_detach;
static clock_gettime_t		loongson_rtc_gettime;
static clock_settime_t		loongson_rtc_settime;

static int
loongson_rtc_probe(device_t dev)
{
	static char *ids[] = { "LOON0001", NULL };
	int rv;

	if (acpi_disabled("rtc"))
		return (ENXIO);
	rv = ACPI_ID_PROBE(device_get_parent(dev), dev, ids, NULL);
	if (rv <= 0)
		device_set_desc(dev, "Loongson RTC");
	return (rv);
}

static int
loongson_rtc_attach(device_t dev)
{
	struct loongson_rtc_softc *sc;

	sc = device_get_softc(dev);
	sc->mem_rid = 0;
	sc->mem = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &sc->mem_rid,
	    RF_ACTIVE);
	if (sc->mem == NULL) {
		device_printf(dev, "cannot allocate MMIO resource\n");
		return (ENXIO);
	}

	/* Register as the system time-of-day clock (1-second resolution). */
	clock_register(dev, 1000000);
	return (0);
}

static int
loongson_rtc_detach(device_t dev)
{
	struct loongson_rtc_softc *sc;

	sc = device_get_softc(dev);
	clock_unregister(dev);
	if (sc->mem != NULL)
		bus_release_resource(dev, SYS_RES_MEMORY, sc->mem_rid, sc->mem);
	return (0);
}

static bool
loongson_rtc_enabled(struct loongson_rtc_softc *sc)
{

	return ((bus_read_4(sc->mem, RTC_CTRL) & RTC_CTRL_ENABLE_MASK) != 0);
}

static int
loongson_rtc_gettime(device_t dev, struct timespec *ts)
{
	struct loongson_rtc_softc *sc;
	struct clocktime ct;
	uint32_t lo, hi;

	sc = device_get_softc(dev);
	if (!loongson_rtc_enabled(sc))
		return (EINVAL);

	lo = bus_read_4(sc->mem, TOY_READ0);
	hi = bus_read_4(sc->mem, TOY_READ1);

	ct.sec = (lo >> TOY_SEC_SHIFT) & TOY_SEC_MASK;
	ct.min = (lo >> TOY_MIN_SHIFT) & TOY_MIN_MASK;
	ct.hour = (lo >> TOY_HOUR_SHIFT) & TOY_HOUR_MASK;
	ct.day = (lo >> TOY_DAY_SHIFT) & TOY_DAY_MASK;
	ct.mon = (lo >> TOY_MON_SHIFT) & TOY_MON_MASK;	/* 1-based, like clocktime */
	ct.year = hi + 1900;				/* reg is years-since-1900 */
	ct.dow = -1;
	ct.nsec = 0;

	return (clock_ct_to_ts(&ct, ts));
}

static int
loongson_rtc_settime(device_t dev, struct timespec *ts)
{
	struct loongson_rtc_softc *sc;
	struct clocktime ct;
	uint32_t lo, ctrl;

	sc = device_get_softc(dev);
	clock_ts_to_ct(ts, &ct);

	lo = ((ct.sec & TOY_SEC_MASK) << TOY_SEC_SHIFT) |
	    ((ct.min & TOY_MIN_MASK) << TOY_MIN_SHIFT) |
	    ((ct.hour & TOY_HOUR_MASK) << TOY_HOUR_SHIFT) |
	    ((ct.day & TOY_DAY_MASK) << TOY_DAY_SHIFT) |
	    ((ct.mon & TOY_MON_MASK) << TOY_MON_SHIFT);

	bus_write_4(sc->mem, TOY_WRITE0, lo);
	bus_write_4(sc->mem, TOY_WRITE1, ct.year - 1900);

	/* Enable the TOY counter and oscillator so the clock ticks. */
	ctrl = bus_read_4(sc->mem, RTC_CTRL);
	ctrl |= RTC_CTRL_ENABLE_MASK;
	bus_write_4(sc->mem, RTC_CTRL, ctrl);

	return (0);
}

static device_method_t loongson_rtc_methods[] = {
	DEVMETHOD(device_probe,		loongson_rtc_probe),
	DEVMETHOD(device_attach,	loongson_rtc_attach),
	DEVMETHOD(device_detach,	loongson_rtc_detach),

	/* Clock interface */
	DEVMETHOD(clock_gettime,	loongson_rtc_gettime),
	DEVMETHOD(clock_settime,	loongson_rtc_settime),

	DEVMETHOD_END
};

static driver_t loongson_rtc_driver = {
	"loongson_rtc",
	loongson_rtc_methods,
	sizeof(struct loongson_rtc_softc),
};

DRIVER_MODULE(loongson_rtc, acpi, loongson_rtc_driver, 0, 0);
