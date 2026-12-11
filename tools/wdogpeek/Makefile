# Test-only kernel module (BSD make, FreeBSD with kernel sources): a
# read-only view of the BCM PM watchdog timer where bcmwd holds the block.
# Not part of `make modules` or `make install`.

KMOD=	wdogpeek
SRCS=	wdogpeek.c
SRCS+=	device_if.h bus_if.h

.include <bsd.kmod.mk>
