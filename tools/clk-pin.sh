#!/bin/sh
# Pi 2, Pi 3 B, Pi 4 and Zero 2 W: rpiclk GP0 on GPIO4 (header pin 7),
# measured by the board itself, issue #2.  No counter or scope.
#
#   clk-pin.sh [-n] [-j PIN]
#
# Without -j no wire is needed: tools/gpiocount -s (make gpiocount) reads
# the level of GPIO4 itself in a tight loop through gpioc(4) (GPIOGET reads
# the level register whatever the pin's function is) and takes the
# frequency from the edges it sees.  The rate it needs is 8 samples per
# half-period and gap-free time, else it reports lowRate or gaps and the
# step fails; the expected frequency goes with it (-x) so a fast signal
# cannot alias to a slow one.  Tolerance 0.5 % by default.
#
# With -j PIN wire GPIO4 (header pin 7) to a free GPIO input PIN of the same
# board.  The edges are counted by gpiocount through gpioc(4); the frequency
# comes from the first and last edge timestamps and their count.  Which PIN
# is free depends on the board and its overlays: check `gpioctl -l` first
# [U].  Tolerance 0.1 % by default.
#
# The caller takes the board lock first (board-lock acquire <board> ...);
# this script does not.  The operator is at the board (with the wire fitted
# when -j is used) and RPISOC_OWNER_PRESENT=1 is set.  Needs root.
#
# -n prints the commands and changes nothing (no root, no board needed).
#
# Steps, each with a mirror step in the reverse order at the end:
#   0 jumper (-j only) PIN reads function 'input' and gpiocount -c accepts it
#           (an input, edge capable, no interrupt); read only, refused
#           otherwise (exit 3, nothing changed); PIN 4 is refused (it is the
#           output)
#   1 kenv  hw.rpiclk.allow_control=1          ...  kenv restored
#   2 load  rpiclk                             ...  unload
#   3 idle  GP0 not enabled (an enabled unit is the firmware's: EBUSY
#           rule); refused otherwise, exit 3, nothing changed
#   4 pin   dev.gpio.0.pin.4.function=alt0     ...  pin function restored
#   5 low   source=osc mash=0 rate=5000 (the first of 5000, 15000 the driver
#           accepts: the divider is 12 bits, so a 54 MHz oscillator needs
#           more than 13.2 kHz), enable=1, computed rate printed, gpiocount
#           counts rising edges (or samples the pin), relative error against
#           the computed rate
#   6 frac  MASH 1 at RPISOC_CLK_FRAC_RATE (default 1.2345 times the rate
#           of step 5, a fractional divider; at most 25 MHz) ...  enable=0,
#           BUSY 0
#   7 back  unload, load again: GP0 as found (source, MASH, disabled)
# Pins: gpioctl(8) sets pin flags (in, out, pull) and has no alternate
# function; the alternate function is the read-write sysctl
# dev.gpio.N.pin.P.function (bcm2835_gpio.c) [R].  When the write is refused,
# the script stops with exit 3: set GPIO4 to alt0 with the board's overlay or
# pinctrl, then run it again (an alt0 pin found at start is left alone).
#
# Limit [U]: with a wire every edge is an interrupt and a read(2) record;
# when sampling, the read rate of GPIOGET bounds the frequency; either way
# the practical rate is far below the MHz range, which is why the clock runs
# at a few kHz.  The clock and the timestamps both come from the board's
# crystal [U], so this checks the divider arithmetic and the pin, not the
# crystal.
#
# Environment: RPISOC_CLK_TOL percent (default 0.1 with -j, 0.5 sampling [U]), RPISOC_CLK_RATE
# (Hz; default: 5000, else 15000), RPISOC_CLK_FRAC_RATE, RPISOC_JUMPER_SECONDS
# (default 3), RPISOC_GPIOC (default /dev/gpioc0), RPISOC_GPIOCOUNT,
# RPISOC_MODDIR.
# Exit: 0 all steps passed; 1 a step failed; 2 usage or not allowed; 3 refused
# with nothing changed (jumper pin unusable, GP0 enabled, pin not settable).

# shellcheck disable=SC2329 # hooks are passed by name to onCleanup
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

oidGp=dev.rpiclk.0.gp0
pinOid=dev.gpio.0.pin.4.function
tunable=hw.rpiclk.allow_control
tol=${RPISOC_CLK_TOL:-}
fracRate=${RPISOC_CLK_FRAC_RATE:-}
lowRates=${RPISOC_CLK_RATE:-"5000 15000"}
lowRate=0
dry=0
jumper=""
kenvSaved=""
kenvHad=0
kenvTouched=0
pinSaved=""
pinTouched=0
clockOn=0
computed=na

