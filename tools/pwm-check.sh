#!/bin/sh
# Pi 2, Pi 3 B, Pi 4 and Zero 2 W: the stock bcm283x_pwm on the header, issue
# #11, measured by the board itself.  No counter or scope.
#
#   pwm-check.sh [-n] [-j PIN]
#
# The PWM output pin (channel 1: GPIO12 or GPIO18, set to its PWM function by
# the overlay or pinctrl; this script does not set pins) is measured two ways.
#
# Without -j no wire is needed: tools/gpiocount -s (make gpiocount) reads the
# level of the output pin itself in a tight loop through gpioc(4) (GPIOGET
# reads the level register whatever the pin's function is).  The pin is
# RPISOC_PWM_PIN (default 18) and must read an alternate function (alt*); an
# input or output pin is refused.  The sampler needs 8 samples per
# half-period and gap-free time, else it reports lowRate or gaps and the step
# fails; the expected frequency goes with it (-x).  The three settings are
# 100 Hz 25 %, 400 Hz 50 % and 1 kHz 75 %.
#
# With -j PIN wire the PWM output to a free GPIO input PIN of the same board.
# gpiocount counts both edges through gpioc(4): frequency from the first and
# last rising edge and their count, duty from the per-edge timestamps.  Which
# PIN is free depends on the board and its overlays: check `gpioctl -l` first
# [U].  The settings are 1 kHz 25 %, 1 kHz 50 % and 1.25 kHz 75 %.
#
# The caller takes the board lock first (board-lock acquire <board> ...);
# this script does not.  The operator is at the board (with the wire fitted
# when -j is used) and RPISOC_OWNER_PRESENT=1 is set.  Needs root.
#
# -n prints the commands and changes nothing (no root, no board needed).
#
# WARNING: kldunload of the PWM module writes CTL=0 and stops the PWM clock
# (bcm_pwm_detach, then bcm_pwm_reconf) [R], which silences the 3.5 mm jack
# that the firmware drives through the same block, until the next restart
# [M, Pi 3 B; patches/0007 makes the unload leave a block it never started
# alone].  Stop audio first; the script unloads the modules at the end, as
# everything it loads.
#
# Steps:
#   1 node    the pwm node's status through ofwdump (RPISOC_PWM_NODE, default
#             /soc/pwm@7e20c000 [U]); "disabled" stops the run with exit 3
#             and the message to enable the node in the device tree overlay
#   2 jumper  (-j) PIN reads function 'input' and gpiocount -c accepts it (an
#             input, edge capable, no interrupt); read only, refused
#             otherwise (exit 3, nothing changed).  Sampling: the output
#             pin reads function alt*, else exit 3, nothing changed
#   3 load    bcm283x_pwm (RPISOC_PWM_MODULES); it depends on the clock manager
#             driver, which arm64 GENERIC has built in and the linker loads
#             elsewhere
#   4 attach  dev.pwm.0.freq exists (a disabled node attaches nothing: exit 3)
#             and mode reads 0
#   5 set A, B, C   mode=0, freq, period, ratio, then mode=1, then gpiocount
#             -e both; the frequency is checked against dev.pwm.0.pwm_freq
#             and the mean duty against ratio/period
#   6 restore dev.pwm.0.mode=0, read back as 0
#   7 unload  what was loaded, newest first
# Settings (PWM clock Hz, period, ratio), wire: A 1000000 1000 250 (1 kHz,
# 25 %), B 1000000 1000 500 (1 kHz, 50 %), C 1000000 800 600 (1.25 kHz,
# 75 %); sampling: A 1000000 10000 2500 (100 Hz, 25 %), B 1000000 2500 1250
# (400 Hz, 50 %), C 1000000 1000 750 (1 kHz, 75 %).
#
# Limit [U]: with a wire every edge is an interrupt and a read(2) record, so
# the test frequencies stay near 1 kHz; when sampling, the read rate of
# GPIOGET bounds them.  Either way single edges move by tens of
# microseconds; the mean duty is checked, the smallest and largest are only
# reported.
#
# Environment: RPISOC_PWM_TOL percent for the frequency (default 1.0 [U]),
# RPISOC_PWM_DUTY_TOL percentage points (default 2.0 [U]), RPISOC_PWM_PIN
# (the sampled output pin, default 18),
# RPISOC_JUMPER_SECONDS (default 3), RPISOC_GPIOC (default /dev/gpioc0),
# RPISOC_GPIOCOUNT.
# Exit: 0 all passed; 1 a step failed; 2 usage or not allowed; 3 the node is
# disabled or did not attach, or the jumper pin is unusable (nothing was
# changed).

# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

node=${RPISOC_PWM_NODE:-/soc/pwm@7e20c000}
modules=${RPISOC_PWM_MODULES:-bcm283x_pwm}
tol=${RPISOC_PWM_TOL:-1.0}
dutyTol=${RPISOC_PWM_DUTY_TOL:-2.0}
settings="A:1000000:1000:250 B:1000000:1000:500 C:1000000:800:600"
sampleSettings="A:1000000:10000:2500 B:1000000:2500:1250 C:1000000:1000:750"
samplePin=${RPISOC_PWM_PIN:-18}
oid=dev.pwm.0
dry=0
jumper=""
modeOn=0

usage() {
	printf '%s\n' "usage: pwm-check.sh [-n] [-j PIN]   (PIN: a free GPIO input wired to the PWM pin; without -j the PWM pin is sampled)" >&2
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
[ -n "$jumper" ] || settings=$sampleSettings

plan() {
	planLine "ofwdump -P status -S $node   (disabled stops the run)"
	if [ -n "$jumper" ]; then
		planLine "sysctl -n dev.gpio.0.pin.$jumper.function; gpiocount -c $jumper   (jumper input, read only)"
		planCount="gpiocount -e both -t ${RPISOC_JUMPER_SECONDS:-3} $jumper"
	else
		planLine "sysctl -n dev.gpio.0.pin.$samplePin.function   (must read alt*, read only)"
		planCount="gpiocount -s -x <pwm_freq> -e both -t ${RPISOC_JUMPER_SECONDS:-3} $samplePin"
	fi
	for mod in $modules; do planLine "kldload $mod"; done
	planLine "sysctl -n $oid.freq $oid.mode   (mode must read 0)"
	for s in $settings; do
		IFS=: read -r name freq period ratio <<EOF
$s
EOF
		planLine "sysctl $oid.mode=0 $oid.freq=$freq $oid.period=$period $oid.ratio=$ratio $oid.mode=1; sysctl -n $oid.pwm_freq; $planCount ($name)"
	done
	planLine "sysctl $oid.mode=0"
	planLine "kldunload (newest first)   WARNING: writes CTL=0, may stop jack audio"
	planEnd pwm-check
}

needNumber RPISOC_PWM_TOL "$tol"
needNumber RPISOC_PWM_DUTY_TOL "$dutyTol"
needUint RPISOC_PWM_PIN "$samplePin"
[ "$dry" -eq 0 ] || plan
if [ -n "$jumper" ]; then jumperNeedPin "$jumper"; else jumperUseSample "$samplePin"; fi
toolInit pwm-check
requireRoot
jumperFindTool
logWarn "kldunload of the PWM module writes CTL=0 and may stop jack audio"

# pwmOff: mode 0 again, once.
pwmOff() {
	[ "$modeOn" -eq 1 ] || return 0
	modeOn=0
	sysctl "$oid.mode=0" >/dev/null
}

# modeIsZero: dev.pwm.0.mode reads 0.
modeIsZero() { [ "$(readNumber "$oid.mode")" = 0 ]; }

# stopDisabled MESSAGE: nothing was changed; exit 3.
stopDisabled() {
	logWarn "$1"
	stepDone "$2" 0 "stopped: $1"
	addExtra "outcome=stopped"
	rpisocPassExit=3
	toolFinish
}

# samplePreflight: the sampled output pin reads an alternate function; read
# only.  Sets jumperReason and fails when not.
samplePreflight() {
	spFunc=$(sysctl -n "dev.gpio.0.pin.$samplePin.function" 2>/dev/null) || spFunc=""
	case "$spFunc" in
	alt*) jumperReason="GPIO$samplePin reads '$spFunc'; sampled in place" ;;
	*)
		jumperReason="GPIO$samplePin function is '${spFunc:-unreadable}', not an alternate (PWM) function: set it with the overlay or pinctrl, or set RPISOC_PWM_PIN"
		return 1
		;;
	esac
}

