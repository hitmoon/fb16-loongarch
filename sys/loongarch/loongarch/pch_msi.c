/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2024 xiaoqiang zhao <zxq_yx_007@163.com>
 *
 * Loongson PCH-MSI interrupt controller driver.
 *
 * The PCH-MSI is a simple doorbell: when a PCI device raises an MSI it performs
 * a DWORD write of (doorbell_address, data=EIOINTC_vector), and the PCH-MSI
 * hardware asserts that EIOINTC vector.  This driver is therefore just a
 * vector allocator + doorbell-message composer -- the actual interrupt sources
 * (ISRCs) are the EIOINTC's, already registered and dispatched by eioic(4).
 *
 * On ACPI the doorbell address and the MSI vector range come from the MADT
 * MSI_PIC subtable.  This mirrors Linux's drivers/irqchip/irq-loongson-pch-msi.c
 * (ACPI path).  Devices reach this PIC via the generic ACPI PCI host bridge's
 * inherited alloc_msi/map_msi path, which resolves the MSI xref
 * (ACPI_MSI_XREF, since LoongArch has no IORT) to this driver.
 */

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/mutex.h>

#include <machine/intr.h>
#include <machine/machdep.h>

#include <dev/ofw/openfirm.h>
#include <dev/ofw/ofw_bus.h>
#include <dev/ofw/ofw_bus_subr.h>

#include "msi_if.h"
#include "eioic.h"

struct pch_msi_softc {
	vm_paddr_t	doorbell;	/* device MSI write target */
	u_int		vec_start;	/* first EIOINTC vector for MSI */
	u_int		vec_count;	/* number of MSI vectors */
	uint8_t		*used;		/* vec_count allocation bitmap */
	struct mtx	mtx;
};

static device_t pch_msi_dev;	/* single-instance guard */

static device_probe_t		pch_msi_probe;
static device_attach_t		pch_msi_attach;
static msi_alloc_msi_t		pch_msi_alloc_msi;
static msi_release_msi_t	pch_msi_release_msi;
static msi_alloc_msix_t		pch_msi_alloc_msix;
static msi_release_msix_t	pch_msi_release_msix;
static msi_map_msi_t		pch_msi_map_msi;

static int
pch_msi_probe(device_t dev)
{

	/*
	 * Two paths.  FDT node: used only when ACPI is absent (FDT fallback),
	 * otherwise ofwbus duplicates the nexus (ACPI) instance.  nexus/ACPI
	 * direct child (no OFW node): match by name "pch_msi".
	 */
	if (ofw_bus_get_node(dev) != -1) {
		if (loongarch_efi_acpi_rsdp() != 0)
			return (ENXIO);
		if (!ofw_bus_is_compatible(dev, "loongson,pch-msi-1.0"))
			return (ENXIO);
	} else {
		if (strcmp(device_get_name(dev), "pch_msi") != 0)
			return (ENXIO);
	}

	device_set_desc(dev, "Loongson PCH MSI");
	return (BUS_PROBE_DEFAULT);
}

static int
pch_msi_attach(device_t dev)
{
	struct pch_msi_softc *sc;
	vm_paddr_t doorbell;
	u_int start, count;

	if (pch_msi_dev != NULL)
		return (ENXIO);
	pch_msi_dev = dev;

	sc = device_get_softc(dev);
	mtx_init(&sc->mtx, "pch_msi", NULL, MTX_SPIN);

	if (!loongarch_acpi_pch_msi_info(&doorbell, &start, &count)) {
		device_printf(dev, "no MADT MSI_PIC entry\n");
		return (ENXIO);
	}
	if (count == 0 || start + count > EIOINTC_MAX_IRQS) {
		device_printf(dev, "MSI vector range %u-%u out of bounds\n",
		    start, start + (count ? count - 1 : 0));
		return (ENXIO);
	}
	sc->doorbell = doorbell;
	sc->vec_start = start;
	sc->vec_count = count;
	sc->used = malloc(count, M_DEVBUF, M_WAITOK | M_ZERO);

	/*
	 * Register as the MSI PIC.  The inherited generic ACPI pcib MSI path
	 * resolves to ACPI_MSI_XREF (no IORT), so devices find this driver.
	 */
	if (intr_msi_register(dev, ACPI_MSI_XREF) != 0) {
		device_printf(dev, "cannot register MSI PIC\n");
		return (ENXIO);
	}

	device_printf(dev, "doorbell %#jx, MSI vectors %u-%u\n",
	    (uintmax_t)doorbell, start, start + count - 1);
	return (0);
}

