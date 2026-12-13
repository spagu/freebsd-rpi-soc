#!/bin/sh
# Shared helpers of the on-target test scripts in tools/.  Sourced, never run:
#
#   . "$(dirname "$0")/lib.sh"
#   toolInit phase1-temp-vs-fan
#   ...
#   toolFinish
#
# POSIX sh and POSIX awk only, so it runs under FreeBSD /bin/sh.  Readings and
# statistics are in lib-stats.sh, which this file sources.
#
# Every script counts checks (pass of total) and ends with one line
#   RESULT <name> pass=<k> total=<n> [key=value ...]
# and exits 0 only when k == n and n > 0; a script may set rpisocPassExit
# to another code for an outcome where every check passed but the thing
# sought did not happen.  Everything a script loads or changes is undone by toolFinish, and by the EXIT trap when the script
# stops early (error, INT, TERM): hooks registered with onCleanup run first,
# then the modules this script loaded are unloaded, newest first.

set -u

rpisocLibDir=$(cd "$(dirname "$0")" && pwd)
rpisocRoot=$(cd "$rpisocLibDir/.." && pwd)
rpisocName=tool
rpisocPass=0
rpisocTotal=0
rpisocExtra=""
rpisocLoaded=""
rpisocHooks=""
rpisocTmp=""
rpisocCleaned=0
rpisocCleanFail=0
rpisocFinished=0
rpisocSampleErrors=0
rpisocCycleFail=0
rpisocPassExit=0

logInfo() { printf '%s\n' "INFO $*"; }
logWarn() { printf '%s\n' "WARN $*" >&2; }
logFail() { printf '%s\n' "FAIL $*" >&2; }

# toolInit NAME: names the run, makes the scratch directory, installs traps.
toolInit() {
	rpisocName=$1
	rpisocTmp=$(mktemp -d "${TMPDIR:-/tmp}/rpisoc.XXXXXX") || {
		logFail "cannot create a scratch directory"
		exit 2
	}
	trap rpisocOnExit EXIT
	trap 'exit 130' INT
	trap 'exit 129' HUP
	trap 'exit 143' TERM
}

# toolDie CODE MESSAGE: stop at once; the EXIT trap undoes and reports.
toolDie() {
	code=$1
	shift
	logFail "$*"
	exit "$code"
}

requireRoot() {
	[ "$(id -u)" -eq 0 ] || toolDie 2 "must run as root"
}

# needUint NAME VALUE: a usage error unless VALUE is a positive integer.
needUint() {
	case "$2" in
	'' | *[!0-9]* | 0) toolDie 2 "$1 must be a positive integer, got '$2'" ;;
	esac
}

# needNumber NAME VALUE: a usage error unless VALUE is a plain decimal.
needNumber() {
	isNumber "$2" || toolDie 2 "$1 must be a number, got '$2'"
}

isNumber() {
	printf '%s\n' "$1" | awk '{ exit !($0 ~ /^-?[0-9]+(\.[0-9]+)?$/) }'
}

addExtra() { rpisocExtra="$rpisocExtra $*"; }

printResult() {
	printf 'RESULT %s pass=%s total=%s%s\n' "$rpisocName" "$rpisocPass" \
	    "$rpisocTotal" "$rpisocExtra"
}

# ---- checks -------------------------------------------------------------

checkPass() {
	rpisocPass=$((rpisocPass + 1))
	rpisocTotal=$((rpisocTotal + 1))
	logInfo "PASS $*"
}

checkFail() {
	rpisocTotal=$((rpisocTotal + 1))
	logFail "$*"
}

# check DESCRIPTION COMMAND [ARG...]: counts one check by the command's status.
check() {
	desc=$1
	shift
	if "$@"; then
		checkPass "$desc"
	else
		checkFail "$desc"
		return 1
	fi
}

# mustPass DESCRIPTION COMMAND...: like check, but ends the run on failure.
mustPass() {
	check "$@" || toolFinish
}

# numLe/numGt/numEq A B: compare; false when either is not a number
# (for example "na" from the statistics).
numCompare() {
	awk -v a="$1" -v b="$2" -v op="$3" 'BEGIN {
		re = "^-?[0-9]+(\\.[0-9]+)?$"
		if (a !~ re || b !~ re) exit 1
		a += 0; b += 0
		if (op == "le") exit !(a <= b)
		if (op == "gt") exit !(a > b)
		exit !(a == b)
	}'
}
numLe() { numCompare "$1" "$2" le; }
numGt() { numCompare "$1" "$2" gt; }
numEq() { numCompare "$1" "$2" eq; }