# applySetting FREQ PERIOD RATIO: mode 0 first so a lower period cannot
# trip the ratio check, mode 1 last (it starts the output).
applySetting() {
	pwmOff
	sysctl "$oid.mode=0" >/dev/null &&
	    sysctl "$oid.freq=$1" >/dev/null &&
	    sysctl "$oid.period=$2" >/dev/null &&
	    sysctl "$oid.ratio=$3" >/dev/null &&
	    sysctl "$oid.mode=1" >/dev/null || return 1
	modeOn=1
}

# duty PERIOD RATIO: ratio / period in percent.
duty() { awk -v p="$1" -v r="$2" 'BEGIN { printf "%.4f\n", r / p * 100 }'; }

status=""
if ! status=$(ofwdump -P status -S "$node" 2>/dev/null); then
	stepMust node 1 "no node at $node (set RPISOC_PWM_NODE)"
fi
case "$status" in
*disabled*) stopDisabled "the pwm node is disabled in the device tree: enable it with the board's overlay (status = okay) and reboot, then run again" node ;;
esac
stepDone node 0 "node $node status '${status:-none}'"

# The node check above only reads; everything below needs the operator.
[ "${RPISOC_OWNER_PRESENT:-0}" = 1 ] ||
	toolDie 2 "the pin is driven from a wire the owner fitted and sound may stop: set RPISOC_OWNER_PRESENT=1"

if [ -n "$jumper" ]; then
	jumperPreflight || stopDisabled "$jumperReason" jumper
	stepMust jumper 0 "$jumperReason"
else
	samplePreflight || stopDisabled "$jumperReason" jumper
	stepMust jumper 0 "$jumperReason"
fi

for mod in $modules; do
	loadModule "$mod"
	stepMust "load-$mod" $? "$mod loaded"
done
if ! freq=$(readNumber "$oid.freq"); then
	stopDisabled "no dev.pwm.0: the driver did not attach (node disabled or no clock manager)" attach
fi
modeIsZero
stepMust attach $? "dev.pwm.0 attached, clock $freq Hz, mode 0"

onCleanup pwmOff
for s in $settings; do
	IFS=: read -r name freq period ratio <<EOF
$s
EOF
	applySetting "$freq" "$period" "$ratio"
	stepDone "set$name" $? "freq=$freq period=$period ratio=$ratio mode=1"
	expectHz=$(readNumber "$oid.pwm_freq")
	logInfo "set $name: driver pwm_freq ${expectHz:-na} Hz"
	jumperMeasure both "${expectHz:-0}"
	jumperFreqStep "freq$name" "${expectHz:-0}" "$tol"
	jumperDutyStep "$name-duty" "$(duty "$period" "$ratio")" "$dutyTol"
done

sysctl "$oid.mode=0" >/dev/null
modeOn=0
modeIsZero
stepDone restore $? "mode back to 0"

# the modules unload newest first, as the start steps loaded them
rev=""
for mod in $modules; do rev="$mod $rev"; done
for mod in $rev; do
	unloadModule "$mod"
	stepDone "unload-$mod" $? "$mod unloaded"
done
addExtra "tolPct=$tol dutyTolPoints=$dutyTol jumper=${jumper:-none} samplePin=$jumperPin"
toolFinish
