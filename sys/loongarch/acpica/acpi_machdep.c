/*-
 * Copyright (c) 2001 Mitsuru IWASAKI
 * Copyright (c) 2024 The FreeBSD Foundation
 * All rights reserved.
 *
 * This software was developed by Semihalf.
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
 * HOWEVER CAUSED AND ON SUCH THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * LoongArch ACPI machine-dependent layer, modeled on arm64.
 * acpi_find_table() does a direct RSDP->XSDT walk (no AcpiInitializeTables
 * dependency) so the uart console can find the SPCR early, before the ACPI
 * driver attaches.
 */

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/systm.h>

#include <vm/vm.h>
#include <vm/pmap.h>

#include <machine/machdep.h>
#include <machine/pci_cfgreg.h>

#include <contrib/dev/acpica/include/acpi.h>
#include <contrib/dev/acpica/include/accommon.h>
#include <contrib/dev/acpica/include/actables.h>
#include <contrib/dev/acpica/include/actbl2.h>

#include <dev/acpica/acpivar.h>

int
acpi_machdep_init(device_t dev)
{

	return (0);
}

int
acpi_machdep_quirks(int *quirks)
{

	return (0);
}

static void *
map_table(vm_paddr_t pa, const char *sig)
{
	ACPI_TABLE_HEADER *header;
	vm_size_t length;
	void *table;

	header = pmap_mapbios(pa, sizeof(ACPI_TABLE_HEADER));
	if (strncmp(header->Signature, sig, ACPI_NAMESEG_SIZE) != 0) {
		pmap_unmapbios(header, sizeof(ACPI_TABLE_HEADER));
		return (NULL);
	}
	length = header->Length;
	pmap_unmapbios(header, sizeof(ACPI_TABLE_HEADER));

	table = pmap_mapbios(pa, length);
	if (ACPI_FAILURE(AcpiUtChecksum(table, length))) {
		if (bootverbose)
			printf("ACPI: Failed checksum for table %s\n", sig);
#if (ACPI_CHECKSUM_ABORT)
		pmap_unmapbios(table, length);
		return (NULL);
#endif
	}
	return (table);
}

/*
 * See if a given ACPI table is the requested table.  Returns 1 if it
 * matches or zero on failure.
 */
static int
probe_table(vm_paddr_t address, const char *sig)
{
	ACPI_TABLE_HEADER *table;

	table = pmap_mapbios(address, sizeof(ACPI_TABLE_HEADER));
	if (table == NULL) {
		if (bootverbose)
			printf("ACPI: Failed to map table at 0x%jx\n",
			    (uintmax_t)address);
		return (0);
	}

	if (strncmp(table->Signature, sig, ACPI_NAMESEG_SIZE) != 0) {
		pmap_unmapbios(table, sizeof(ACPI_TABLE_HEADER));
		return (0);
	}
	pmap_unmapbios(table, sizeof(ACPI_TABLE_HEADER));
	return (1);
}

/* Unmap a table previously mapped via acpi_map_table(). */
void
acpi_unmap_table(void *table)
{
	ACPI_TABLE_HEADER *header;

	header = (ACPI_TABLE_HEADER *)table;
	pmap_unmapbios(table, header->Length);
}

/*
 * Try to map a table at a given physical address previously returned
 * by acpi_find_table().
 */
void *
acpi_map_table(vm_paddr_t pa, const char *sig)
{

	return (map_table(pa, sig));
}

/*
 * Return the physical address of the requested table or zero if one
 * is not found.  Direct walk: RSDP -> XSDT -> table by signature.
 */
