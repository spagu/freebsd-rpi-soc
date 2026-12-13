#!/bin/sh
# Step lines, error maths and dry-run output for the bench scripts in
# tools/ (clk-pin.sh, auxspi-loop.sh, pwm-check.sh, rtc-check.sh).  Sourced
# by lib.sh, never run.  POSIX sh and POSIX awk only.
#
# Needs from lib.sh: isNumber, logFail, numLe, rpisocPass, rpisocTotal.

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

# hexPattern N: N bytes in hex, "a5 dc 13 ...", never all equal for N > 1.
hexPattern() {
	awk -v n="$1" 'BEGIN {
		for (i = 0; i < n; i++)
			printf "%s%02x", (i ? " " : ""), (165 + i * 37) % 256
		printf "\n"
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