usage() {
	printf '%s\n' "usage: clk-pin.sh [-n] [-j PIN]   (PIN: a free GPIO input wired to GPIO4; without -j GPIO4 is sampled)" >&2
	exit 2
}

while getopts nj: opt; do
	case "$opt" in
	n) dry=1 ;;
	j) jumper=$OPTARG ;;
	*) usage ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 0 ] || usage
[ -n "$tol" ] || if [ -n "$jumper" ]; then tol=0.1; else tol=0.5; fi

# plan: the commands of a run, in order.
plan() {
	if [ -n "$jumper" ]; then
		planCount="gpiocount -e rising -t ${RPISOC_JUMPER_SECONDS:-3} $jumper"
	else
		planCount="gpiocount -s -x <rate above> -e rising -t ${RPISOC_JUMPER_SECONDS:-3} 4   (samples GPIO4 itself, no wire)"
	fi
	[ -z "$jumper" ] || planLine "sysctl -n dev.gpio.0.pin.$jumper.function; gpiocount -c $jumper   (jumper input, read only)"
	planLine "kenv $tunable=1"
	planLine "kldload rpiclk"
	planLine "sysctl -n $oidGp.enable   (must read 0)"
	planLine "sysctl $pinOid=alt0"
	planLine "sysctl $oidGp.source=osc $oidGp.mash=0 $oidGp.rate=5000   (15000 when refused)"
	planLine "sysctl $oidGp.enable=1; sysctl -n $oidGp.rate; $planCount"
	planLine "sysctl $oidGp.enable=0 $oidGp.mash=1 $oidGp.rate=<1.2345 x the rate above>"
	planLine "sysctl $oidGp.enable=1; sysctl -n $oidGp.rate; $planCount"
	planLine "sysctl $oidGp.enable=0; sysctl $pinOid=<as found>"
	planLine "kldunload rpiclk; kldload rpiclk; check GP0 as found; kldunload rpiclk"
	planLine "kenv -u $tunable   (or back to its old value)"
	planEnd clk-pin
}

needNumber RPISOC_CLK_TOL "$tol"
for r in $lowRates; do needUint RPISOC_CLK_RATE "$r"; done
[ -z "$fracRate" ] || needUint RPISOC_CLK_FRAC_RATE "$fracRate"
[ -z "$fracRate" ] || [ "$fracRate" -le 25000000 ] ||
	toolDie 2 "RPISOC_CLK_FRAC_RATE must be at most 25000000 (the MASH limit)"
[ "$dry" -eq 0 ] || plan
if [ -n "$jumper" ]; then
	jumperNeedPin "$jumper"
	[ "$jumper" != 4 ] || toolDie 2 "-j 4 is the GPCLK0 output itself: wire GPIO4 to another pin"
else
	jumperUseSample 4
fi

toolInit clk-pin
ownerWhy="the pin is driven from a wire the owner fitted"
[ -n "$jumper" ] || ownerWhy="GPIO4 (header pin 7) is driven by the clock"
[ "${RPISOC_OWNER_PRESENT:-0}" = 1 ] ||
	toolDie 2 "$ownerWhy: set RPISOC_OWNER_PRESENT=1"
requireRoot
jumperFindTool

# restoreKenv: put the tunable back as found, once.
restoreKenv() {
	[ "$kenvTouched" -eq 1 ] || return 0
	kenvTouched=0
	if [ "$kenvHad" -eq 1 ]; then
		kenv "$tunable=$kenvSaved" >/dev/null
	else
		kenv -u "$tunable" >/dev/null
	fi
}

# restorePin: the pin function back as found, once; only when this script
# changed it.
restorePin() {
	[ "$pinTouched" -eq 1 ] || return 0
	pinTouched=0
	sysctl "$pinOid=$pinSaved" >/dev/null
}

# stopClock: GP0 disabled, once.
stopClock() {
	[ "$clockOn" -eq 1 ] || return 0
	clockOn=0
	sysctl "$oidGp.enable=0" >/dev/null
}

# gpState: "source mash enable" of GP0 as the driver reports it.
gpState() {
	printf '%s %s %s\n' "$(sysctl -n "$oidGp.source" 2>/dev/null)" \
	    "$(sysctl -n "$oidGp.mash" 2>/dev/null)" \
	    "$(sysctl -n "$oidGp.enable" 2>/dev/null)"
}