vm_paddr_t
acpi_find_table(const char *sig)
{

	ACPI_PHYSICAL_ADDRESS rsdp_ptr;
	ACPI_TABLE_RSDP *rsdp;
	ACPI_TABLE_XSDT *xsdt;
	ACPI_TABLE_HEADER *table;
	vm_paddr_t addr;
	int i, count;

	if (resource_disabled("acpi", 0))
		return (0);

	if ((rsdp_ptr = AcpiOsGetRootPointer()) == 0) {
		return (0);
	}
	rsdp = pmap_mapbios(rsdp_ptr, sizeof(ACPI_TABLE_RSDP));
	if (rsdp == NULL) {
		return (0);
	}


	addr = 0;
	if (rsdp->Revision >= 2 && rsdp->XsdtPhysicalAddress != 0) {
		if (AcpiUtChecksum((UINT8 *)rsdp, ACPI_RSDP_XCHECKSUM_LENGTH)) {
			pmap_unmapbios(rsdp, sizeof(ACPI_TABLE_RSDP));
			return (0);
		}
		xsdt = map_table(rsdp->XsdtPhysicalAddress, ACPI_SIG_XSDT);
		if (xsdt == NULL) {
			pmap_unmapbios(rsdp, sizeof(ACPI_TABLE_RSDP));
			return (0);
		}
		count = (xsdt->Header.Length - sizeof(ACPI_TABLE_HEADER)) /
		    sizeof(UINT64);
		for (i = 0; i < count; i++) {
			ACPI_TABLE_HEADER *h;
			h = pmap_mapbios(xsdt->TableOffsetEntry[i], 4);
			if (h != NULL) {
				pmap_unmapbios(h, 4);
			}
			if (probe_table(xsdt->TableOffsetEntry[i], sig)) {
				addr = xsdt->TableOffsetEntry[i];
				break;
			}
		}
		acpi_unmap_table(xsdt);
	} else {
	}
	pmap_unmapbios(rsdp, sizeof(ACPI_TABLE_RSDP));

	if (addr == 0) {
		return (0);
	}

	/* Verify the full table maps and checksums. */
	table = map_table(addr, sig);
	if (table == NULL)
		return (0);
	acpi_unmap_table(table);

	return (addr);
}

/*
 * Map a generic ACPI address into bus space.  Stub for now -- not needed
 * for the console path; will be filled in when the ACPI bus driver lands.
 */
int
acpi_map_addr(struct acpi_generic_address *addr, bus_space_tag_t *tag,
    bus_space_handle_t *handle, bus_size_t size)
{

	return (ENXIO);
}

/*
 * Stubs for ACPI subsystem symbols that are referenced at link time but
 * not yet implemented on LoongArch.  These are enough for the console
 * (SPCR) path; full implementations come with the ACPI bus driver.
 */

/* PCI config space (MCFG) -- not wired yet. */
int
pci_cfgregopen(void)
{
	return (0);
}

uint32_t
pci_cfgregread(int domain, int bus, int slot, int func, int reg, int bytes)
{
	return (0);
}

void
pci_cfgregwrite(int domain, int bus, int slot, int func, int reg,
    uint32_t data, int bytes)
{
}

/* ACPI S-state sleep/wake -- not supported yet. */
int
acpi_sleep_machdep(struct acpi_softc *sc, int state)
{
	return (0);
}

int
acpi_wakeup_machdep(struct acpi_softc *sc, int state, int sleep_result,
    int flags)
{
	return (0);
}

/* APEI NMI handler -- NULL (not registered). */
int (*apei_nmi)(void);

/*
 * LoongArch MADT (APIC) walker.  On ACPI systems the MADT describes CPUs and
 * interrupt controllers as subtables: CORE_PIC (CPU), BIO_PIC (EIOINTC),
 * MSI_PIC (PCH MSI), LPC_PIC (LPC), LIO_PIC.  This provides CPU enumeration
 * for mp_machdep; the EIOINTC base address (BIO_PIC) will be used by the
 * eioic ACPI driver.
 */

struct la_madt_cpu_ctx {
	bool	(*cb)(u_int coreid, u_int acpi_id);
	int	count;
};

static void
la_madt_cpu_handler(ACPI_SUBTABLE_HEADER *entry, void *arg)
{
	struct la_madt_cpu_ctx *ctx;
	ACPI_MADT_CORE_PIC *cpu;

	if (entry->Type != ACPI_MADT_TYPE_CORE_PIC)
		return;
	cpu = (ACPI_MADT_CORE_PIC *)entry;
	if ((cpu->Flags & ACPI_MADT_ENABLED) == 0)
		return;
	ctx = (struct la_madt_cpu_ctx *)arg;
	ctx->count++;
	if (ctx->cb != NULL)
		ctx->cb(cpu->CoreId, cpu->ProcessorId);
}

static void
la_madt_walk(acpi_subtable_handler *handler, void *arg)
{
	ACPI_TABLE_MADT *madt;
	vm_paddr_t pa;

	pa = acpi_find_table(ACPI_SIG_MADT);
	if (pa == 0)
		return;
	madt = acpi_map_table(pa, ACPI_SIG_MADT);
	if (madt == NULL)
		return;
	acpi_walk_subtables(madt + 1, (char *)madt + madt->Header.Length,
	    handler, arg);
	acpi_unmap_table(madt);
}

