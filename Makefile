# Top-level targets.  `test` and `coverage` run anywhere with a C
# compiler and gcov; `modules` and `clean-modules` need FreeBSD and
# its kernel sources.

# FreeBSD sys/ tree for `make kcheck`; override with SYSDIR=.
SYSDIR ?=	/usr/src/sys

# The same split as driver/Makefile: the Pi 5 modules are arm64 only.
PI5_MODULES !=	case `uname -p` in armv7) ;; *) echo rpifreq rpiwdog rpigio ;; esac
MODULES =	rpitemp rpipower rpirng rpiclk rpibscs rpiauxspi rpipmic $(PI5_MODULES)

# Install layout; DESTDIR is prepended to both (staging, packaging).
KMODDIR ?=	/boot/modules
MANDIR ?=	/usr/share/man/man4
INSTALL ?=	install
# Device tree overlays (overlays/*.dts), applied by the Raspberry Pi firmware
# from OVERLAYDIR on the FAT partition through dtoverlay=NAME in config.txt.
# DTC is FreeBSD's dtc(1) or the device-tree-compiler one; both take -@.
DTC ?=		dtc
OVERLAYDIR ?=	/boot/efi/overlays
OVERLAYS =	overlays/rpi-spi1-spigen.dtbo overlays/rpi-spi1-spigen3.dtbo

# Userland probe of /dev/vcio (tools/vcprop.c); runs as root on a board
# with the firmware mailbox, builds anywhere with a C compiler.
CC ?=		cc
VCPROP_SRCS =	tools/vcprop.c tools/vcprop_msg.c tools/vcprop_gencmd.c \
		tools/vcprop_throttled.c driver/rpifreq/rpifreq_prop.c \
		driver/common/rpisoc_gencmd.c
VCPROP_HDRS =	tools/vcprop_msg.h tools/vcprop_gencmd.h \
		tools/vcprop_throttled.h driver/rpifreq/rpifreq_prop.h \
		driver/common/rpisoc_gencmd.h \
		driver/rpipower/rpipower_prop.h

# Userland countdown-rate fit (tools/wdograte.c); reads a "ticks ns" sysctl.
WDOGRATE_SRCS =	tools/wdograte.c tools/wdograte_fit.c

# Userland edge counter (tools/gpiocount.c): frequency and duty of a jumper-wired (or, with -s, sampled output)
# pin through gpioc(4); needs FreeBSD's <sys/gpio.h>.
GPIOCOUNT_SRCS =	tools/gpiocount.c tools/gpiocount_calc.c

# Userland PCIe controller dump (tools/pciedump.c): decodes the register words of the
# test-only module tools/pciepeek; FreeBSD only (kenv, sysctl).
PCIEDUMP_SRCS =	tools/pciedump.c tools/pciedump_decode.c tools/pciedump_regs.c

# Userland RTC read (tools/efitime.c): the clock through the firmware's GetTime, FreeBSD only.
EFITIME_SRCS =	tools/efitime.c tools/efitime_calc.c

# Rebuilds linker.hints after uninstall; skipped when it is not on PATH.
KLDXREF ?=	kldxref

help:
	@echo "make test           host tests: kernel-independent C code and the tools/ scripts"
	@echo "make coverage       host tests; fails below 98% line or branch coverage per file"
	@echo "make kcheck         compile the kernel-independent files with -D_KERNEL against SYSDIR=$(SYSDIR)"
	@echo "make modules        build driver/<module>/<module>.ko (FreeBSD)"
	@echo "make install       install the modules to DESTDIR$(KMODDIR) and the man pages to DESTDIR$(MANDIR) (FreeBSD, after make modules)"
	@echo "make uninstall      remove what make install put there"
	@echo "make overlays        compile overlays/*.dts to .dtbo with $(DTC) -@"
	@echo "make install-overlays  install the .dtbo files to DESTDIR$(OVERLAYDIR) (the FAT partition's overlays directory)"
	@echo "make shellcheck     shellcheck -x -s sh on tools/*.sh; fails on findings"
	@echo "make vcprop         build tools/vcprop, a read-only firmware property probe through /dev/vcio, also gencmd"
	@echo "make wdograte       build tools/wdograte, the WDOG countdown rate from a \"ticks ns\" sysctl"
	@echo "make gpiocount     build tools/gpiocount: edge frequency and duty on a jumper-wired input pin, or -s: the output pin itself sampled, through gpioc(4) (FreeBSD)"
	@echo "make efitime        build tools/efitime: read the real-time clock now through /dev/efi (GetTime) next to the system clock (FreeBSD)"
	@echo "make pciedump      build tools/pciedump: link, windows and unknowns of the Pi 5 PCIe controllers from the words of tools/pciepeek (FreeBSD; Pi 5 only)"
	@echo "make pciepeek      build the test-only tools/pciepeek/pciepeek.ko (FreeBSD; not installed): the PCIe registers the firmware itself reads, as device memory"
	@echo "make wdogpeek       build the test-only tools/wdogpeek.ko (FreeBSD; not installed): read-only WDOG sample where bcmwd holds the block"
	@echo "make softwire      build the test-only tools/softwire/softwire.ko (FreeBSD; not installed): jumper wires replaced by the internal pulls, an SPI mirror and an I2C master"
	@echo "make man-lint      mandoc -T lint -W warning on man/*.4"
	@echo "make clean          remove build and test output"
	@echo "modules: $(MODULES)"

