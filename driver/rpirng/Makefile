# Kernel module build (BSD make, on FreeBSD with kernel sources in
# /usr/src or SYSDIR pointing at them).

.PATH: ${.CURDIR}/../common

KMOD=	rpirng
SRCS=	rpirng.c rpirng_hw.c rpirng_sysctl.c
SRCS+=	rpisoc_board.c rpisoc_detect.c

CFLAGS+= -I${.CURDIR}/../common

.include <bsd.kmod.mk>
