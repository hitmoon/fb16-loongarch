/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2024 xiaoqiang zhao <zxq_yx_007@163.com>
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN
 * NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED
 * TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
 * LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
 * NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * Loongson LS7A PCI host controller driver.
 *
 * The 3A6000/LS7A exposes PCI config space through a non-standard "cfg1"
 * window (Linux: drivers/pci/controller/pci-loongson.c, ACPI path).  Unlike
 * standard ECAM (offset = slot<<15 | func<<12 | reg), cfg1 encodes the
 * address as:
 *
 *   devfn = (slot << 3) | func
 *   off   = (devfn << 8) | (reg & 0xff) | ((reg & 0xf00) << 16)
 *   if (bus != bus_start)                # Type 1 access (secondary bus)
 *       off |= (1 << 28) | ((bus - bus_start) << 16)
 *
 * The BIT(28) Type-1 indicator means secondary-bus accesses live at offset
 * 256MB and above, so the ECAM window must be larger than the generic 256MB
 * standard-ECAM window.  This driver allocates that extended window itself
 * (via PCIE_CUSTOM_CONFIG_SPACE_QUIRK) and provides read/write_config with the
 * cfg1 layout, inheriting everything else (ACPI _BBN/_SEG/_CRS/_CCA, MCFG,
 * _PRT, MSI routing) from the generic ACPI host bridge.
 *
 * This driver claims only ACPI PCI root bridges whose MCFG OEM id is "LOONGS"
 * (the same signature Linux keys on), so it is inert everywhere else; the
 * generic ACPI driver and QEMU's FDT host bridge are unaffected.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/endian.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/rman.h>
#include <sys/types.h>

#include <contrib/dev/acpica/include/acpi.h>
#include <contrib/dev/acpica/include/accommon.h>

#include <dev/acpica/acpivar.h>
#include <dev/acpica/acpi_pcibvar.h>

#include <dev/pci/pcireg.h>
#include <dev/pci/pcivar.h>
#include <dev/pci/pcib_private.h>
#include <dev/pci/pci_host_generic.h>
#include <dev/pci/pci_host_generic_acpi.h>

#include "pcib_if.h"

/* cfg1 address-space layout (from Linux pci-loongson.c, ACPI FLAG_CFG1 path). */
#define	LOONGSON_CFG1_DEVFN_SHIFT	8
#define	LOONGSON_CFG1_BUS_SHIFT		16
#define	LOONGSON_CFG1_TYPE1		(1UL << 28)	/* set for secondary buses */
#define	LOONGSON_CFG1_REG_EXT_SHIFT	16		/* reg[11:8] -> bits[27:24] */

/* Phantom root-bus devices (Linux pdev_may_exist): slots 9-20, func > 0. */
#define	LOONGSON_HIDDEN_LO	9
#define	LOONGSON_HIDDEN_HI	20

static device_probe_t		loongson_pcib_probe;
static device_attach_t		loongson_pcib_attach;
static pcib_read_config_t	loongson_pcib_read_config;
static pcib_write_config_t	loongson_pcib_write_config;

/*
 * Compute the offset within the cfg1 window for a config access.
 * Root bus (busrel == 0) is a Type 0 access (no TYPE1 bit); any other bus is
 * a Type 1 access (TYPE1 bit + relative bus number at [23:16]).
 */
static __inline uint64_t
loongson_cfg1_offset(u_int busrel, u_int slot, u_int func, u_int reg)
{
	uint64_t off;
	u_int devfn;

	devfn = (slot << 3) | (func & 7);
	off = ((uint64_t)devfn << LOONGSON_CFG1_DEVFN_SHIFT) | (reg & 0xff);
	if (reg & 0xf00)
		off |= (uint64_t)(reg & 0xf00) << LOONGSON_CFG1_REG_EXT_SHIFT;
	if (busrel != 0)
		off |= LOONGSON_CFG1_TYPE1 |
		    ((uint64_t)busrel << LOONGSON_CFG1_BUS_SHIFT);
	return (off);
}