test:
	cd tests && $(MAKE) test test-tools

shellcheck:
	shellcheck -x -s sh tools/*.sh

coverage:
	cd tests && $(MAKE) coverage

kcheck:
	@sh tests/kcheck.sh $(SYSDIR)

modules:
	cd driver && $(MAKE)

install:
	$(INSTALL) -d "$(DESTDIR)$(KMODDIR)"
	for m in $(MODULES); do \
		(cd driver/$$m && $(MAKE) install DESTDIR="$(DESTDIR)" KMODDIR="$(KMODDIR)") || exit 1; \
	done
	$(INSTALL) -d "$(DESTDIR)$(MANDIR)"
	for p in $(MODULES); do \
		$(INSTALL) -m 444 man/$$p.4 "$(DESTDIR)$(MANDIR)/$$p.4" || exit 1; \
	done

# linker.hints is shared with the other modules in KMODDIR: rewrite it for
# the ones that remain, delete it only when no .ko is left.
uninstall:
	for m in $(MODULES); do \
		rm -f "$(DESTDIR)$(KMODDIR)/$$m.ko" "$(DESTDIR)$(MANDIR)/$$m.4"; \
	done
	set -- "$(DESTDIR)$(KMODDIR)"/*.ko; \
	if [ -e "$$1" ]; then \
		if command -v "$(KLDXREF)" >/dev/null 2>&1; then \
			"$(KLDXREF)" "$(DESTDIR)$(KMODDIR)"; \
		fi; \
	else \
		rm -f "$(DESTDIR)$(KMODDIR)/linker.hints"; \
	fi

overlays: $(OVERLAYS)

.SUFFIXES: .dts .dtbo
.dts.dtbo:
	$(DTC) -@ -I dts -O dtb -o $@ $<

install-overlays: overlays
	$(INSTALL) -d "$(DESTDIR)$(OVERLAYDIR)"
	for o in $(OVERLAYS); do \
		$(INSTALL) -m 444 $$o "$(DESTDIR)$(OVERLAYDIR)/`basename $$o`" || exit 1; \
	done

vcprop: tools/vcprop

tools/vcprop: $(VCPROP_SRCS) $(VCPROP_HDRS)
	$(CC) -O2 -Wall -Wextra -Werror -Itools -Idriver/common -Idriver/rpifreq \
	    -Idriver/rpipower -o $@ $(VCPROP_SRCS)

wdograte: tools/wdograte

tools/wdograte: $(WDOGRATE_SRCS) tools/wdograte_fit.h
	$(CC) -O2 -Wall -Wextra -Werror -Itools -o $@ $(WDOGRATE_SRCS) -lm

gpiocount: tools/gpiocount

tools/gpiocount: $(GPIOCOUNT_SRCS) tools/gpiocount_calc.h
	$(CC) -O2 -Wall -Wextra -Werror -Itools -o $@ $(GPIOCOUNT_SRCS)

efitime: tools/efitime

tools/efitime: $(EFITIME_SRCS) tools/efitime_calc.h
	$(CC) -O2 -Wall -Wextra -Werror -Itools -o $@ $(EFITIME_SRCS)

pciedump: tools/pciedump

tools/pciedump: $(PCIEDUMP_SRCS) tools/pciedump_decode.h tools/pciedump_regs.h
	$(CC) -O2 -Wall -Wextra -Werror -Itools -o $@ $(PCIEDUMP_SRCS)

pciepeek:
	cd tools/pciepeek && $(MAKE)

wdogpeek:
	cd tools/wdogpeek && $(MAKE)

softwire:
	cd tools/softwire && $(MAKE)

man-lint:
	mandoc -T lint -W warning man/*.4

clean:
	rm -f tools/vcprop tools/wdograte tools/gpiocount tools/efitime tools/pciedump $(OVERLAYS)
	-cd tools/pciepeek && $(MAKE) clean
	-cd tools/wdogpeek && $(MAKE) clean
	-cd tools/softwire && $(MAKE) clean
	cd tests && $(MAKE) clean
	-cd driver && $(MAKE) clean

.PHONY: help test shellcheck coverage kcheck modules install uninstall \
	overlays install-overlays vcprop \
	wdograte gpiocount efitime pciedump pciepeek wdogpeek softwire man-lint clean
