PORTNAME=	freebsd-rpi-soc-kmod
DISTVERSION=	0.1.0
CATEGORIES=	sysutils

MAINTAINER=	spagu@users.noreply.github.com
COMMENT=	SoC drivers (temperature, clocks, watchdog, RNG, power, GPIO, ...) for Raspberry Pi 3 and 4
WWW=		https://github.com/spagu/freebsd-rpi-soc

LICENSE=	BSD2CLAUSE
LICENSE_FILE=	${WRKSRC}/LICENSE

ONLY_FOR_ARCHS=	aarch64
ONLY_FOR_ARCHS_REASON=	the drivers are for Raspberry Pi boards (arm64)

USES=		kmod

USE_GITHUB=	yes
GH_ACCOUNT=	spagu
GH_PROJECT=	freebsd-rpi-soc
GH_TAGNAME=	v0.1.0

ALL_TARGET=	modules
KMODS=		rpitemp rpifreq rpiwdog rpirng rpipower rpigio rpiclk rpibscs rpiauxspi rpipmic

do-install:
	@for m in ${KMODS}; do \
		${INSTALL_KLD} ${WRKSRC}/driver/$$m/$$m.ko ${STAGEDIR}${KMODDIR}/ || exit 1; \
	done

.include <bsd.port.mk>
