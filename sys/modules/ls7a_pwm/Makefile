.PATH: ${SRCTOP}/sys/dev/loongson

KMOD=	ls7a_pwm
SRCS=	ls7a_pwm.c acpi_if.h bus_if.h device_if.h opt_acpi.h opt_platform.h

.if !defined(KERNBUILDDIR)
CFLAGS+=	-DDEV_ACPI
.endif

.include <bsd.kmod.mk>
