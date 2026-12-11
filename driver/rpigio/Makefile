# Kernel module build (BSD make, on FreeBSD with kernel sources in
# /usr/src or SYSDIR pointing at them).

.PATH: ${.CURDIR}/../common

# Installed beside the other third-party modules, not in /boot/kernel.
KMODDIR?=	/boot/modules

KMOD=	rpigio
SRCS=	rpigio.c rpigio_pin.c rpigio_rule.c
SRCS+=	rpisoc_board.c rpisoc_detect.c
SRCS+=	device_if.h bus_if.h gpio_if.h gpiobus_if.h ofw_bus_if.h opt_platform.h

CFLAGS+= -I${.CURDIR}/../common

.include <bsd.kmod.mk>
