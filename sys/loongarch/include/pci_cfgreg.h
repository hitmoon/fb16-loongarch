/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2024 Xiaoqiang Zhao <zhaoxiaoqiang007@gmail.com>
 */

/*
 * Stub PCI config register header for ACPI compilation.  LoongArch PCI
 * config space access via ACPI MCFG will be implemented when the ACPI
 * PCI bus driver is wired in.
 */

#ifndef	_MACHINE_PCI_CFGREG_H
#define	_MACHINE_PCI_CFGREG_H

/*
 * Declarations for the stub implementations in acpica/acpi_machdep.c;
 * referenced by the MI ACPICA code (OsdHardware.c, acpi_pcib_acpi.c,
 * acpi_pci_link.c).
 */
int		pci_cfgregopen(void);
uint32_t	pci_cfgregread(int, int, int, int, int, int);
void		pci_cfgregwrite(int, int, int, int, int, uint32_t, int);

#endif /* !_MACHINE_PCI_CFGREG_H */
