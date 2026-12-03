#!/bin/sh
# Phase 2, Pi 5: rpifreq, CPU frequency levels.
#
#   phase2-freq.sh [--powerd]
#
# Loads rpifreq, and rpitemp beside it (the linker has to accept both), then
# for every level in dev.cpu.0.freq_levels ("2400/-1 2000/-1 ...", MHz first):
# sets dev.cpu.0.freq, waits RPISOC_SETTLE (2) seconds, reads the frequency
# back, the temperature (hw.rpitemp.temperature, "52.3C") and runs a timed awk
# loop of RPISOC_BENCH_ITERS (20000000) iterations; the rate is iterations
# per second from whole seconds of `date +%s`, so it is coarse [U].
# Pass:
#   - at least one level is listed, rpifreq and rpitemp load;
#   - every set is accepted and the readback equals the level;
#   - with two or more levels the rate at the highest level is at least
#     RPISOC_BENCH_MARGIN (1.0) times the rate at the lowest;
#   - the original frequency is back at the end.
# --powerd: afterwards starts powerd(8) with the clock at the lowest level,
# starts one busy loop per CPU (RPISOC_LOADCMD) and passes when the frequency
# after RPISOC_POWERD_WAIT (15) seconds is above the lowest level.
#
# powerd running at start is stopped (service powerd onestop) so that it does
# not override the sets, and started again at exit; /etc/rc.conf is never
# touched.  The original dev.cpu.0.freq is restored at exit.  Needs root.

# shellcheck disable=SC2329 # functions are passed by name to check/collectSamples
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"
toolInit phase2-freq

settle=${RPISOC_SETTLE:-2}
benchIters=${RPISOC_BENCH_ITERS:-20000000}
benchMargin=${RPISOC_BENCH_MARGIN:-1.0}
powerdWait=${RPISOC_POWERD_WAIT:-15}
loadCmd='awk BEGIN{while(1)x++}'
[ -z "${RPISOC_LOADCMD:-}" ] || loadCmd=$RPISOC_LOADCMD
withPowerd=0
freqOid=dev.cpu.0.freq
origFreq=""
freqPending=0
powerdWasRunning=0
powerdPid=""
loadPids=""

case "${1:-}" in
'') ;;
--powerd) withPowerd=1 ;;
*) toolDie 2 "usage: phase2-freq.sh [--powerd]" ;;
esac

# restoreFreq: put the original frequency back, once.
restoreFreq() {
	[ "$freqPending" -eq 1 ] || return 0
	freqPending=0
	sysctl "$freqOid=$origFreq" >/dev/null 2>&1
}

# restorePowerd: start powerd again if it ran when the script began.
restorePowerd() {
	[ "$powerdWasRunning" -eq 1 ] || return 0
	powerdWasRunning=0
	service powerd onestart >/dev/null 2>&1
}

# stopLoad / stopOwnPowerd: mirror of the --powerd start steps.
stopLoad() {
	for pid in $loadPids; do
		kill "$pid" 2>/dev/null
	done
	loadPids=""
	return 0
}

stopOwnPowerd() {
	[ -z "$powerdPid" ] || kill "$powerdPid" 2>/dev/null
	powerdPid=""
	return 0
}

# benchRate: iterations per second of a fixed awk loop (at least 1 s).
benchRate() {
	t0=$(date +%s)
	awk -v n="$benchIters" 'BEGIN { for (i = 0; i < n; i++) x += i % 7 }'
	t1=$(date +%s)
	awk -v n="$benchIters" -v a="$t0" -v b="$t1" \
	    'BEGIN { d = b - a; if (d < 1) d = 1; printf "%.0f\n", n / d }'
}

setFreq() { sysctl "$freqOid=$1" >/dev/null; }

needUint RPISOC_BENCH_ITERS "$benchIters"
needNumber RPISOC_BENCH_MARGIN "$benchMargin"
requireRoot

mustPass "rpifreq loads" loadModule rpifreq
mustPass "rpitemp loads beside rpifreq" loadModule rpitemp
levels=$(sysctl -n dev.cpu.0.freq_levels 2>/dev/null |
    tr ' ' '\n' | sed 's,/.*,,' | grep -E '^[0-9]+$')
mustPass "freq_levels lists at least one level" test -n "$levels"
origFreq=$(readNumber "$freqOid")
mustPass "$freqOid readable" test -n "$origFreq"
freqPending=1
onCleanup restoreFreq
onCleanup restorePowerd
if service powerd onestatus >/dev/null 2>&1; then
	powerdWasRunning=1
	service powerd onestop >/dev/null 2>&1
fi

levelCount=0
setFail=0
readbackFail=0
firstRate=""
lastRate=""
for level in $levels; do
	levelCount=$((levelCount + 1))
	if ! setFreq "$level"; then
		setFail=$((setFail + 1))
		continue
	fi
	sleep "$settle"
	readback=$(readNumber "$freqOid") || readback=na
	temp=$(readCelsius hw.rpitemp.temperature) || temp=na
	rate=$(benchRate)
	logInfo "LEVEL mhz=$level readback=$readback tempC=$temp rate=$rate"
	numEq "$readback" "$level" || readbackFail=$((readbackFail + 1))
	[ -n "$firstRate" ] || firstRate=$rate
	lastRate=$rate
done
check "every level accepted ($setFail refused of $levelCount)" \
    test "$setFail" -eq 0
check "every readback equals the level ($readbackFail differ)" \
    test "$readbackFail" -eq 0

# levels are listed highest first: the first rate is the highest level's.
if [ "$levelCount" -ge 2 ]; then
	check "rate at highest level ($firstRate) >= $benchMargin x lowest ($lastRate)" \
	    awk -v h="$firstRate" -v l="$lastRate" -v m="$benchMargin" \
	    'BEGIN { exit !(h + 0 >= l * m) }'
fi

if [ "$withPowerd" -eq 1 ]; then
	lowest=$(printf '%s\n' "$levels" | sort -n | sed -n '1p')
	setFreq "$lowest"
	onCleanup stopOwnPowerd
	onCleanup stopLoad
	powerd -P "$rpisocTmp/powerd.pid" -a hiadaptive -n hiadaptive
	powerdPid=$(cat "$rpisocTmp/powerd.pid" 2>/dev/null)
	cpus=$(readNumber hw.ncpu) || cpus=1
	i=0
	while [ "$i" -lt "$cpus" ]; do
		i=$((i + 1))
		$loadCmd &
		loadPids="$loadPids $!"
	done
	sleep "$powerdWait"
	underLoad=$(readNumber "$freqOid") || underLoad=na
	logInfo "powerd under load: $underLoad MHz, lowest $lowest MHz"
	check "powerd raised the clock under load ($underLoad > $lowest)" \
	    numGt "$underLoad" "$lowest"
	stopLoad
	stopOwnPowerd
	addExtra "powerdMhz=$underLoad"
fi

restoreFreq
restored=$(readNumber "$freqOid") || restored=na
check "original frequency restored ($restored, was $origFreq)" \
    numEq "$restored" "$origFreq"
addExtra "levels=$levelCount"
toolFinish
