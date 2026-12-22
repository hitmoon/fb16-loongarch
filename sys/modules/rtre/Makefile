.PATH: ${SRCTOP}/sys/dev/rtre

KMOD=	if_rtre
SRCS=	if_rtre.c device_if.h bus_if.h pci_if.h opt_inet.h opt_inet6.h

CFLAGS+=	-DENABLE_INTERRUPT_MITIGATIN
CWARNFLAGS+=	-Wno-error=pointer-sign -Wno-error=format-invalid-specifier -Wno-error=format-extra-args -Wno-error=address-of-packed-member -Wno-error=implicit-function-declaration -Wno-error=enum-compare -Wno-error=format -Wno-error=incompatible-pointer-types-discards-qualifiers

.include <bsd.kmod.mk>
