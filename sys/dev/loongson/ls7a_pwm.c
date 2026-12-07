/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 *
 * Loongson LS7A PWM / fan tachometer & duty-cycle controller driver
 * (ACPI LOON0006 / FDT "loongson,ls7a-pwm").
 */

#include "opt_acpi.h"
#include "opt_platform.h"

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sysctl.h>

#include <machine/bus.h>

#ifdef DEV_ACPI
#include <contrib/dev/acpica/include/acpi.h>
#include <dev/acpica/acpivar.h>
#endif
#ifdef FDT
#include <dev/ofw/ofw_bus.h>
#include <dev/ofw/ofw_bus_subr.h>
#endif

#define	LS7A_PWM_CNTR			0x00
#define	LS7A_PWM_DUTY			0x04
#define	LS7A_PWM_PERIOD			0x08
#define	LS7A_PWM_CTRL			0x0c

#define	LS7A_PWM_CTRL_EN		(1U << 0)
#define	LS7A_PWM_CTRL_OE		(1U << 3)
#define	LS7A_PWM_CTRL_SINGLE		(1U << 4)
#define	LS7A_PWM_CTRL_INTE		(1U << 5)
#define	LS7A_PWM_CTRL_INT		(1U << 6)
#define	LS7A_PWM_CTRL_RST		(1U << 7)
#define	LS7A_PWM_CTRL_CAPTE		(1U << 8)
#define	LS7A_PWM_CTRL_INVERT		(1U << 9)
#define	LS7A_PWM_CTRL_DZONE		(1U << 10)

#define	LS7A_PWM_CLK_DEFAULT		50000000U	/* 50 MHz */
#define	LS7A_PWM_CLK_MAX		1000000000U

struct ls7a_pwm_softc {
	device_t		sc_dev;
	struct resource		*sc_mem;
	struct mtx		sc_lock;
	int			sc_rid;
	uint32_t		sc_clk_rate;
	int			sc_pulses_per_rev;
};

static int
ls7a_pwm_probe(device_t dev)
{
#ifdef DEV_ACPI
	static char *ids[] = { "LOON0006", NULL };

	if (strcmp(device_get_name(device_get_parent(dev)), "acpi") == 0) {
		if (acpi_disabled("ls7a_pwm") ||
		    ACPI_ID_PROBE(device_get_parent(dev), dev, ids, NULL) > 0)
			return (ENXIO);
	} else
#endif
	{
#ifdef FDT
		if (!ofw_bus_status_okay(dev) ||
		    !ofw_bus_is_compatible(dev, "loongson,ls7a-pwm"))
			return (ENXIO);
#else
		return (ENXIO);
#endif
	}

	device_set_desc(dev, "Loongson LS7A PWM / Fan Controller");
	return (BUS_PROBE_DEFAULT);
}

static int
ls7a_pwm_enabled_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct ls7a_pwm_softc *sc = arg1;
	uint32_t ctrl;
	int enabled, error;

	mtx_lock(&sc->sc_lock);
	ctrl = bus_read_4(sc->sc_mem, LS7A_PWM_CTRL);
	mtx_unlock(&sc->sc_lock);

	enabled = (ctrl & LS7A_PWM_CTRL_EN) != 0 ? 1 : 0;
	error = sysctl_handle_int(oidp, &enabled, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);

	mtx_lock(&sc->sc_lock);
	ctrl = bus_read_4(sc->sc_mem, LS7A_PWM_CTRL);
	if (enabled != 0) {
		ctrl &= ~LS7A_PWM_CTRL_RST;
		ctrl |= LS7A_PWM_CTRL_EN;
	} else {
		ctrl |= LS7A_PWM_CTRL_RST;
		ctrl &= ~LS7A_PWM_CTRL_EN;
	}
	bus_write_4(sc->sc_mem, LS7A_PWM_CTRL, ctrl);
	mtx_unlock(&sc->sc_lock);

	return (0);
}

static int
ls7a_pwm_mode_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct ls7a_pwm_softc *sc = arg1;
	uint32_t ctrl;
	char buf[16];

	mtx_lock(&sc->sc_lock);
	ctrl = bus_read_4(sc->sc_mem, LS7A_PWM_CTRL);
	mtx_unlock(&sc->sc_lock);

	strlcpy(buf, (ctrl & LS7A_PWM_CTRL_CAPTE) != 0 ? "capture" : "pwm",
	    sizeof(buf));
	return (sysctl_handle_string(oidp, buf, sizeof(buf), req));
}

