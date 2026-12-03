#!/bin/sh
# Print the coverage of one driver file and fail below the threshold
# (98% of lines and of branches, per file).
#
#   coverage.sh <test program> <driver file without .c>

set -eu

testName=$1
sourceName=$2
threshold=${COVERAGE_MIN:-98}

report=$(gcov -b -o . "${testName}-${sourceName}.gcda" 2>/dev/null |
    grep -A4 "${sourceName}.c'")
echo "$report"

percent() {
	echo "$report" | sed -n "s/^$1:\([0-9.]*\)%.*/\1/p"
}

check() {
	value=$(percent "$1")
	[ -n "$value" ] || value=0
	awk -v v="$value" -v t="$threshold" 'BEGIN { exit !(v >= t) }' || {
		echo "coverage: ${sourceName}.c: $2 ${value}% < ${threshold}%" >&2
		exit 1
	}
}

check 'Lines executed' lines
# A file without branches reports "No branches"; that passes.
if echo "$report" | grep -q '^Taken at least once:'; then
	check 'Taken at least once' branches
fi
