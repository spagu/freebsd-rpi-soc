# Top-level targets.  `test` and `coverage` run anywhere with a C
# compiler and gcov; `modules` and `clean-modules` need FreeBSD and
# its kernel sources.

# FreeBSD sys/ tree for `make kcheck`; override with SYSDIR=.
SYSDIR ?=	/usr/src/sys

MODULES =	rpitemp rpifreq rpiwdog rpirng rpipower

# Install layout; DESTDIR is prepended to both (staging, packaging).
KMODDIR ?=	/boot/modules
MANDIR ?=	/usr/share/man/man4
INSTALL ?=	install
# Rebuilds linker.hints after uninstall; skipped when it is not on PATH.
KLDXREF ?=	kldxref

help:
	@echo "make test           host tests: kernel-independent C code and the tools/ scripts"
	@echo "make coverage       host tests; fails below 98% line or branch coverage per file"
	@echo "make kcheck         compile the kernel-independent files with -D_KERNEL against SYSDIR=$(SYSDIR)"
	@echo "make modules        build driver/<module>/<module>.ko (FreeBSD)"
	@echo "make install       install the modules to DESTDIR$(KMODDIR) and the man pages to DESTDIR$(MANDIR) (FreeBSD, after make modules)"
	@echo "make uninstall      remove what make install put there"
	@echo "make shellcheck     shellcheck -x -s sh on tools/*.sh; fails on findings"
	@echo "make man-lint       mandoc -T lint -W warning on man/*.4"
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

man-lint:
	mandoc -T lint -W warning man/*.4

clean:
	cd tests && $(MAKE) clean
	-cd driver && $(MAKE) clean

.PHONY: help test shellcheck coverage kcheck modules install uninstall man-lint clean
