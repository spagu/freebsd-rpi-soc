#!/bin/sh
# Harness of test_tools.sh: stub commands, state helpers, assertions.
# Sourced; expects $here (tests/), $tools (tools/), $work (scratch).
#
# Stubs live in $work/bin and are put first in PATH.  Their state is in
# $STUB_STATE:  val/OID  value printed by `sysctl -n OID`
#               seq/OID  lines printed in turn, cyclic; a line FAIL = error
#               fail/OID read error     noset/OID  set ignored
#               setfail/OID  set refused, its text on stderr;
#               setfail/OID.VALUE  only that value is refused
#               gpiocount.seq  result lines of gpiocount, in turn, cyclic;
#               gpiocount.checkfail  gpiocount -c refuses (exit 3)
#               loaded/MOD  loaded module
#               kfail/load.MOD (empty or N), kfail/unload.MOD  kldload/kldunload fail
#               calls    log of every stub call

STUB_STATE=$work/state
export STUB_STATE
mkdir -p "$work/bin"
realMktemp=$(command -v mktemp)

stub() { # name; body on stdin
	{ printf '#!/bin/sh\nS=$STUB_STATE\n'; cat; } >"$work/bin/$1"
	chmod +x "$work/bin/$1"
}

stub sysctl <<'EOF2'
echo "sysctl $*" >>"$S/calls"
if [ "$1" = -aN ]; then
	ls "$S/val" 2>/dev/null
	exit 0
fi
if [ "$1" = -N ]; then
	shift
	found=1
	for p in "$@"; do ls "$S/val" 2>/dev/null | grep "^$p" && found=0; done
	exit $found
fi
if [ "$1" = -n ]; then
	oid=$2
	[ ! -f "$S/fail/$oid" ] || { echo "sysctl: $oid: Input/output error" >&2; exit 1; }
	if [ -f "$S/seq/$oid" ]; then
		n=$(wc -l <"$S/seq/$oid")
		i=$(cat "$S/idx/$oid" 2>/dev/null || echo 0)
		mkdir -p "$S/idx"
		echo $((i + 1)) >"$S/idx/$oid"
		line=$(sed -n "$((i % n + 1))p" "$S/seq/$oid")
		[ "$line" != FAIL ] || exit 1
		echo "$line"
		exit 0
	fi
	[ -f "$S/val/$oid" ] || { echo "sysctl: unknown oid '$oid'" >&2; exit 1; }
	cat "$S/val/$oid"
	exit 0
fi
# one or more OID=VALUE, as the real sysctl takes them
[ $# -gt 0 ] || exit 1
for a in "$@"; do
	case "$a" in
	*=*) ;;
	*) exit 1 ;;
	esac
	oid=${a%%=*}
	[ ! -f "$S/setfail/$oid" ] || { cat "$S/setfail/$oid" >&2; exit 1; }
	[ ! -f "$S/setfail/$oid.${a#*=}" ] || { cat "$S/setfail/$oid.${a#*=}" >&2; exit 1; }
	if [ ! -f "$S/noset/$oid" ]; then
		echo "${a#*=}" >"$S/val/$oid"
		# a domain's enable also moves its state
		case "$oid" in *.enable) echo "${a#*=}" >"$S/val/${oid%.enable}.state" ;; esac
	fi
done
exit 0
EOF2

stub kldload <<'EOF2'
echo "kldload $*" >>"$S/calls"
b=$(basename "$1" .ko)
# kfail/load.MOD: empty = always fails, a number N = only the Nth load fails
if [ -f "$S/kfail/load.$b" ]; then
	want=$(cat "$S/kfail/load.$b")
	n=$(cat "$S/kfail/count.$b" 2>/dev/null || echo 0)
	n=$((n + 1))
	echo "$n" >"$S/kfail/count.$b"
	if [ -z "$want" ] || [ "$want" = "$n" ]; then
		echo "kldload: $b: failed" >&2
		exit 1
	fi