/*
 * Allocate 'count' contiguous MSI vectors.  Each ISRC is the EIOINTC's
 * already-registered isrcs[vec_start + bit]; the EIOINTC handles
 * enable/disable/dispatch.
 */
static int
pch_msi_alloc_msi(device_t dev, device_t child, int count, int maxcount,
    device_t *pic, struct intr_irqsrc **srcs)
{
	struct pch_msi_softc *sc;
	struct eioic_softc *eioic;
	int beg, i;

	sc = device_get_softc(dev);
	eioic = eioic_get_softc();
	if (eioic == NULL)
		return (ENXIO);

	mtx_lock_spin(&sc->mtx);
	for (beg = 0; beg + count <= (int)sc->vec_count; beg++) {
		for (i = 0; i < count; i++)
			if (sc->used[beg + i])
				break;
		if (i == count)
			break;
	}
	if (beg + count > (int)sc->vec_count) {
		mtx_unlock_spin(&sc->mtx);
		return (ENXIO);
	}
	for (i = 0; i < count; i++) {
		sc->used[beg + i] = 1;
		srcs[i] = &eioic->isrcs[sc->vec_start + beg + i].isrc;
	}
	mtx_unlock_spin(&sc->mtx);

	*pic = dev;
	return (0);
}

static int
pch_msi_release_msi(device_t dev, device_t child, int count,
    struct intr_irqsrc **srcs)
{
	struct pch_msi_softc *sc = device_get_softc(dev);
	int i;

	mtx_lock_spin(&sc->mtx);
	for (i = 0; i < count; i++) {
		struct eioic_irqsrc *e = (struct eioic_irqsrc *)srcs[i];
		int bit = e->vec - sc->vec_start;

		if (bit >= 0 && bit < (int)sc->vec_count)
			sc->used[bit] = 0;
	}
	mtx_unlock_spin(&sc->mtx);
	return (0);
}

static int
pch_msi_alloc_msix(device_t dev, device_t child, device_t *pic,
    struct intr_irqsrc **src)
{
	struct intr_irqsrc *srcs[1];
	int error;

	error = pch_msi_alloc_msi(dev, child, 1, 1, pic, srcs);
	if (error == 0)
		*src = srcs[0];
	return (error);
}

static int
pch_msi_release_msix(device_t dev, device_t child, struct intr_irqsrc *src)
{

	return (pch_msi_release_msi(dev, child, 1, &src));
}

/*
 * Compose the MSI doorbell message: the device writes (doorbell, vector) and
 * the PCH-MSI asserts the EIOINTC vector.  The vector is the ISRC's own vec.
 */
static int
pch_msi_map_msi(device_t dev, device_t child, struct intr_irqsrc *isrc,
    uint64_t *addr, uint32_t *data)
{
	struct pch_msi_softc *sc = device_get_softc(dev);

	*addr = sc->doorbell;
	*data = ((struct eioic_irqsrc *)isrc)->vec;
	return (0);
}

static device_method_t pch_msi_methods[] = {
	DEVMETHOD(device_probe,		pch_msi_probe),
	DEVMETHOD(device_attach,	pch_msi_attach),

	/* MSI interface */
	DEVMETHOD(msi_alloc_msi,	pch_msi_alloc_msi),
	DEVMETHOD(msi_alloc_msix,	pch_msi_alloc_msix),
	DEVMETHOD(msi_release_msi,	pch_msi_release_msi),
	DEVMETHOD(msi_release_msix,	pch_msi_release_msix),
	DEVMETHOD(msi_map_msi,		pch_msi_map_msi),

	DEVMETHOD_END
};

static driver_t pch_msi_driver = {
	"pch_msi",
	pch_msi_methods,
	sizeof(struct pch_msi_softc),
};

DRIVER_MODULE(pch_msi, nexus, pch_msi_driver, 0, 0);
