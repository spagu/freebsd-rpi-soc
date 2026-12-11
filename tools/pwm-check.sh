#!/bin/sh
# Pi 4, Zero 2 W and Pi 3 B: the stock bcm283x_pwm on the header, issue #11.
#
#   pwm-check.sh [-n]
#
# The caller takes the board lock first (board-lock acquire <board> ...);
# this script does not.  The operator is at the board with a counter or scope
# on the channel 1 pin (GPIO12 or GPIO18, set to its PWM function by the
# overlay or pinctrl; this script does not set pins) and RPISOC_OWNER_PRESENT=1
# is set.  Needs root.
#
# -n prints the commands and changes nothing (no root, no board needed).
#
# WARNING: kldunload of the PWM module writes CTL=0 (bcm_pwm_detach, then
# bcm_pwm_reconf) [R], which may stop sound on the 3.5 mm jack that the
# firmware drives through the same block [U].  Stop audio first; the script
# unloads the modules at the end, as everything it loads.
#
# Steps:
#   1 node    the pwm node's status through ofwdump (RPISOC_PWM_NODE, default
#             /soc/pwm@7e20c000 [U]); "disabled" stops the run with exit 3
#             and the message to enable the node in the device tree overlay
#   2 load    bcm283x_clkman, then bcm283x_pwm (RPISOC_PWM_MODULES)
#   3 attach  dev.pwm.0.freq exists (a disabled node attaches nothing: exit 3)
#             and mode reads 0
#   4 set A, B, C   mode=0, freq, period, ratio, then mode=1, and the
#             operator types frequency (Hz) and duty (percent) from the
#             counter; checked against dev.pwm.0.pwm_freq and ratio/period
#   5 restore dev.pwm.0.mode=0, read back as 0
#   6 unload  both modules, newest first
# Settings (PWM clock Hz, period, ratio): A 1000000 1000 250 (1 kHz, 25 %),
# B 1000000 1000 500 (1 kHz, 50 %), C 10000000 1000 750 (10 kHz, 75 %).
#
# Environment: RPISOC_PWM_TOL percent for the frequency (default 1.0 [U]),
# RPISOC_PWM_DUTY_TOL percentage points (default 2.0 [U]), RPISOC_READINGS
# (counter values, frequency then duty per setting, without a terminal).
# Exit: 0 all passed; 1 a step failed; 2 usage or not allowed; 3 the node is
# disabled or did not attach (nothing was changed).

# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

node=${RPISOC_PWM_NODE:-/soc/pwm@7e20c000}
modules=${RPISOC_PWM_MODULES:-bcm283x_clkman bcm283x_pwm}
tol=${RPISOC_PWM_TOL:-1.0}
dutyTol=${RPISOC_PWM_DUTY_TOL:-2.0}
settings="A:1000000:1000:250 B:1000000:1000:500 C:10000000:1000:750"
oid=dev.pwm.0
dry=0
modeOn=0

case "${1:-}" in
'') ;;
-n) dry=1 ;;
*)
	printf '%s\n' "usage: pwm-check.sh [-n]" >&2
	exit 2
	;;
esac

plan() {
	planLine "ofwdump -P status $node   (disabled stops the run)"
	for mod in $modules; do planLine "kldload $mod"; done
	planLine "sysctl -n $oid.freq $oid.mode   (mode must read 0)"
	for s in $settings; do
		IFS=: read -r name freq period ratio <<EOF
$s
EOF
		planLine "sysctl $oid.mode=0 $oid.freq=$freq $oid.period=$period $oid.ratio=$ratio $oid.mode=1; sysctl -n $oid.pwm_freq; read counter ($name)"
	done
	planLine "sysctl $oid.mode=0"
	planLine "kldunload (newest first)   WARNING: writes CTL=0, may stop jack audio"
	planEnd pwm-check
}

needNumber RPISOC_PWM_TOL "$tol"
needNumber RPISOC_PWM_DUTY_TOL "$dutyTol"
[ "$dry" -eq 0 ] || plan
toolInit pwm-check
requireRoot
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

# dutyStep NAME EXPECTED: the operator's duty reading against EXPECTED.
dutyStep() {
	if ! askReading "$1 duty in percent (expected $2):"; then
		stepDone "$1-duty" 1 "no usable reading (expected=$2)"
		return 1
	fi
	dv=$rpisocAnswer
	dutyDiff=$(absDiff "$dv" "$2")
	if numLe "$dutyDiff" "$dutyTol"; then
		stepDone "$1-duty" 0 "expected=$2 measured=$dv diffPoints=$dutyDiff tolPoints=$dutyTol"
	else
		stepDone "$1-duty" 1 "expected=$2 measured=$dv diffPoints=$dutyDiff tolPoints=$dutyTol"
		return 1
	fi
}

status=""
if ! status=$(ofwdump -P status "$node" 2>/dev/null); then
	stepMust node 1 "no node at $node (set RPISOC_PWM_NODE)"
fi
case "$status" in
*disabled*) stopDisabled "the pwm node is disabled in the device tree: enable it with the board's overlay (status = okay) and reboot, then run again" node ;;
esac
stepDone node 0 "node $node status '${status:-none}'"

# The node check above only reads; everything below needs the operator.
[ "${RPISOC_OWNER_PRESENT:-0}" = 1 ] ||
	toolDie 2 "a counter is read and sound may stop: set RPISOC_OWNER_PRESENT=1"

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
	readingStep "freq$name" "$name frequency in Hz (expected $expectHz):" \
	    "${expectHz:-0}" "$tol"
	dutyStep "$name" "$(duty "$period" "$ratio")"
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
addExtra "tolPct=$tol dutyTolPoints=$dutyTol"
toolFinish