# ---- cleanup ------------------------------------------------------------

# onCleanup FUNCTION: FUNCTION must be safe to call twice.
onCleanup() { rpisocHooks="$1 $rpisocHooks"; }

rpisocCleanup() {
	[ "$rpisocCleaned" -eq 0 ] || return 0
	rpisocCleaned=1
	for hook in $rpisocHooks; do
		"$hook" || rpisocCleanFail=1
	done
	for mod in $rpisocLoaded; do
		if kldunload "$mod" >/dev/null 2>&1; then
			logInfo "unloaded $mod"
		else
			logFail "cannot unload $mod"
			rpisocCleanFail=1
		fi
	done
	rpisocLoaded=""
	rm -rf "$rpisocTmp"
}

rpisocOnExit() {
	rc=$?
	trap - EXIT
	rpisocCleanup
	if [ "$rpisocFinished" -eq 0 ]; then
		addExtra "aborted=1"
		printResult
		[ "$rc" -ne 0 ] || rc=1
	fi
	exit "$rc"
}

# toolFinish: undo everything, count that as a check, print RESULT, exit.
toolFinish() {
	rpisocCleanup
	check "everything restored" test "$rpisocCleanFail" -eq 0
	rpisocFinished=1
	printResult
	if [ "$rpisocPass" -eq "$rpisocTotal" ]; then
		exit "$rpisocPassExit"
	fi
	exit 1
}

# ---- kernel modules -----------------------------------------------------

# modulePath NAME: RPISOC_MODDIR/NAME.ko, then driver/NAME/NAME.ko, then
# tools/NAME/NAME.ko (the test-only modules), else NAME.
modulePath() {
	for dir in "${RPISOC_MODDIR:-}" "$rpisocRoot/driver/$1" "$rpisocRoot/tools/$1"; do
		if [ -n "$dir" ] && [ -f "$dir/$1.ko" ]; then
			printf '%s\n' "$dir/$1.ko"
			return 0
		fi
	done
	printf '%s\n' "$1"
}

moduleLoaded() { kldstat -q -n "$1" >/dev/null 2>&1; }

# loadModule NAME: refuses a module that is already there, so what this
# script loads is exactly what it unloads.
loadModule() {
	if moduleLoaded "$1"; then
		logFail "$1 is already loaded"
		return 1
	fi
	kldload "$(modulePath "$1")" || return 1
	rpisocLoaded="$1 $rpisocLoaded"
	logInfo "loaded $1"
}

unloadModule() {
	kldunload "$1" || return 1
	unRest=""
	for unMod in $rpisocLoaded; do
		[ "$unMod" = "$1" ] || unRest="$unRest $unMod"
	done
	rpisocLoaded=${unRest# }
	logInfo "unloaded $1"
}

# cycleModule NAME COUNT DELAY [HOOK]: unload and load COUNT times; HOOK runs
# after every load.  Stops at the first failure; rpisocCycleFail is 1 then.
cycleModule() {
	cycleMod=$1
	cycleCount=$2
	cycleDelay=$3
	cycleHook=${4:-}
	rpisocCycleFail=0
	i=0
	while [ "$i" -lt "$cycleCount" ]; do
		i=$((i + 1))
		if ! unloadModule "$cycleMod"; then
			logFail "cycle $i of $cycleCount: $cycleMod unload"
			# shellcheck disable=SC2034 # read by the phase scripts that source this file
			rpisocCycleFail=1
			return 1
		fi
		sleep "$cycleDelay"
		if ! loadModule "$cycleMod"; then
			logFail "cycle $i of $cycleCount: $cycleMod load"
			# shellcheck disable=SC2034 # read by the phase scripts that source this file
			rpisocCycleFail=1
			return 1
		fi
		if [ -n "$cycleHook" ] && ! "$cycleHook"; then
			logFail "cycle $i of $cycleCount: $cycleHook"
			# shellcheck disable=SC2034 # read by the phase scripts that source this file
			rpisocCycleFail=1
			return 1
		fi
	done
}

# shellcheck source=lib-stats.sh
. "$rpisocLibDir/lib-stats.sh"

# shellcheck source=lib-operator.sh
. "$rpisocLibDir/lib-operator.sh"

# shellcheck source=lib-jumper.sh
. "$rpisocLibDir/lib-jumper.sh"
