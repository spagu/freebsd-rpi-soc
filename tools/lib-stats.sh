#!/bin/sh
# Readings, sampling and statistics for the scripts in tools/.  Sourced by
# lib.sh, never run.  POSIX sh and POSIX awk only.
#
# Needs from lib.sh: rpisocSampleErrors, isNumber.

# ---- readings and statistics -------------------------------------------

# toCelsius VALUE: "52.3C", "52.3", "52300" (milli-degrees) -> 52.300.
toCelsius() {
	printf '%s\n' "$1" | awk '{
		v = $1
		sub(/[Cc]$/, "", v)
		if (v !~ /^-?[0-9]+(\.[0-9]+)?$/)
			exit 1
		n = v + 0
		if (n >= 1000 || n <= -1000)
			n = n / 1000
		printf "%.3f\n", n
	}'
}

# readCelsius OID: the sysctl in degrees Celsius; fails when it is unreadable.
readCelsius() {
	raw=$(sysctl -n "$1" 2>/dev/null) || return 1
	toCelsius "$raw"
}

# readNumber OID: the sysctl's first word; fails when unreadable or not a number.
readNumber() {
	raw=$(sysctl -n "$1" 2>/dev/null) || return 1
	# shellcheck disable=SC2086 # word splitting is intended: take the first word
	set -- $raw
	isNumber "${1:-}" || return 1
	printf '%s\n' "$1"
}

# collectSamples COUNT DELAY FILE FUNCTION...: each FUNCTION prints one value;
# one line of values per round goes to FILE.  A round in which a function
# fails is dropped and counted in rpisocSampleErrors.
collectSamples() {
	sampleCount=$1
	sampleDelay=$2
	sampleFile=$3
	shift 3
	rpisocSampleErrors=0
	: >"$sampleFile"
	i=0
	while [ "$i" -lt "$sampleCount" ]; do
		i=$((i + 1))
		row=""
		bad=0
		for fn in "$@"; do
			if val=$("$fn"); then
				row="$row $val"
			else
				bad=1
				break
			fi
		done
		if [ "$bad" -eq 0 ]; then
			printf '%s\n' "${row# }" >>"$sampleFile"
		else
			rpisocSampleErrors=$((rpisocSampleErrors + 1))
		fi
		sleep "$sampleDelay"
	done
}

# statSummary: stdin one number per line -> n= min= max= mean=
statSummary() {
	awk 'NF {
		v = $1 + 0; n++; s += v
		if (n == 1 || v < lo) lo = v
		if (n == 1 || v > hi) hi = v
	}
	END {
		if (n == 0) { print "n=0 min=na max=na mean=na"; exit }
		printf "n=%d min=%.3f max=%.3f mean=%.3f\n", n, lo, hi, s / n
	}'
}

# pairStats: stdin "a b ..." per line -> n= dMin= dMax= dMean= dMaxAbs= corr=
# with d = a - b and corr the Pearson correlation of a and b ("na" when one
# of them is constant).
pairStats() {
	awk 'NF >= 2 {
		n++; a[n] = $1 + 0; b[n] = $2 + 0
		d = a[n] - b[n]; sd += d
		if (n == 1 || d < dlo) dlo = d
		if (n == 1 || d > dhi) dhi = d
		ad = (d < 0) ? -d : d
		if (ad > dab) dab = ad
		sa += a[n]; sb += b[n]
	}
	END {
		if (n == 0) {
			print "n=0 dMin=na dMax=na dMean=na dMaxAbs=na corr=na"
			exit
		}
		ma = sa / n; mb = sb / n
		for (i = 1; i <= n; i++) {
			cab += (a[i] - ma) * (b[i] - mb)
			caa += (a[i] - ma) ^ 2
			cbb += (b[i] - mb) ^ 2
		}
		corr = "na"
		if (caa > 0 && cbb > 0)
			corr = sprintf("%.3f", cab / sqrt(caa * cbb))
		printf "n=%d dMin=%.3f dMax=%.3f dMean=%.3f dMaxAbs=%.3f corr=%s\n",
		    n, dlo, dhi, sd / n, dab, corr
	}'
}

# statField KEY LINE: the value of key=value in LINE.
statField() {
	printf '%s\n' "$2" | awk -v k="$1" '{
		for (i = 1; i <= NF; i++) {
			split($i, p, "=")
			if (p[1] == k) { print p[2]; exit }
		}
	}'
}