static int
ls7a_pwm_freq_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct ls7a_pwm_softc *sc = arg1;
	uint32_t clk_rate, ctrl, freq, period;

	mtx_lock(&sc->sc_lock);
	ctrl = bus_read_4(sc->sc_mem, LS7A_PWM_CTRL);
	period = bus_read_4(sc->sc_mem, LS7A_PWM_PERIOD);
	clk_rate = sc->sc_clk_rate;
	mtx_unlock(&sc->sc_lock);

	if ((ctrl & LS7A_PWM_CTRL_EN) != 0 && period != 0)
		freq = clk_rate / period;
	else
		freq = 0;

	return (sysctl_handle_32(oidp, &freq, 0, req));
}

static int
ls7a_pwm_duty_pct_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct ls7a_pwm_softc *sc = arg1;
	uint32_t ctrl, duty, new_duty, period;
	int error, pct;

	mtx_lock(&sc->sc_lock);
	ctrl = bus_read_4(sc->sc_mem, LS7A_PWM_CTRL);
	duty = bus_read_4(sc->sc_mem, LS7A_PWM_DUTY);
	period = bus_read_4(sc->sc_mem, LS7A_PWM_PERIOD);
	mtx_unlock(&sc->sc_lock);

	if (period != 0) {
		pct = (int)(((uint64_t)duty * 100ULL) / period);
		if (pct > 100)
			pct = 100;
	} else {
		pct = 0;
	}

	error = sysctl_handle_int(oidp, &pct, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	if (pct < 0 || pct > 100)
		return (EINVAL);

	mtx_lock(&sc->sc_lock);
	ctrl = bus_read_4(sc->sc_mem, LS7A_PWM_CTRL);
	period = bus_read_4(sc->sc_mem, LS7A_PWM_PERIOD);
	if ((ctrl & LS7A_PWM_CTRL_CAPTE) != 0 || period == 0) {
		mtx_unlock(&sc->sc_lock);
		return (EINVAL);
	}
	new_duty = (uint32_t)(((uint64_t)period * (uint64_t)pct) / 100ULL);
	bus_write_4(sc->sc_mem, LS7A_PWM_DUTY, new_duty);
	mtx_unlock(&sc->sc_lock);

	return (0);
}

static int
ls7a_pwm_rpm_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct ls7a_pwm_softc *sc = arg1;
	uint64_t denom;
	uint32_t clk_rate, ctrl, period, rpm;
	int ppr;

	mtx_lock(&sc->sc_lock);
	ctrl = bus_read_4(sc->sc_mem, LS7A_PWM_CTRL);
	period = bus_read_4(sc->sc_mem, LS7A_PWM_PERIOD);
	clk_rate = sc->sc_clk_rate;
	ppr = sc->sc_pulses_per_rev;
	mtx_unlock(&sc->sc_lock);

	if ((ctrl & (LS7A_PWM_CTRL_EN | LS7A_PWM_CTRL_CAPTE)) ==
	    (LS7A_PWM_CTRL_EN | LS7A_PWM_CTRL_CAPTE) && period != 0 && ppr > 0) {
		denom = (uint64_t)period * (uint64_t)ppr;
		rpm = (uint32_t)(((uint64_t)clk_rate * 60ULL) / denom);
	} else {
		rpm = 0;
	}

	return (sysctl_handle_32(oidp, &rpm, 0, req));
}

static int
ls7a_pwm_ppr_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct ls7a_pwm_softc *sc = arg1;
	int error, ppr;

	mtx_lock(&sc->sc_lock);
	ppr = sc->sc_pulses_per_rev;
	mtx_unlock(&sc->sc_lock);

	error = sysctl_handle_int(oidp, &ppr, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	if (ppr < 1 || ppr > 16)
		return (EINVAL);

	mtx_lock(&sc->sc_lock);
	sc->sc_pulses_per_rev = ppr;
	mtx_unlock(&sc->sc_lock);

	return (0);
}

static int
ls7a_pwm_clk_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct ls7a_pwm_softc *sc = arg1;
	uint32_t clk_rate;
	int error;

	mtx_lock(&sc->sc_lock);
	clk_rate = sc->sc_clk_rate;
	mtx_unlock(&sc->sc_lock);

	error = sysctl_handle_32(oidp, &clk_rate, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	if (clk_rate == 0 || clk_rate > LS7A_PWM_CLK_MAX)
		return (EINVAL);

	mtx_lock(&sc->sc_lock);
	sc->sc_clk_rate = clk_rate;
	mtx_unlock(&sc->sc_lock);

	return (0);
}

