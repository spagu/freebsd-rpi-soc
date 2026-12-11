#!/bin/sh
# Operator readings, step lines and dry-run output for the bench scripts in
# tools/ (clk-pin.sh, auxspi-loop.sh, pwm-check.sh).  Sourced by lib.sh, never
# run.  POSIX sh and POSIX awk only.
#
# Needs from lib.sh: isNumber, logFail, numLe, rpisocPass, rpisocTotal.
#
# Readings come from RPISOC_READINGS (space-separated, used in order; for
# a run without a terminal) and then from standard input, one line each.

rpisocReadings=${RPISOC_READINGS:-}
rpisocAnswer=""

# askReading PROMPT: sets rpisocAnswer to the number the operator gave (no
# command substitution: the list of readings is consumed here); fails at end
# of input or when the answer is not a plain decimal.
askReading() {
	arPrompt=$1
	if [ -n "$rpisocReadings" ]; then
		# shellcheck disable=SC2086 # word splitting is intended: the list
		set -- $rpisocReadings
		arValue=$1
		shift
		rpisocReadings="$*"
	else
		printf '%s ' "$arPrompt" >&2
		read -r arValue || return 1
	fi
	rpisocAnswer=$arValue
	isNumber "$arValue"
}

# relErrPct MEASURED EXPECTED: |measured - expected| / expected in percent,
# four decimals; fails when EXPECTED is not positive.
relErrPct() {
	awk -v m="$1" -v e="$2" 'BEGIN {
		if (e + 0 <= 0) exit 1
		d = m - e
		if (d < 0) d = -d
		printf "%.4f\n", d / e * 100
	}'
}

# absDiff A B: |A - B|, four decimals.
absDiff() {
	awk -v a="$1" -v b="$2" 'BEGIN {
		d = a - b
		if (d < 0) d = -d
		printf "%.4f\n", d
	}'
}

# stepDone NAME STATUS [DETAIL...]: one results line per step, counted as
# one check; STATUS 0 is a pass.
stepDone() {
	sdName=$1
	sdStatus=$2
	shift 2
	rpisocTotal=$((rpisocTotal + 1))
	if [ "$sdStatus" -eq 0 ]; then
		rpisocPass=$((rpisocPass + 1))
		printf 'STEP %s PASS %s\n' "$sdName" "$*"
	else
		printf 'STEP %s FAIL %s\n' "$sdName" "$*"
		logFail "step $sdName"
	fi
}

# stepMust NAME STATUS [DETAIL...]: stepDone, and the run ends on a failure.
stepMust() {
	stepDone "$@"
	[ "$2" -eq 0 ] || toolFinish
}

# planLine COMMAND...: one line of a -n (dry-run) plan.
planLine() { printf 'DRY %s\n' "$*"; }

# planEnd NAME: closes a dry run; nothing was loaded, read or changed.
planEnd() {
	printf 'RESULT %s pass=0 total=0 dryRun=1\n' "$1"
	exit 0
}

# readingStep NAME PROMPT EXPECTED TOL: asks the operator, compares the
# reading with EXPECTED within TOL percent, prints the step line.
readingStep() {
	rsName=$1
	if ! askReading "$2"; then
		stepDone "$rsName" 1 "no usable reading (expected=$3)"
		return 1
	fi
	rsValue=$rpisocAnswer
	rsErr=$(relErrPct "$rsValue" "$3") || rsErr=na
	if numLe "$rsErr" "$4"; then
		stepDone "$rsName" 0 "expected=$3 measured=$rsValue errPct=$rsErr tolPct=$4"
	else
		stepDone "$rsName" 1 "expected=$3 measured=$rsValue errPct=$rsErr tolPct=$4"
		return 1
	fi
}
