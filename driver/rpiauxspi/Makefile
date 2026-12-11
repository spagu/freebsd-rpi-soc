# Kernel module build (BSD make, on FreeBSD with kernel sources in
# /usr/src or SYSDIR pointing at them).

.PATH: ${.CURDIR}/../common

# Installed beside the other third-party modules, not in /boot/kernel.
KMODDIR?=	/boot/modules

KMOD=	rpiauxspi
SRCS=	rpiauxspi.c rpiauxspi_xfer.c rpiauxspi_fw.c rpiauxspi_pin.c
SRCS+=	rpiauxspi_hw.c
SRCS+=	rpisoc_board.c rpisoc_detect.c
SRCS+=	device_if.h bus_if.h ofw_bus_if.h spibus_if.h

CFLAGS+= -I${.CURDIR}/../common

.include <bsd.kmod.mk>
