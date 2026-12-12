# Kernel module build (BSD make, on FreeBSD with kernel sources in
# /usr/src or SYSDIR pointing at them).

.PATH: ${.CURDIR}/../common

# Installed beside the other third-party modules, not in /boot/kernel.
KMODDIR?=	/boot/modules

KMOD=	rpifreq
SRCS=	rpifreq.c rpifreq_fw.c rpifreq_mbox.c rpifreq_sysctl.c
SRCS+=	rpifreq_prop.c rpifreq_levels.c rpifreq_mbox_hw.c
SRCS+=	rpifreq_gencmd.c rpifreq_ident.c
SRCS+=	rpisoc_board.c rpisoc_detect.c rpisoc_gencmd.c rpisoc_fwq.c rpisoc_fwtext.c
SRCS+=	device_if.h bus_if.h cpufreq_if.h ofw_bus_if.h

CFLAGS+= -I${.CURDIR}/../common

.include <bsd.kmod.mk>
