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

help:
	@echo "make test           host tests: kernel-independent C code and the tools/ scripts"
	@echo "make coverage       host tests; fails below 98% line or branch coverage per file"
	@echo "make kcheck         compile the kernel-independent files with -D_KERNEL against SYSDIR=$(SYSDIR)"
	@echo "make modules        build driver/<module>/<module>.ko (FreeBSD)"
	@echo "make install       install the modules to DESTDIR$(KMODDIR) and the man pages to DESTDIR$(MANDIR) (FreeBSD, after make modules)"
	@echo "make uninstall      remove what make install put there"
	@echo "make man-lint       mandoc -T lint -W warning on man/*.4"
	@echo "make clean          remove build and test output"
	@echo "modules: $(MODULES)"

test:
	cd tests && $(MAKE) test test-tools

coverage:
	cd tests && $(MAKE) coverage

kcheck:
	@sh tests/kcheck.sh $(SYSDIR)

modules:
	cd driver && $(MAKE)

install:
	for m in $(MODULES); do \
		(cd driver/$$m && $(MAKE) install DESTDIR="$(DESTDIR)" KMODDIR="$(KMODDIR)") || exit 1; \
	done
	$(INSTALL) -d "$(DESTDIR)$(MANDIR)"
	for p in $(MODULES); do \
		$(INSTALL) -m 444 man/$$p.4 "$(DESTDIR)$(MANDIR)/$$p.4" || exit 1; \
	done

uninstall:
	for m in $(MODULES); do \
		rm -f "$(DESTDIR)$(KMODDIR)/$$m.ko" "$(DESTDIR)$(MANDIR)/$$m.4"; \
	done

man-lint:
	mandoc -T lint -W warning man/*.4

clean:
	cd tests && $(MAKE) clean
	-cd driver && $(MAKE) clean

.PHONY: help test coverage kcheck modules install uninstall man-lint clean
