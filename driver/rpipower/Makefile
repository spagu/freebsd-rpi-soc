# Kernel module build (BSD make, on FreeBSD with kernel sources in
# /usr/src or SYSDIR pointing at them).

.PATH: ${.CURDIR}/../common

# Installed beside the other third-party modules, not in /boot/kernel.
KMODDIR?=	/boot/modules

KMOD=	rpipower
SRCS=	rpipower.c rpipower_fw.c rpipower_sysctl.c
SRCS+=	rpipower_dom.c rpipower_prop.c rpipower_throttled.c
SRCS+=	rpisoc_board.c rpisoc_detect.c rpisoc_gencmd.c rpisoc_fwq.c rpisoc_fwtext.c
SRCS+=	device_if.h bus_if.h ofw_bus_if.h

CFLAGS+= -I${.CURDIR}/../common

.include <bsd.kmod.mk>
