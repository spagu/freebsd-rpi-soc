# All modules (BSD make, on FreeBSD with kernel sources in /usr/src or
# SYSDIR pointing at them).

# Boards with a device tree: BCM2836 (Pi 2 B v1.1, armv7) to BCM2711.
SUBDIR=	rpitemp rpipower rpiclk rpibscs rpiauxspi rpipmic

# Pi 5 only, which is arm64; rpifreq uses arm64 cache maintenance.
.if ${MACHINE_CPUARCH} == "aarch64"
SUBDIR+=	rpifreq rpiwdog rpirng rpigio
.endif

.include <bsd.subdir.mk>
