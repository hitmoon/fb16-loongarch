/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2018 Kyle Evans <kevans@FreeBSD.org>
 * Copyright (c) 2020 Jessica Clarke <jrtc27@FreeBSD.org>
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

/*
 * LoongArch syscon driver. Used by QEMU's virt machine for power/reset control
 */

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <machine/bus.h>

#include <dev/ofw/openfirm.h>
#include <dev/ofw/ofw_bus.h>
#include <dev/ofw/ofw_bus_subr.h>

#include <dev/syscon/syscon.h>
#include <dev/syscon/syscon_generic.h>

#include "syscon_if.h"

MALLOC_DECLARE(M_SYSCON);

struct loongarch_syscon_softc {
	struct syscon_generic_softc	base;
	uint32_t			io_width;
	uint32_t			reg_shift;
};

static struct ofw_compat_data compat_data[] = {
	{"syscon",	1},
	{NULL,		0}
};

static uint32_t
loongarch_syscon_read(struct loongarch_syscon_softc *sc, bus_size_t offset)
{

	offset <<= sc->reg_shift;
	switch (sc->io_width) {
	case 1:
		return (bus_read_1(sc->base.mem_res, offset));
	case 2:
		return (bus_read_2(sc->base.mem_res, offset));
	default:
		return (bus_read_4(sc->base.mem_res, offset));
	}
}

static void
loongarch_syscon_write(struct loongarch_syscon_softc *sc, bus_size_t offset,
    uint32_t val)
{

	offset <<= sc->reg_shift;
	switch (sc->io_width) {
	case 1:
		bus_write_1(sc->base.mem_res, offset, (uint8_t)val);
		break;
	case 2:
		bus_write_2(sc->base.mem_res, offset, (uint16_t)val);
		break;
	default:
		bus_write_4(sc->base.mem_res, offset, val);
		break;
	}
}

static uint32_t
loongarch_syscon_unlocked_read_4(struct syscon *syscon, bus_size_t offset)
{
	struct loongarch_syscon_softc *sc;

	sc = device_get_softc(syscon->pdev);
	mtx_assert(&sc->base.mtx, MA_OWNED);
	return (loongarch_syscon_read(sc, offset));
}

static int
loongarch_syscon_unlocked_write_4(struct syscon *syscon, bus_size_t offset,
    uint32_t val)
{
	struct loongarch_syscon_softc *sc;

	sc = device_get_softc(syscon->pdev);
	mtx_assert(&sc->base.mtx, MA_OWNED);
	loongarch_syscon_write(sc, offset, val);
	return (0);
}

static int
loongarch_syscon_unlocked_modify_4(struct syscon *syscon, bus_size_t offset,
    uint32_t clear_bits, uint32_t set_bits)
{
	struct loongarch_syscon_softc *sc;
	uint32_t val;

	sc = device_get_softc(syscon->pdev);
	mtx_assert(&sc->base.mtx, MA_OWNED);
	val = loongarch_syscon_read(sc, offset);
	val &= ~clear_bits;
	val |= set_bits;
	loongarch_syscon_write(sc, offset, val);
	return (0);
}

static syscon_method_t loongarch_syscon_smethods[] = {
	SYSCONMETHOD(syscon_unlocked_read_4,  loongarch_syscon_unlocked_read_4),
	SYSCONMETHOD(syscon_unlocked_write_4, loongarch_syscon_unlocked_write_4),
	SYSCONMETHOD(syscon_unlocked_modify_4, loongarch_syscon_unlocked_modify_4),

	SYSCONMETHOD_END
};
DEFINE_CLASS_1(loongarch_syscon_obj, loongarch_syscon_class,
    loongarch_syscon_smethods, 0, syscon_class);

static int
loongarch_syscon_probe(device_t dev)
{

	if (!ofw_bus_status_okay(dev))
		return (ENXIO);
	if (ofw_bus_search_compatible(dev, compat_data)->ocd_data == 0)
		return (ENXIO);

	device_set_desc(dev, "LoongArch syscon");
	return (BUS_PROBE_DEFAULT);
}

static int
loongarch_syscon_attach(device_t dev)
{
	struct loongarch_syscon_softc *sc;
	phandle_t node;
	int rid, rv;

	sc = device_get_softc(dev);
	sc->base.dev = dev;
	node = ofw_bus_get_node(dev);

	sc->io_width = 4;
	if (OF_getencprop(node, "reg-io-width", &sc->io_width,
	    sizeof(sc->io_width)) <= 0)
		sc->io_width = 4;
	if (sc->io_width != 1 && sc->io_width != 2 && sc->io_width != 4) {
		device_printf(dev, "Unsupported reg-io-width %u\n",
		    sc->io_width);
		return (ENXIO);
	}

	sc->reg_shift = 0;
	if (OF_getencprop(node, "reg-shift", &sc->reg_shift,
	    sizeof(sc->reg_shift)) <= 0)
		sc->reg_shift = 0;

	rid = 0;
	sc->base.mem_res = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &rid,
	    RF_ACTIVE);
	if (sc->base.mem_res == NULL) {
		device_printf(dev, "Cannot allocate memory resource\n");
		return (ENXIO);
	}

	mtx_init(&sc->base.mtx, device_get_nameunit(dev), "syscon", MTX_SPIN);
	sc->base.syscon = syscon_create_ofw_node(dev, &loongarch_syscon_class,
	    node);
	if (sc->base.syscon == NULL) {
		device_printf(dev, "Failed to create/register syscon\n");
		mtx_destroy(&sc->base.mtx);
		bus_release_resource(dev, SYS_RES_MEMORY, 0, sc->base.mem_res);
		sc->base.mem_res = NULL;
		return (ENXIO);
	}
	if (ofw_bus_is_compatible(dev, "simple-bus")) {
		rv = simplebus_attach_impl(dev, 0, 0);
		if (rv != 0) {
			device_printf(dev, "Failed to create simplebus\n");
			syscon_unregister(sc->base.syscon);
			free(sc->base.syscon, M_SYSCON);
			sc->base.syscon = NULL;
			mtx_destroy(&sc->base.mtx);
			bus_release_resource(dev, SYS_RES_MEMORY, 0,
			    sc->base.mem_res);
			sc->base.mem_res = NULL;
			return (ENXIO);
		}
		sc->base.simplebus_attached = true;
	}

	bus_attach_children(dev);
	return (0);
}

static device_method_t loongarch_syscon_methods[] = {
	DEVMETHOD(device_probe,		loongarch_syscon_probe),
	DEVMETHOD(device_attach,	loongarch_syscon_attach),

	DEVMETHOD_END
};

DEFINE_CLASS_1(loongarch_syscon, loongarch_syscon_driver,
    loongarch_syscon_methods, sizeof(struct loongarch_syscon_softc),
    syscon_generic_driver);

/* loongarch_syscon needs to attach prior to syscon_power */
EARLY_DRIVER_MODULE(loongarch_syscon, simplebus, loongarch_syscon_driver, 0, 0,
    BUS_PASS_SCHEDULER + BUS_PASS_ORDER_LAST);
MODULE_VERSION(loongarch_syscon, 1);