/* Number of enabled CPUs (CORE_PIC entries) in the MADT. */
int
loongarch_acpi_madt_cpu_count(void)
{
	struct la_madt_cpu_ctx ctx = { .cb = NULL, .count = 0 };

	la_madt_walk(la_madt_cpu_handler, &ctx);
	return (ctx.count);
}

/* Call cb(coreid, acpi_id) for each enabled CPU in the MADT. */
void
loongarch_acpi_madt_foreach_cpu(bool (*cb)(u_int coreid, u_int acpi_id))
{
	struct la_madt_cpu_ctx ctx = { .cb = cb, .count = 0 };

	la_madt_walk(la_madt_cpu_handler, &ctx);
}

static bool
la_pptt_is_leaf(const ACPI_TABLE_HEADER *hdr, uint32_t off)
{
	const ACPI_SUBTABLE_HEADER *sub;
	const ACPI_PPTT_PROCESSOR *proc;
	uint32_t pos;

	for (pos = sizeof(ACPI_TABLE_HEADER);
	    pos + sizeof(ACPI_SUBTABLE_HEADER) <= hdr->Length;
	    pos += sub->Length) {
		sub = (const ACPI_SUBTABLE_HEADER *)((const char *)hdr + pos);
		if (sub->Length < sizeof(ACPI_SUBTABLE_HEADER) ||
		    pos + sub->Length > hdr->Length)
			break;
		if (sub->Type == ACPI_PPTT_TYPE_PROCESSOR &&
		    sub->Length >= sizeof(ACPI_PPTT_PROCESSOR)) {
			proc = (const ACPI_PPTT_PROCESSOR *)sub;
			if (proc->Parent == off)
				return (false);
		}
	}
	return (true);
}

bool
loongarch_acpi_pptt_cpu_topo(u_int acpi_id, uint32_t *pkg_id, uint32_t *core_id,
    bool *is_thread)
{
	const ACPI_TABLE_HEADER *hdr;
	const ACPI_SUBTABLE_HEADER *sub;
	const ACPI_PPTT_PROCESSOR *proc, *leaf, *cur, *parent;
	vm_paddr_t pa;
	uint32_t off, leaf_off, cur_off;
	int hops;

	pa = acpi_find_table(ACPI_SIG_PPTT);
	if (pa == 0)
		return (false);
	hdr = acpi_map_table(pa, ACPI_SIG_PPTT);
	if (hdr == NULL)
		return (false);
	if (hdr->Length < sizeof(ACPI_TABLE_HEADER)) {
		acpi_unmap_table(__DECONST(void *, hdr));
		return (false);
	}

	leaf = NULL;
	leaf_off = 0;
	for (off = sizeof(ACPI_TABLE_HEADER);
	    off + sizeof(ACPI_SUBTABLE_HEADER) <= hdr->Length;
	    off += sub->Length) {
		sub = (const ACPI_SUBTABLE_HEADER *)((const char *)hdr + off);
		if (sub->Length < sizeof(ACPI_SUBTABLE_HEADER) ||
		    off + sub->Length > hdr->Length)
			break;
		if (sub->Type != ACPI_PPTT_TYPE_PROCESSOR ||
		    sub->Length < sizeof(ACPI_PPTT_PROCESSOR))
			continue;
		proc = (const ACPI_PPTT_PROCESSOR *)sub;
		if ((proc->Flags & ACPI_PPTT_ACPI_PROCESSOR_ID_VALID) == 0 ||
		    proc->AcpiProcessorId != acpi_id)
			continue;
		if ((proc->Flags & ACPI_PPTT_ACPI_LEAF_NODE) != 0 ||
		    la_pptt_is_leaf(hdr, off)) {
			leaf = proc;
			leaf_off = off;
			break;
		}
	}
	if (leaf == NULL) {
		acpi_unmap_table(__DECONST(void *, hdr));
		return (false);
	}

	if ((leaf->Flags & ACPI_PPTT_ACPI_PROCESSOR_IS_THREAD) != 0 &&
	    leaf->Parent >= sizeof(ACPI_TABLE_HEADER) &&
	    leaf->Parent + sizeof(ACPI_PPTT_PROCESSOR) <= hdr->Length) {
		*core_id = leaf->Parent;
		*is_thread = true;
	} else {
		*core_id = leaf_off;
		*is_thread = false;
	}

	cur_off = leaf_off;
	for (hops = 0; hops < 16; hops++) {
		cur = (const ACPI_PPTT_PROCESSOR *)((const char *)hdr + cur_off);
		if ((cur->Flags & ACPI_PPTT_PHYSICAL_PACKAGE) != 0 ||
		    cur->Parent == 0 ||
		    cur->Parent < sizeof(ACPI_TABLE_HEADER) ||
		    cur->Parent + sizeof(ACPI_PPTT_PROCESSOR) > hdr->Length)
			break;
		parent = (const ACPI_PPTT_PROCESSOR *)
		    ((const char *)hdr + cur->Parent);
		if (parent->Header.Type != ACPI_PPTT_TYPE_PROCESSOR)
			break;
		cur_off = cur->Parent;
	}
	*pkg_id = cur_off;

	acpi_unmap_table(__DECONST(void *, hdr));
	return (true);
}

