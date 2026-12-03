# Kernel module build (BSD make, on FreeBSD with kernel sources in
# /usr/src or SYSDIR pointing at them).

.PATH: ${.CURDIR}/../common

# Installed beside the other third-party modules, not in /boot/kernel.
KMODDIR?=	/boot/modules

KMOD=	rpiwdog
SRCS=	rpiwdog.c rpiwdog_hw.c rpiwdog_sysctl.c
SRCS+=	rpisoc_board.c rpisoc_detect.c
SRCS+=	device_if.h bus_if.h ofw_bus_if.h

CFLAGS+= -I${.CURDIR}/../common

.include <bsd.kmod.mk>