static int
ls7a_pwm_reg_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct ls7a_pwm_softc *sc = arg1;
	bus_size_t reg = (bus_size_t)arg2;
	uint32_t val;

	mtx_lock(&sc->sc_lock);
	val = bus_read_4(sc->sc_mem, reg);
	mtx_unlock(&sc->sc_lock);

	return (sysctl_handle_32(oidp, &val, 0, req));
}

static int
ls7a_pwm_attach(device_t dev)
{
	struct ls7a_pwm_softc *sc;
	struct sysctl_ctx_list *ctx;
	struct sysctl_oid *tree;

	sc = device_get_softc(dev);
	sc->sc_dev = dev;
	sc->sc_clk_rate = LS7A_PWM_CLK_DEFAULT;
	sc->sc_pulses_per_rev = 2;

	sc->sc_mem = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &sc->sc_rid,
	    RF_ACTIVE);
	if (sc->sc_mem == NULL)
		return (ENXIO);
	if (rman_get_size(sc->sc_mem) < LS7A_PWM_CTRL + 4) {
		bus_release_resource(dev, SYS_RES_MEMORY, sc->sc_rid, sc->sc_mem);
		return (ENXIO);
	}

	mtx_init(&sc->sc_lock, device_get_nameunit(dev), NULL, MTX_DEF);

	/*
	 * Preserve firmware-configured PWM/capture state across attach so a
	 * running fan or tachometer channel is never disturbed.
	 */
	ctx = device_get_sysctl_ctx(dev);
	tree = device_get_sysctl_tree(dev);

	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(tree), OID_AUTO, "enabled",
	    CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_MPSAFE, sc, 0,
	    ls7a_pwm_enabled_sysctl, "I", "PWM/capture channel enabled");
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(tree), OID_AUTO, "mode",
	    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, 0,
	    ls7a_pwm_mode_sysctl, "A", "Channel mode (pwm or capture)");
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(tree), OID_AUTO, "freq_hz",
	    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, 0,
	    ls7a_pwm_freq_sysctl, "IU", "Measured or configured frequency (Hz)");
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(tree), OID_AUTO, "duty_pct",
	    CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_MPSAFE, sc, 0,
	    ls7a_pwm_duty_pct_sysctl, "I", "PWM duty cycle percentage (0-100)");
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(tree), OID_AUTO, "rpm",
	    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, 0,
	    ls7a_pwm_rpm_sysctl, "IU", "Fan speed in capture mode (RPM)");
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(tree), OID_AUTO, "pulses_per_rev",
	    CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_MPSAFE, sc, 0,
	    ls7a_pwm_ppr_sysctl, "I", "Tachometer pulses per revolution");
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(tree), OID_AUTO, "clk_rate",
	    CTLTYPE_UINT | CTLFLAG_RW | CTLFLAG_MPSAFE, sc, 0,
	    ls7a_pwm_clk_sysctl, "IU", "Input clock frequency (Hz)");
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(tree), OID_AUTO, "period",
	    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, LS7A_PWM_PERIOD,
	    ls7a_pwm_reg_sysctl, "IU", "Raw PERIOD register");
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(tree), OID_AUTO, "duty",
	    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, LS7A_PWM_DUTY,
	    ls7a_pwm_reg_sysctl, "IU", "Raw DUTY register");
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(tree), OID_AUTO, "ctrl",
	    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, LS7A_PWM_CTRL,
	    ls7a_pwm_reg_sysctl, "IX", "Raw CTRL register");

	return (0);
}

static int
ls7a_pwm_detach(device_t dev)
{
	struct ls7a_pwm_softc *sc;

	sc = device_get_softc(dev);
	/* Keep firmware PWM state intact on detach so fans do not stop. */
	mtx_destroy(&sc->sc_lock);
	bus_release_resource(dev, SYS_RES_MEMORY, sc->sc_rid, sc->sc_mem);
	return (0);
}

static device_method_t ls7a_pwm_methods[] = {
	DEVMETHOD(device_probe,		ls7a_pwm_probe),
	DEVMETHOD(device_attach,	ls7a_pwm_attach),
	DEVMETHOD(device_detach,	ls7a_pwm_detach),
	DEVMETHOD_END
};

static driver_t ls7a_pwm_driver = {
	"ls7a_pwm",
	ls7a_pwm_methods,
	sizeof(struct ls7a_pwm_softc),
};

#ifdef DEV_ACPI
DRIVER_MODULE(ls7a_pwm, acpi, ls7a_pwm_driver, 0, 0);
MODULE_DEPEND(ls7a_pwm, acpi, 1, 1, 1);
#endif
#ifdef FDT
DRIVER_MODULE(ls7a_pwm, simplebus, ls7a_pwm_driver, 0, 0);
#endif
MODULE_VERSION(ls7a_pwm, 1);
