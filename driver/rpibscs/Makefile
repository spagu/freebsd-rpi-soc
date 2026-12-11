# Kernel module build (BSD make, on FreeBSD with kernel sources in
# /usr/src or SYSDIR pointing at them).

.PATH: ${.CURDIR}/../common

# Installed beside the other third-party modules, not in /boot/kernel.
KMODDIR?=	/boot/modules

KMOD=	rpibscs
SRCS=	rpibscs.c rpibscs_ctl.c rpibscs_dev.c rpibscs_fdt.c rpibscs_sysctl.c
SRCS+=	rpibscs_hw.c rpibscs_pin.c rpibscs_ranges.c rpibscs_ring.c
SRCS+=	rpisoc_board.c rpisoc_detect.c
SRCS+=	device_if.h bus_if.h ofw_bus_if.h

CFLAGS+= -I${.CURDIR}/../common

.include <bsd.kmod.mk>
