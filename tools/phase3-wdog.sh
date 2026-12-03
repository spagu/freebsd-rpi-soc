#!/bin/sh
# Phase 3, Pi 5: rpiwdog and watchdogd(8).
#
#   phase3-wdog.sh [--hang]
#
# Default run, safe: loads rpiwdog, checks /dev/fido exists and the watchdog
# is off (hw.rpiwdog.timeout_ms 0), starts `watchdogd -t 8`, waits
# RPISOC_WDOG_SETTLE (3) seconds and checks it is armed (timeout_ms above 0
# and at most 16000, armed_count grew), then stops watchdogd with SIGTERM,
# waits for it to leave and checks the watchdog is disarmed (timeout_ms 0)
# and that rpiwdog unloads (the module refuses while armed).
#
# --hang: THIS RESETS THE BOARD.  After the armed check watchdogd is stopped
# with SIGSTOP, so nothing pats the watchdog and the hardware must reset the
# machine within the 8 s timeout.  Refused unless RPISOC_OWNER_PRESENT=1 is
# set, which says the owner is at the board and agrees.  The script prints
# its RESULT line with hang=pending before it stops watchdogd; if the board
# is still up after RPISOC_HANG_WAIT (30) seconds the check "board reset"
# fails, watchdogd is continued and stopped, and everything is undone.  After
# a reset the verdict is the next boot: the tester looks at uptime.
#
# Needs root.  Loads rpiwdog and unloads it again; a watchdogd this script
# started is stopped on every way out.

# shellcheck disable=SC2329 # functions are passed by name to check/collectSamples
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"
toolInit phase3-wdog

settle=${RPISOC_WDOG_SETTLE:-3}
hangWait=${RPISOC_HANG_WAIT:-30}
fido=${RPISOC_FIDO:-/dev/fido}
pidFile=$rpisocTmp/watchdogd.pid
hang=0
dogPid=""

case "${1:-}" in
'') ;;
--hang) hang=1 ;;
*) toolDie 2 "usage: phase3-wdog.sh [--hang]" ;;
esac

if [ "$hang" -eq 1 ] && [ "${RPISOC_OWNER_PRESENT:-0}" != 1 ]; then
	logFail "--hang resets the board; set RPISOC_OWNER_PRESENT=1 if the owner is present"
	addExtra "refused=1"
	rpisocFinished=1
	printResult
	exit 2
fi

# stopDog: continue and terminate our watchdogd, then wait for it to go.
stopDog() {
	[ -n "$dogPid" ] || return 0
	pid=$dogPid
	dogPid=""
	kill -CONT "$pid" 2>/dev/null
	kill -TERM "$pid" 2>/dev/null
	i=0
	while [ "$i" -lt 10 ] && [ -f "$pidFile" ] && kill -0 "$pid" 2>/dev/null; do
		i=$((i + 1))
		sleep 1
	done
	return 0
}

armedNow() {
	timeout=$(readNumber hw.rpiwdog.timeout_ms) || return 1
	numGt "$timeout" 0 && numLe "$timeout" 16000
}

disarmedNow() { numEq "$(readNumber hw.rpiwdog.timeout_ms)" 0; }

needUint RPISOC_WDOG_SETTLE "$settle"
needUint RPISOC_HANG_WAIT "$hangWait"
requireRoot

mustPass "rpiwdog loads" loadModule rpiwdog
mustPass "$fido exists" test -e "$fido"
mustPass "watchdog off after load" disarmedNow
count0=$(readNumber hw.rpiwdog.armed_count)
mustPass "hw.rpiwdog.armed_count readable" test -n "$count0"

onCleanup stopDog
mustPass "watchdogd -t 8 starts" watchdogd -t 8 -I "$pidFile"
dogPid=$(cat "$pidFile" 2>/dev/null)
mustPass "watchdogd left a pid" test -n "$dogPid"
sleep "$settle"
check "watchdog armed (timeout_ms $(readNumber hw.rpiwdog.timeout_ms))" armedNow
count1=$(readNumber hw.rpiwdog.armed_count) || count1=na
check "armed_count grew ($count0 -> $count1)" numGt "$count1" "$count0"

if [ "$hang" -eq 1 ]; then
	logWarn "HANG TEST: stopping watchdogd now; the board must reset within 8 s"
	sync
	addExtra "hang=pending"
	printResult
	rpisocExtra=${rpisocExtra% hang=pending}
	kill -STOP "$dogPid"
	sleep "$hangWait"
	checkFail "board reset within $hangWait s"
	toolFinish
fi

stopDog
check "watchdog disarmed after watchdogd stopped" disarmedNow
check "rpiwdog unloads" unloadModule rpiwdog
addExtra "armed=$count0:$count1"
toolFinish