# pinIs FUNCTION: GPIO4 reads FUNCTION.
pinIs() { [ "$(sysctl -n "$pinOid" 2>/dev/null)" = "$1" ]; }

# gpStopped: GP0 reads disabled and not busy.
gpStopped() {
	[ "$(readNumber "$oidGp.enable")" = 0 ] && [ "$(readNumber "$oidGp.busy")" = 0 ]
}

# stopRefused STEP MESSAGE: nothing was changed; ends with exit 3.
stopRefused() {
	logWarn "$2"
	stepDone "$1" 0 "refused: $2"
	addExtra "outcome=refused"
	rpisocPassExit=3
	toolFinish
}

# runLow: the first of lowRates the driver accepts, with MASH 0.
runLow() {
	for rl in $lowRates; do
		if runConfig low "$rl" 0; then
			lowRate=$rl
			return 0
		fi
		logInfo "rate $rl refused by the driver, trying the next"
	done
	return 1
}

# runConfig NAME RATE MASH: stop, configure, start; prints the computed rate.
runConfig() {
	sysctl "$oidGp.enable=0" >/dev/null &&
	    sysctl "$oidGp.source=osc" "$oidGp.mash=$3" "$oidGp.rate=$2" >/dev/null &&
	    sysctl "$oidGp.enable=1" >/dev/null || return 1
	clockOn=1
	computed=$(readNumber "$oidGp.rate") || return 1
	[ "$(readNumber "$oidGp.enable")" = 1 ] || return 1
	logInfo "$1: computed rate $computed Hz (requested $2, MASH $3)"
}

# --- start steps -----------------------------------------------------------
if [ -n "$jumper" ]; then
	jumperPreflight || stopRefused jumper "$jumperReason"
	stepMust jumper 0 "$jumperReason"
fi

if kenvSaved=$(kenv -q "$tunable" 2>/dev/null); then kenvHad=1; fi
onCleanup restoreKenv
kenvTouched=1
kenv "$tunable=1" >/dev/null
stepMust kenv $? "$tunable=1"

loadModule rpiclk
stepMust load $? "rpiclk loaded"

en=$(readNumber "$oidGp.enable")
[ "$en" != 1 ] || stopRefused idle "GP0 is enabled at start (the firmware's unit, EBUSY rule)"
stepMust idle 0 "GP0 enable=$en"
orig=$(gpState)
logInfo "GP0 as found (source mash enable): $orig"

onCleanup restorePin
pinSaved=$(sysctl -n "$pinOid" 2>/dev/null)
stepMust pinRead $? "GPIO4 function is '$pinSaved'"
if [ "$pinSaved" != alt0 ]; then
	pinTouched=1
	sysctl "$pinOid=alt0" >/dev/null 2>"$rpisocTmp/pin.err" || {
		pinTouched=0
		stopRefused pin "cannot set GPIO4 to alt0 with sysctl; set it with the overlay or pinctrl: $(tr '\n' ' ' <"$rpisocTmp/pin.err")"
	}
fi
pinIs alt0
stepMust pin $? "GPIO4 reads alt0 (was '$pinSaved')"

onCleanup stopClock
runLow
stepMust start1 $? "source=osc mash=0 enable=1 computed=$computed"
jumperMeasure rising "$computed"
jumperFreqStep counter1 "$computed" "$tol"
[ -n "$fracRate" ] || fracRate=$((lowRate * 12345 / 10000))
runConfig frac "$fracRate" 1
stepMust start2 $? "source=osc mash=1 enable=1 computed=$computed"
jumperMeasure rising "$computed"
jumperFreqStep counter2 "$computed" "$tol"

# --- stop steps, the reverse of the start steps ----------------------------
sysctl "$oidGp.enable=0" >/dev/null
clockOn=0
computed=na
gpStopped
stepDone stop $? "GP0 enable=0 busy=0"

if [ "$pinTouched" -eq 1 ]; then
	restorePin
	pinIs "$pinSaved"
	stepDone pinBack $? "GPIO4 function back to '$pinSaved'"
fi

unloadModule rpiclk
stepDone unload $? "rpiclk unloaded (writes back what it changed)"
loadModule rpiclk
stepDone reload $? "rpiclk loaded again"
now=$(gpState)
[ "$now" = "$orig" ]
stepDone asFound $? "GP0 now '$now', found '$orig'"
unloadModule rpiclk
stepDone unload2 $? "rpiclk unloaded"

restoreKenv
stepDone kenvBack 0 "$tunable restored"
addExtra "tolPct=$tol lowRate=$lowRate fracRate=$fracRate jumper=${jumper:-none}"
toolFinish
