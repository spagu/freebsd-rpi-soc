#!/bin/sh
# Compile the kernel-independent sources with -D_KERNEL against a FreeBSD
# sys/ tree, so a missing include in a _KERNEL branch shows up without a
# board.  Usage: kcheck.sh SYSDIR   (CC overrides the compiler)
set -eu

sysdir=${1:?usage: kcheck.sh SYSDIR}
here=$(cd "$(dirname "$0")" && pwd)
drv=$here/../driver
build=$here/build/kcheck

if [ ! -f "$sysdir/sys/param.h" ]; then
	echo "kcheck: $sysdir/sys/param.h not found; pass SYSDIR=<FreeBSD sys/ directory>" >&2
	exit 1
fi

if [ -n "${CC:-}" ] && [ "$CC" != cc ]; then
	cc=$CC
	opts=
elif command -v clang >/dev/null 2>&1; then
	cc=clang
	opts=--target=aarch64-unknown-freebsd15.1
elif command -v gcc >/dev/null 2>&1; then
	echo "kcheck: no clang, using gcc for the host (syntax and types only)" >&2
	cc=gcc
	opts=
else
	echo "kcheck: skipped, needs clang (or gcc)" >&2
	exit 0
fi

mkdir -p "$build"
ln -sfn "$sysdir/arm64/include" "$build/machine"
: > "$build/opt_global.h"
# The kobj interface headers the bus-based files include (device_if.h...).
for m in kern/device_if kern/bus_if dev/ofw/ofw_bus_if kern/cpufreq_if; do
	(cd "$build" && awk -f "$sysdir/tools/makeobjops.awk" -- -h \
	    "$sysdir/$m.m") || exit 1
done

# KLD_MODULE: as in a module build, so sys/kpilite.h needs no offset.inc.
fail=0
for f in common/rpisoc_board common/rpisoc_gencmd common/rpisoc_fwtext common/rpisoc_fwq rpifreq/rpifreq_gencmd rpifreq/rpifreq_ident \
    rpipower/rpipower_throttled rpifreq/rpifreq rpifreq/rpifreq_fw \
    rpifreq/rpifreq_mbox rpipower/rpipower rpipower/rpipower_sysctl rpitemp/rpitemp_conv rpitemp/rpitemp_hw \
    rpifreq/rpifreq_prop rpifreq/rpifreq_levels rpifreq/rpifreq_mbox_hw \
    rpiwdog/rpiwdog_hw rpirng/rpirng_hw rpirng/rpirng rpirng/rpirng_sysctl \
    rpipower/rpipower_dom rpipower/rpipower_prop rpigio/rpigio_rule \
    rpiclk/rpiclk_calc rpiclk/rpiclk_hw \
    rpibscs/rpibscs_ring rpibscs/rpibscs_hw rpibscs/rpibscs_pin \
    rpibscs/rpibscs_ranges \
    rpiauxspi/rpiauxspi_hw rpipmic/rpipmic_conv \
    ../tools/softwire/softwire_pull ../tools/softwire/softwire_mirror \
    ../tools/softwire/softwire_i2c ../tools/softwire/softwire_args \
    ../tools/softwire/softwire_text ../tools/softwire/softwire \
    ../tools/softwire/softwire_run ../tools/softwire/softwire_sysctl \
    ../tools/pciedump_regs ../tools/pciepeek/pciepeek; do
	# shellcheck disable=SC2086
	$cc $opts -D_KERNEL -DKLD_MODULE -nostdinc -ffreestanding -fsyntax-only \
	    -std=gnu17 -Werror -Wall -Wstrict-prototypes -Wmissing-prototypes \
	    -Wundef -Wno-pointer-sign -I"$build" -I"$sysdir" \
	    -I"$drv/common" -I"$drv/$(dirname "$f")" -I"$drv/rpibscs" -I"$drv/../tools" \
	    -include opt_global.h "$drv/$f.c" || { echo "kcheck: FAIL $f.c" >&2; fail=1; }
done
[ $fail -eq 0 ] && echo "kcheck: ok"
exit $fail