/* Root-bus phantom-device filter: slots 9-20, function > 0 do not exist. */
static __inline bool
loongson_pdev_hidden(u_int busrel, u_int slot, u_int func)
{

	return (busrel == 0 && slot >= LOONGSON_HIDDEN_LO &&
	    slot <= LOONGSON_HIDDEN_HI && func > 0);
}

static int
loongson_pcib_probe(device_t dev)
{
	ACPI_DEVICE_INFO *devinfo;
	ACPI_TABLE_HEADER *hdr;
	ACPI_HANDLE h;
	int root;

	if (acpi_disabled("pcib") || (h = acpi_get_handle(dev)) == NULL ||
	    ACPI_FAILURE(AcpiGetObjectInfo(h, &devinfo)))
		return (ENXIO);
	root = (devinfo->Flags & ACPI_PCI_ROOT_BRIDGE) != 0;
	AcpiOsFree(devinfo);
	if (!root)
		return (ENXIO);

	/* Claim only Loongson firmware (MCFG OEM id "LOONGS"), as Linux does. */
	if (ACPI_FAILURE(AcpiGetTable(ACPI_SIG_MCFG, 1, &hdr)))
		return (ENXIO);
	if (strncmp(hdr->OemId, "LOONGS", ACPI_OEM_ID_SIZE) != 0)
		return (ENXIO);

	device_set_desc(dev, "Loongson PCI host controller");
	return (BUS_PROBE_SPECIFIC);
}

/* Look up the MCFG base address for a given PCI segment. */
static int
loongson_mcfg_base(int segment, rman_res_t *basep)
{
	ACPI_TABLE_HEADER *hdr;
	ACPI_MCFG_ALLOCATION *mcfg, *end;
	ACPI_STATUS status;

	status = AcpiGetTable(ACPI_SIG_MCFG, 1, &hdr);
	if (ACPI_FAILURE(status))
		return (ENXIO);
	end = (ACPI_MCFG_ALLOCATION *)((char *)hdr + hdr->Length);
	mcfg = (ACPI_MCFG_ALLOCATION *)((ACPI_TABLE_MCFG *)hdr + 1);
	while (mcfg < end) {
		if (mcfg->PciSegment == segment) {
			*basep = mcfg->Address;
			return (0);
		}
		mcfg++;
	}
	return (ENOENT);
}

static int
loongson_pcib_attach(device_t dev)
{
	struct generic_pcie_acpi_softc *sc;
	rman_res_t base, start, end;
	int error, rid;

	sc = device_get_softc(dev);

	/*
	 * Take over config-space allocation: the generic core will skip its own
	 * ECAM rid-0 alloc, and we map the larger cfg1 window below.
	 */
	sc->base.quirks |= PCIE_CUSTOM_CONFIG_SPACE_QUIRK |
	    PCIE_ECAM_LOONGSON_QUIRK;

	error = pci_host_generic_acpi_init(dev);
	if (error != 0)
		return (error);

	/*
	 * Size the config window for cfg1.  The generic ACPI init added rid 0
	 * as a standard 256MB ECAM window, but cfg1 Type-1 accesses use BIT(28)
	 * (offset >= 256MB), so extend it.  Mirrors Linux's cfgres.end:
	 *   end = base + ((bus_end+1) << 16) - 1;
	 *   end |= BIT(28) | ((0xfff & 0xf00) << 16);
	 */
	if (loongson_mcfg_base(sc->base.ecam, &base) != 0) {
		device_printf(dev, "cannot locate MCFG base for segment %d\n",
		    sc->base.ecam);
		return (ENXIO);
	}
	start = base + ((rman_res_t)sc->base.bus_start <<
	    LOONGSON_CFG1_BUS_SHIFT);
	end = base + (((rman_res_t)sc->base.bus_end + 1) <<
	    LOONGSON_CFG1_BUS_SHIFT) - 1;
	end |= LOONGSON_CFG1_TYPE1 |
	    ((rman_res_t)(PCIE_REGMAX & 0xf00) << LOONGSON_CFG1_REG_EXT_SHIFT);

	if (bus_set_resource(dev, SYS_RES_MEMORY, 0, start, end - start + 1) != 0) {
		device_printf(dev, "cannot set cfg1 config window\n");
		return (ENXIO);
	}
	rid = 0;
	sc->base.res = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &rid,
	    RF_ACTIVE);
	if (sc->base.res == NULL) {
		device_printf(dev, "cannot allocate cfg1 config window\n");
		return (ENXIO);
	}
	if (bootverbose)
		device_printf(dev, "cfg1 config window %jx-%jx\n", start, end);

	device_add_child(dev, "pci", DEVICE_UNIT_ANY);
	bus_attach_children(dev);
	return (0);
}

