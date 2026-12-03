# Top-level targets.  `test` and `coverage` run anywhere with a C
# compiler and gcov; `modules` and `clean-modules` need FreeBSD and
# its kernel sources.

# FreeBSD sys/ tree for `make kcheck`; override with SYSDIR=.
SYSDIR ?=	/usr/src/sys

MODULES =	rpitemp rpifreq rpiwdog rpirng

help:
	@echo "make test           host tests for the kernel-independent code"
	@echo "make coverage       host tests; fails below 98% line or branch coverage per file"
	@echo "make kcheck         compile the kernel-independent files with -D_KERNEL against SYSDIR=$(SYSDIR)"
	@echo "make modules        build driver/<module>/<module>.ko (FreeBSD)"
	@echo "make clean          remove build and test output"
	@echo "modules: $(MODULES)"

test:
	cd tests && $(MAKE) test

coverage:
	cd tests && $(MAKE) coverage

kcheck:
	@sh tests/kcheck.sh $(SYSDIR)

modules:
	cd driver && $(MAKE)

clean:
	cd tests && $(MAKE) clean
	-cd driver && $(MAKE) clean

.PHONY: help test coverage kcheck modules clean