fi
touch "$S/loaded/$b"
EOF2

stub kldunload <<'EOF2'
echo "kldunload $*" >>"$S/calls"
[ ! -f "$S/kfail/unload.$1" ] || exit 1
[ -f "$S/loaded/$1" ] || exit 1
# a watchdog that is armed keeps rpiwdog loaded, as the real module does
if [ "$1" = rpiwdog ] && [ "$(cat "$S/val/hw.rpiwdog.timeout_ms" 2>/dev/null || echo 0)" != 0 ]; then
	exit 1
fi
# rpipower puts back the domains it switched, unless told not to
if [ "$1" = rpipower ] && [ ! -f "$S/power.norestore" ]; then
	for f in "$S"/power.orig/*; do
		[ -f "$f" ] && cp "$f" "$S/val/dev.rpipower.0.domain.$(basename "$f").state"
	done
fi
# restore.MOD/OID: what a module writes back on unload (rpiclk)
for f in "$S/restore.$1"/*; do
	[ -f "$f" ] && cp "$f" "$S/val/$(basename "$f")"
done
rm -f "$S/loaded/$1"
EOF2

stub kldstat <<'EOF2'
[ "$1" = -q ] && [ "$2" = -n ] && [ -f "$S/loaded/$3" ]
EOF2

stub kenv <<'EOF2'
echo "kenv $*" >>"$S/calls"
mkdir -p "$S/kenv"
[ ! -f "$S/kenvfail" ] || exit 1
case "$1" in
-u) rm -f "$S/kenv/$2" ;;
-q) [ -f "$S/kenv/$2" ] && cat "$S/kenv/$2" ;;
*=*) echo "${1#*=}" >"$S/kenv/${1%%=*}" ;;
*) [ -f "$S/kenv/$1" ] && cat "$S/kenv/$1" ;;
esac
EOF2

stub id <<'EOF2'
echo "${STUB_UID:-0}"
EOF2

stub sleep <<'EOF2'
echo "sleep $*" >>"$S/calls"
[ -z "${STUB_REALSLEEP:-}" ] || /bin/sleep 0.05
exit 0
EOF2

stub date <<'EOF2'
echo "date $*" >>"$S/calls"
t=$(cat "$S/clock" 2>/dev/null || echo 1000)
echo $((t + ${STUB_DATE_STEP:-2})) >"$S/clock"
echo "$t"
EOF2

stub dd <<'EOF2'
echo "dd $*" >>"$S/calls"
n=$(cat "$S/ddcount" 2>/dev/null || echo 0)
n=$((n + 1))
echo "$n" >"$S/ddcount"
[ ! -f "$S/dd.out" ] || cat "$S/dd.out" >&2
[ "$n" != "$(cat "$S/ddfail" 2>/dev/null)" ]
EOF2

# dmesg: $S/dmesg.out, plus $S/dmesg.after once the script has slept
stub dmesg <<'EOF2'
cat "$S/dmesg.out" 2>/dev/null
if [ -f "$S/dmesg.after" ] && grep -q '^sleep' "$S/calls"; then
	cat "$S/dmesg.after"
fi
exit 0
EOF2

# pciconf -l / -lv / -lvc: $S/pciconf.l and $S/pciconf.lvc
stub pciconf <<'EOF2'
echo "pciconf $*" >>"$S/calls"
case "$1" in
-l) cat "$S/pciconf.l" 2>/dev/null ;;
-lvc) cat "$S/pciconf.lvc" 2>/dev/null ;;
*) exit 1 ;;
esac
EOF2

stub nvmecontrol <<'EOF2'
echo "nvmecontrol $*" >>"$S/calls"
[ ! -f "$S/nvmefail" ] || { echo "nvmecontrol: no controllers" >&2; exit 1; }
cat "$S/nvme.out" 2>/dev/null
EOF2

stub dtc <<'EOF2'
echo "dtc $*" >>"$S/calls"
for last; do :; done
! grep -qx "$(basename "$last")" "$S/dtcfail" 2>/dev/null || exit 1
cat "$S/dtc.out"
EOF2

stub acpidump <<'EOF2'
echo "acpidump $*" >>"$S/calls"
[ ! -f "$S/acpifail" ] || exit 1
cat "$S/acpidump.out"
EOF2

stub devinfo <<'EOF2'
[ ! -f "$S/devinfofail" ] || exit 1
cat "$S/devinfo.out"
# devinfo.late: an extra line once rpiauxspi was loaded twice or more
if [ -f "$S/devinfo.late" ] && [ "$(grep -c '^kldload .*rpiauxspi' "$S/calls")" -ge 2 ]; then
	cat "$S/devinfo.late"
fi
EOF2

# ofwdump -P status NODE: prints $S/ofw.status, fails when there is no file
stub ofwdump <<'EOF2'
echo "ofwdump $*" >>"$S/calls"
[ -f "$S/ofw.status" ] || exit 1
cat "$S/ofw.status"
EOF2

# spi -f DEV -m MODE -s SPEED -C "hex" -v: prints the command bytes back the
# way spi(8) is expected to, unless $S/spi.mode.N holds another answer
stub spi <<'EOF2'
echo "spi $*" >>"$S/calls"
while [ $# -gt 0 ]; do
	case "$1" in -m) m=$2 ;; -C) c=$2 ;; esac
	shift
done
[ ! -f "$S/spi.fail" ] || exit 1
# spi.pullaware: an open MISO, every byte reads as GPIO19's pull says
if [ -f "$S/spi.pullaware" ]; then
	b=00
	[ "$(cat "$S/pull.19" 2>/dev/null)" != 1 ] || b=ff
	c=$(for x in $c; do printf '%s ' "$b"; done)
	c=${c% }
fi
if [ -f "$S/spi.mode.$m" ]; then c=$(cat "$S/spi.mode.$m"); fi
echo "Output Command Bytes: $c"
if [ -f "$S/spi.fmt0x" ]; then
	c=$(printf '%s\n' "$c" | sed 's/\([0-9a-f][0-9a-f]\)/0x\1/g' | tr a-f A-F)
fi
echo "Input Command Bytes: $c"
EOF2

# gpioctl -c PIN FLAGS...: IN puts the pin on "input", PU and PD set the pull
# (kept in pull.PIN, like the pull registers, whatever the function after);
# gpioctl PIN: the level, the pull's, 0 without one; gpioctl.pullLost makes
# it read 0 on alt4; gpioctl.fail refuses everything
stub gpioctl <<'EOF2'
echo "gpioctl $*" >>"$S/calls"
[ ! -f "$S/gpioctl.fail" ] || exit 1
if [ "$1" = -c ]; then
	pin=$2
	shift 2
	rm -f "$S/pull.$pin"
	for f; do
		case "$f" in
		IN) echo input >"$S/val/dev.gpio.0.pin.$pin.function" ;;
		PU) echo 1 >"$S/pull.$pin" ;;
		PD) echo 0 >"$S/pull.$pin" ;;
		esac
	done
	exit 0
fi
if [ -f "$S/gpioctl.pullLost" ] && [ "$(cat "$S/val/dev.gpio.0.pin.$1.function")" = alt4 ]; then
	echo 0
	exit 0
fi
cat "$S/pull.$1" 2>/dev/null || echo 0
EOF2

stub service <<'EOF2'
echo "service $*" >>"$S/calls"
case "$2" in
onestatus) [ -f "$S/powerd.running" ] ;;
onestop) rm -f "$S/powerd.running" ;;
onestart) touch "$S/powerd.running" ;;
esac
EOF2

# A background process that stands in for a daemon: TERM disarms (unless
# told not to) and removes the pid file, like watchdogd(8) does.
stub watchdogd <<'EOF2'
echo "watchdogd $*" >>"$S/calls"
while [ $# -gt 0 ]; do
	[ "$1" != -I ] || pf=$2
	shift
done
[ ! -f "$S/wdfail" ] || exit 1
if [ ! -f "$S/wdnoarm" ]; then
	cat "$S/wdvalue" 2>/dev/null >"$S/val/hw.rpiwdog.timeout_ms" ||
	    echo 8589 >"$S/val/hw.rpiwdog.timeout_ms"
	c=$(cat "$S/val/hw.rpiwdog.armed_count" 2>/dev/null || echo 0)
	echo $((c + 1)) >"$S/val/hw.rpiwdog.armed_count"
fi
(
	trap '[ -f "$S/wdnodisarm" ] || echo 0 >"$S/val/hw.rpiwdog.timeout_ms"; rm -f "$pf"; exit 0' TERM
	while :; do /bin/sleep 0.05; done
) >/dev/null 2>&1 &
[ -f "$S/wdnopid" ] || echo $! >"$pf"
echo $! >>"$S/pids"
EOF2

stub powerd <<'EOF2'
echo "powerd $*" >>"$S/calls"
while [ $# -gt 0 ]; do
	[ "$1" != -P ] || pf=$2
	shift
done
[ -f "$S/powerdnoraise" ] || cat "$S/powerd.target" >"$S/val/dev.cpu.0.freq"
(
	trap 'echo t >>"$S/powerd.terms"; exit 0' TERM
	while :; do /bin/sleep 0.05; done
) >/dev/null 2>&1 &
echo $! >"$pf"
echo $! >>"$S/pids"
EOF2

# gpiocount: -c checks the pin; otherwise the next line of gpiocount.seq is
# the result, exit 0 only for "status=ok" (the real tool's rule); a line
# FAIL prints nothing and exits 1
stub gpiocount <<'EOF2'
echo "gpiocount $*" >>"$S/calls"
case " $* " in
*" -c "*)
	[ ! -f "$S/gpiocount.checkfail" ] || { echo "gpiocount: pin refused: the pin is not an input" >&2; exit 3; }
	echo "gpiocount: pin usable"
	exit 0
	;;
esac
n=$(cat "$S/gpiocount.idx" 2>/dev/null || echo 0)
echo $((n + 1)) >"$S/gpiocount.idx"
total=$(wc -l <"$S/gpiocount.seq")
line=$(sed -n "$((n % total + 1))p" "$S/gpiocount.seq")
if [ "$line" = FAIL ]; then
	echo "gpiocount: read: Input/output error" >&2
	exit 1
fi
echo "$line"
case "$line" in *status=ok*) exit 0 ;; esac
echo "gpiocount: failed measurement" >&2
exit 1
EOF2

# a busy-loop stand-in: records that it was told to stop
stub busy <<'EOF2'
echo $$ >>"$S/pids"
trap 'echo t >>"$S/busy.terms"; exit 0' TERM
while :; do /bin/sleep 0.05; done
EOF2

{
	printf '#!/bin/sh\nS=$STUB_STATE\n'
	printf '[ -z "${STUB_MKTEMP_FAIL:-}" ] || exit 1\nexec %s "$@"\n' "$realMktemp"
} >"$work/bin/mktemp"
chmod +x "$work/bin/mktemp"

# ---- state helpers --------------------------------------------------------

newCase() {
	for pid in $(cat "$STUB_STATE/pids" 2>/dev/null); do kill -9 "$pid" 2>/dev/null; done
	rm -rf "$STUB_STATE"
	mkdir -p "$STUB_STATE/val" "$STUB_STATE/seq" "$STUB_STATE/idx" \
	    "$STUB_STATE/fail" "$STUB_STATE/noset" "$STUB_STATE/setfail" \
	    "$STUB_STATE/loaded" "$STUB_STATE/kfail"
	: >"$STUB_STATE/calls"
}

setOid() { printf '%s\n' "$2" >"$STUB_STATE/val/$1"; }
setSeq() { oid=$1; shift; printf '%s\n' "$@" >"$STUB_STATE/seq/$oid"; }
setFlag() { : >"$STUB_STATE/$1"; }
setFlagTo() { printf '%s\n' "$2" >"$STUB_STATE/$1"; }
markFail() { : >"$STUB_STATE/$1/$2"; }
failNthLoad() { printf '%s\n' "$2" >"$STUB_STATE/kfail/load.$1"; }
markLoaded() { : >"$STUB_STATE/loaded/$1"; }
# setCounts LINE...: the result lines gpiocount prints, one per measurement.
setCounts() { printf '%s\n' "$@" >"$STUB_STATE/gpiocount.seq"; }

# countLine FREQ [DUTY]: a result line of a valid measurement; with DUTY
# (percent) the both-edge keys follow.
countLine() {
	if [ $# -ge 2 ]; then
		printf 'gpiocount pin=17 edge=both status=ok events=5000 rising=2500 falling=2500 spanS=2.999000 freqHz=%s dropped=0 highMeanUs=250.000 highMinUs=200.000 highMaxUs=300.000 lowMeanUs=750.000 lowMinUs=700.000 lowMaxUs=800.000 dutyMeanPct=%s dutyMinPct=20.000 dutyMaxPct=30.000\n' "$1" "$2"
	else
		printf 'gpiocount pin=17 edge=rising status=ok events=15000 rising=15000 falling=0 spanS=2.999800 freqHz=%s dropped=0\n' "$1"
	fi
}
# sampleLine FREQ [DUTY]: the same for a gpiocount -s run, with the quality keys.
sampleLine() {
	countLine "$@" | sed 's/^gpiocount pin=17 /gpiocount pin=4 mode=sample /; s/$/ usablePct=97.5 perHalf=42.0 freqBoundPct=0.0123/'
}
dropOid() { rm -f "$STUB_STATE/val/$1"; }

# ---- run and assert ---------------------------------------------------------

caseName=""
rc=0

# runTool SCRIPT [ARG...]: runs tools/SCRIPT with the stubs first in PATH.
runTool() {
	script=$1
	shift
	PATH="$work/bin:$PATH" RPISOC_GPIOCOUNT="${RPISOC_GPIOCOUNT:-$work/bin/gpiocount}" sh "$tools/$script" "$@" >"$work/out" 2>&1 </dev/null
	rc=$?
}

note() { printf '%s %s\n' "$1" "$2" >>"$work/results"; }

# expect DESCRIPTION COMMAND...: one assertion.
expect() {
	d=$1
	shift
	if "$@"; then
		note ok "$caseName: $d"
	else
		note FAIL "$caseName: $d"
		printf 'FAIL %s: %s\n' "$caseName" "$d" >&2
		sed 's/^/    | /' "$work/out" >&2
	fi
}

hasOut() { grep -q -e "$1" "$work/out"; }
hasCall() { grep -q -e "$1" "$STUB_STATE/calls"; }
# rp1fan is the fan module the case starts with; the rest must be gone
noModules() { [ -z "$(ls "$STUB_STATE/loaded" | grep -v "^rp1fan$")" ]; }
isRc() { [ "$rc" -eq "$1" ]; }
notOut() { ! grep -q -e "$1" "$work/out"; }

expectRc() { expect "exit status $1" isRc "$1"; }
expectOut() { expect "output has '$1'" hasOut "$1"; }
expectNoOut() { expect "output lacks '$1'" notOut "$1"; }
expectCall() { expect "stub saw '$1'" hasCall "$1"; }
expectClean() { expect "no module left loaded" noModules; }

# expectResult NAME "pass=K total=N"
expectResult() { expect "RESULT $1 $2" hasOut "^RESULT $1 $2\( \|\$\)"; }

# runCase FUNCTION: one case in a subshell, so its variables do not leak.
runCase() {
	(
		caseName=$1
		newCase
		"$1"
	)
}