static uint32_t
loongson_pcib_read_config(device_t dev, u_int bus, u_int slot, u_int func,
    u_int reg, int bytes)
{
	struct generic_pcie_acpi_softc *sc;
	uint64_t off;
	uint32_t data;
	u_int busrel;

	sc = device_get_softc(dev);
	if ((bus < sc->base.bus_start) || (bus > sc->base.bus_end))
		return (~0U);
	if ((slot > PCI_SLOTMAX) || (func > PCI_FUNCMAX) || (reg > PCIE_REGMAX))
		return (~0U);
	if ((bytes != 1 && bytes != 2 && bytes != 4) ||
	    (reg & (bytes - 1)) != 0)
		return (~0U);

	busrel = bus - sc->base.bus_start;
	if (loongson_pdev_hidden(busrel, slot, func))
		return (~0U);

	off = loongson_cfg1_offset(busrel, slot, func, reg);
	switch (bytes) {
	case 1:
		data = bus_read_1(sc->base.res, off);
		break;
	case 2:
		data = le16toh(bus_read_2(sc->base.res, off));
		break;
	case 4:
		data = le32toh(bus_read_4(sc->base.res, off));
		break;
	default:
		return (~0U);
	}
	return (data);
}

static void
loongson_pcib_write_config(device_t dev, u_int bus, u_int slot, u_int func,
    u_int reg, uint32_t val, int bytes)
{
	struct generic_pcie_acpi_softc *sc;
	uint64_t off;
	u_int busrel;

	sc = device_get_softc(dev);
	if ((bus < sc->base.bus_start) || (bus > sc->base.bus_end))
		return;
	if ((slot > PCI_SLOTMAX) || (func > PCI_FUNCMAX) || (reg > PCIE_REGMAX))
		return;
	if ((bytes != 1 && bytes != 2 && bytes != 4) ||
	    (reg & (bytes - 1)) != 0)
		return;

	busrel = bus - sc->base.bus_start;
	if (loongson_pdev_hidden(busrel, slot, func))
		return;

	/*
	 * Protect LS7A integrated GPU (slot 6) from PCI BAR sizing.
	 * Writing the command register (reg 0x04) to disable MEMEN during
	 * BAR sizing also gates the prefetchable memory window
	 * (0xe4800000000, used for framebuffer scanout), making CPU
	 * accesses return 0xffffffff (PCIe UR).  Block cmdreg and BAR
	 * writes on slot 6 func 0-2.
	 */
	if (busrel == 0 && slot == 6 && func <= 2 &&
	    (reg == PCIR_COMMAND ||
	    (reg >= PCIR_BAR(0) && reg <= PCIR_BAR(5) + 3)))
		return;

	off = loongson_cfg1_offset(busrel, slot, func, reg);
	switch (bytes) {
	case 1:
		bus_write_1(sc->base.res, off, val);
		break;
	case 2:
		bus_write_2(sc->base.res, off, htole16(val));
		break;
	case 4:
		bus_write_4(sc->base.res, off, htole32(val));
		break;
	default:
		break;
	}
}

static device_method_t loongson_pcib_methods[] = {
	DEVMETHOD(device_probe,		loongson_pcib_probe),
	DEVMETHOD(device_attach,	loongson_pcib_attach),

	/* pcib interface */
	DEVMETHOD(pcib_read_config,	loongson_pcib_read_config),
	DEVMETHOD(pcib_write_config,	loongson_pcib_write_config),

	DEVMETHOD_END
};

DEFINE_CLASS_1(pcib, loongson_pcib_driver, loongson_pcib_methods,
    sizeof(struct generic_pcie_acpi_softc), generic_pcie_acpi_driver);

DRIVER_MODULE(loongson_pcib, acpi, loongson_pcib_driver, 0, 0);
