# Test-only kernel module (BSD make, FreeBSD with kernel sources): software
# wires through the SoC's internal pulls, a mirror for the SPI loop-back and
# a bit-banged I2C master for the BSC slave.  Not part of `make modules` or
# `make install`; build it with `make softwire` at the top or `make` here.

.PATH: ${.CURDIR}/../../driver/common ${.CURDIR}/../../driver/rpibscs

KMOD=	softwire
SRCS=	softwire.c softwire_run.c softwire_sysctl.c
SRCS+=	softwire_args.c softwire_i2c.c softwire_mirror.c softwire_pull.c
SRCS+=	softwire_text.c
# Shared with rpibscs: the ranges translation of /soc and the GPFSEL decode.
SRCS+=	rpibscs_fdt.c rpibscs_ranges.c rpibscs_pin.c
SRCS+=	rpisoc_board.c rpisoc_detect.c
SRCS+=	device_if.h bus_if.h ofw_bus_if.h

CFLAGS+= -I${.CURDIR}/../../driver/common -I${.CURDIR}/../../driver/rpibscs

.include <bsd.kmod.mk>
