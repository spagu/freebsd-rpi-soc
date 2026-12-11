# Kernel module build (BSD make, on FreeBSD with kernel sources in
# /usr/src or SYSDIR pointing at them).

.PATH: ${.CURDIR}/../common

# Installed beside the other third-party modules, not in /boot/kernel.
KMODDIR?=	/boot/modules

KMOD=	rpipmic
SRCS=	rpipmic.c rpipmic_hw.c rpipmic_sysctl.c rpipmic_conv.c
SRCS+=	rpisoc_board.c rpisoc_detect.c
SRCS+=	device_if.h bus_if.h iicbus_if.h ofw_bus_if.h opt_platform.h

CFLAGS+= -I${.CURDIR}/../common

.include <bsd.kmod.mk>
