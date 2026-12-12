#!/bin/sh
# Jumper-wire measurement for the bench scripts in tools/ (clk-pin.sh,
# pwm-check.sh).  Sourced by lib.sh, never run.  POSIX sh and POSIX awk only.
#
# No oscilloscope or counter: a wire from the output pin under test to a
# free GPIO input of the same board, and tools/gpiocount (make gpiocount)
# counts the edges through gpioc(4) and prints one key=value line.  The
# helpers here find that tool, check the input pin before anything drives
# the output, run it, and turn its line into step lines.
#
# Without a wire (jumperUseSample PIN) the output pin itself is measured:
# gpiocount -s reads its level in a tight loop through gpioc(4), which
# works whatever the pin's function is, and needs no change to the pin.
# The expected frequency goes with it (-x): it sets the sampling rate the
# run must reach and keeps a fast signal from aliasing to a slow one.
#
# Needs from lib.sh and lib-operator.sh: toolDie, stepDone, isNumber,
# relErrPct, absDiff, numLe, rpisocLibDir, rpisocTmp.
#
# Environment: RPISOC_GPIOCOUNT (path of gpiocount; default tools/gpiocount,
# then PATH), RPISOC_GPIOC (default /dev/gpioc0), RPISOC_JUMPER_SECONDS
# (collection time per measurement, default 3).

# shellcheck disable=SC2154 # rpisocLibDir and rpisocTmp are lib.sh variables
jumperPin=""
jumperDev=${RPISOC_GPIOC:-/dev/gpioc0}
jumperSeconds=${RPISOC_JUMPER_SECONDS:-3}
jumperBin=""
jumperLine=""
jumperRc=0
jumperReason=""
jumperSampling=0

# jumperNeedPin VALUE: a usage error unless VALUE is a pin number.
jumperNeedPin() {
	case "$1" in
	'' | *[!0-9]*) toolDie 2 "-j needs a pin number, got '$1'" ;;
	esac
	jumperPin=$1
}

# jumperUseSample PIN: no wire; PIN is the output itself, measured by sampling.
jumperUseSample() {
	jumperSampling=1
	jumperPin=$1
}

# jumperFindTool: sets jumperBin to gpiocount or ends with exit 2.
jumperFindTool() {
	jumperBin=${RPISOC_GPIOCOUNT:-}
	[ -n "$jumperBin" ] || jumperBin="$rpisocLibDir/gpiocount"
	[ -x "$jumperBin" ] || jumperBin=$(command -v gpiocount 2>/dev/null)
	[ -n "$jumperBin" ] && [ -x "$jumperBin" ] ||
	    toolDie 2 "gpiocount not found: build it with 'make gpiocount' (or set RPISOC_GPIOCOUNT)"
}

# jumperPreflight: the jumper pin reads function "input" and gpiocount -c
# accepts it (an input, edge capable, no interrupt attached); read only.
# Sets jumperReason and fails when not.
jumperPreflight() {
	jpFunc=$(sysctl -n "dev.gpio.0.pin.$jumperPin.function" 2>/dev/null) || jpFunc=""
	if [ "$jpFunc" != input ]; then
		jumperReason="GPIO$jumperPin function is '${jpFunc:-unreadable}', not 'input'"
		return 1
	fi
	if ! jpOut=$("$jumperBin" -c -f "$jumperDev" "$jumperPin" 2>&1); then
		jumperReason="gpiocount -c: $jpOut"
		return 1
	fi
	jumperReason="GPIO$jumperPin is an input and free"
}

# jumperMeasure EDGE [HZ]: runs gpiocount for jumperSeconds; jumperLine is
# its result line, jumperRc its exit status (0 only for a valid
# measurement), jumperReason its message on failure.  In sampling mode HZ
# (the expected frequency, rounded to a whole number) goes as -x.
jumperMeasure() {
	jmEdge=$1
	jmHz=$(awk -v h="${2:-0}" 'BEGIN { printf "%d", h + 0.5 }')
	set -- -f "$jumperDev" -t "$jumperSeconds" -e "$jmEdge"
	if [ "$jumperSampling" -eq 1 ]; then
		[ "$jmHz" -le 0 ] || set -- -x "$jmHz" "$@"
		set -- -s "$@"
	fi
	jumperLine=$("$jumperBin" "$@" "$jumperPin" 2>"$rpisocTmp/gpiocount.err")
	jumperRc=$?
	jumperReason=$(tr '\n' ' ' <"$rpisocTmp/gpiocount.err")
}

# jumperField KEY: the value of KEY=VALUE in jumperLine, empty when absent.
jumperField() {
	printf '%s\n' "$jumperLine" | awk -v k="$1" '{
		for (i = 1; i <= NF; i++)
			if (index($i, k "=") == 1) { print substr($i, length(k) + 2); exit }
	}'
}

# jumperQuality: what a sampled run adds to a step line (nothing with a wire).
jumperQuality() {
	[ "$jumperSampling" -eq 1 ] || return 0
	printf ' usablePct=%s perHalf=%s boundPct=%s' "$(jumperField usablePct)" \
	    "$(jumperField perHalf)" "$(jumperField freqBoundPct)"
}

# jumperFail NAME: the step line of a failed measurement.
jumperFail() {
	stepDone "$1" 1 "no valid measurement: gpiocount rc=$jumperRc status=$(jumperField status) $jumperReason"
}

# jumperFreqStep NAME EXPECTED TOL: the measured frequency against EXPECTED
# within TOL percent.
jumperFreqStep() {
	[ "$jumperRc" -eq 0 ] || { jumperFail "$1"; return 1; }
	jfValue=$(jumperField freqHz)
	jfErr=$(relErrPct "$jfValue" "$2") || jfErr=na
	if numLe "$jfErr" "$3"; then
		stepDone "$1" 0 "expected=$2 measured=$jfValue errPct=$jfErr tolPct=$3 events=$(jumperField events)$(jumperQuality)"
	else
		stepDone "$1" 1 "expected=$2 measured=$jfValue errPct=$jfErr tolPct=$3 events=$(jumperField events)$(jumperQuality)"
		return 1
	fi
}

# jumperDutyStep NAME EXPECTED TOL: the mean duty (percent) against EXPECTED
# within TOL percentage points; the smallest and largest are only reported
# (interrupt latency moves single edges).
jumperDutyStep() {
	[ "$jumperRc" -eq 0 ] || { jumperFail "$1"; return 1; }
	jdValue=$(jumperField dutyMeanPct)
	jdDiff=$(absDiff "$jdValue" "$2")
	jdInfo="expected=$2 measured=$jdValue diffPoints=$jdDiff tolPoints=$3 min=$(jumperField dutyMinPct) max=$(jumperField dutyMaxPct)$(jumperQuality)"
	if isNumber "$jdValue" && numLe "$jdDiff" "$3"; then
		stepDone "$1" 0 "$jdInfo"
	else
		stepDone "$1" 1 "$jdInfo"
		return 1
	fi
}