/*
 * MADT BIO_PIC (PCH-PIC) lookup.  On single-node 3A6000 there is one
 * BIO_PIC entry describing the PCH-PIC: its MMIO register base, window
 * size and GSI base.  The pch_pic driver needs these to instantiate on
 * ACPI (it has no FDT node there).  vec_base is 0 for the root PCH-PIC,
 * matching Linux's pch_pic_acpi_init().
 */
struct la_madt_biopic_ctx {
	bool		found;
	vm_paddr_t	addr;
	u_int		size;
	u_int		gsi_base;
};

static void
la_madt_biopic_handler(ACPI_SUBTABLE_HEADER *entry, void *arg)
{
	struct la_madt_biopic_ctx *ctx;
	ACPI_MADT_BIO_PIC *bio;

	if (entry->Type != ACPI_MADT_TYPE_BIO_PIC)
		return;
	ctx = (struct la_madt_biopic_ctx *)arg;
	if (ctx->found)
		return;
	bio = (ACPI_MADT_BIO_PIC *)entry;
	ctx->found = true;
	ctx->addr = (vm_paddr_t)bio->Address;
	ctx->size = bio->Size;
	ctx->gsi_base = bio->GsiBase;
}

bool
loongarch_acpi_pch_pic_info(vm_paddr_t *addr, u_int *size, u_int *gsi_base)
{
	struct la_madt_biopic_ctx ctx = { .found = false };

	la_madt_walk(la_madt_biopic_handler, &ctx);
	if (!ctx.found)
		return (false);
	if (addr != NULL)
		*addr = ctx.addr;
	if (size != NULL)
		*size = ctx.size;
	if (gsi_base != NULL)
		*gsi_base = ctx.gsi_base;
	return (true);
}

/*
 * MADT MSI_PIC (PCH-MSI) lookup.  The MSI_PIC subtable describes the PCH-MSI
 * doorbell: the MMIO address a device writes to raise an MSI, and the EIOINTC
 * vector range [Start, Start+Count) used for MSI.  The pch_msi driver needs
 * these to allocate MSI vectors and compose the doorbell message.
 */
struct la_madt_msipic_ctx {
	bool		found;
	vm_paddr_t	doorbell;
	u_int		start;
	u_int		count;
};

static void
la_madt_msipic_handler(ACPI_SUBTABLE_HEADER *entry, void *arg)
{
	struct la_madt_msipic_ctx *ctx;
	ACPI_MADT_MSI_PIC *msi;

	if (entry->Type != ACPI_MADT_TYPE_MSI_PIC)
		return;
	ctx = (struct la_madt_msipic_ctx *)arg;
	if (ctx->found)
		return;
	msi = (ACPI_MADT_MSI_PIC *)entry;
	ctx->found = true;
	ctx->doorbell = (vm_paddr_t)msi->MsgAddress;
	ctx->start = msi->Start;
	ctx->count = msi->Count;
}

bool
loongarch_acpi_pch_msi_info(vm_paddr_t *doorbell, u_int *start, u_int *count)
{
	struct la_madt_msipic_ctx ctx = { .found = false };

	la_madt_walk(la_madt_msipic_handler, &ctx);
	if (!ctx.found)
		return (false);
	if (doorbell != NULL)
		*doorbell = ctx.doorbell;
	if (start != NULL)
		*start = ctx.start;
	if (count != NULL)
		*count = ctx.count;
	return (true);
}

/*
 * Stubs for the ARM IORT (I/O Remapping Table) functions referenced by the
 * generic ACPI PCI host bridge driver.  LoongArch has no IORT; returning
 * ENOENT makes the PCI code fall back to default interrupt/MSI routing.
 */
int
acpi_iort_map_pci_msi(u_int seg, u_int rid, intptr_t *xref, u_int *devid)
{

	return (ENOENT);
}

int
acpi_iort_map_pci_smmuv3(u_int seg, u_int rid, uint64_t *xref, u_int *devid)
{

	return (ENOENT);
}
