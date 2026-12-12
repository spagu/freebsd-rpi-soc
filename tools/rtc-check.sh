#!/bin/sh
# Pi 5: the real-time clock through the stock efirtc(4) and the power button,
# issue #8.
#
#   rtc-check.sh [-n] [-b] [-w FILE] [-c FILE]
#
# The caller takes the board lock first (board-lock acquire <board> ...);
# this script does not.  Needs root.  It loads no module.
#
# No option: read only.  Reports the efirtc lines of dmesg, the time-of-day
# warnings of boot, the rtc and button devices of devinfo, machdep.efi*,
# machdep.disable_rtc_set, and checks that date is not before kern.boottime.
# FreeBSD has no base tool that reads the RTC on demand: the kernel reads it
# once at boot (inittodr, the source of kern.boottime) and writes it from
# resettodr, which runs when the system time is set and at shutdown [R]; with
# machdep.disable_rtc_set=1 it never writes [R].  Whether the Pi 5 UEFI
# firmware implements GetTime and SetTime is [U]: no efirtc line in dmesg
# means it does not, or efirt is off.
#
# -w FILE  (RPISOC_OWNER_PRESENT=1)  saves the current time to FILE, then sets
#          the system clock to the same time truncated to the second, which
#          makes the kernel write the RTC [R] (date(1); the system time
#          moves by less than a second).  Refused with exit 3 and nothing
#          changed when machdep.disable_rtc_set is not 0.  After a settle
#          time dmesg must show no "CLOCK_SETTIME error".  Then prints the
#          power-off survival procedure.
# -c FILE  after the owner's power-off: with RPISOC_OFF_MIN (minutes the
#          board was off) compares kern.boottime, the RTC as read at boot,
#          with the time saved in FILE plus the off time; the drift must be
#          within RPISOC_RTC_TOL seconds (default 120 [U]: the saved time
#          is not the moment of power-off, and the firmware and loader run
#          before the kernel reads the RTC).  Run it right after boot,
#          before ntpd or date change the clock: setting the system time moves
#          kern.boottime [R].  A boottime before the saved time means the
#          RTC did not keep the time.
# -b       (RPISOC_OWNER_PRESENT=1)  the operator presses the power button
#          once while dmesg is watched for RPISOC_BUTTON_SECS seconds
#          (default 10); only reports.  WARNING: hw.acpi.power_button_state
#          is S5 by default [R], which shuts the board down on a press; the
#          script refuses (exit 2) unless it reads NONE or RPISOC_BUTTON_OK=1.
# -n       prints the commands and changes nothing (no root, no board).
#
# The PMIC RTC battery on J5 and the trickle charger (off by default [U])
# are not touched by this script.
#
# Steps: efirtc, tod, dev-rtc, dev-button, clock (always); write, write-error
# (-w); drift (-c); button (-b).
# Exit: 0 all passed; 1 a step failed; 2 usage or not allowed; 3 refused with
# nothing changed.

# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

dry=0
doButton=0
writeFile=""
compareFile=""
settle=${RPISOC_RTC_SETTLE:-5}
tol=${RPISOC_RTC_TOL:-120}
buttonSecs=${RPISOC_BUTTON_SECS:-10}
bootLog=${RPISOC_BOOT_LOG:-/var/run/dmesg.boot}
usage="usage: rtc-check.sh [-n] [-b] [-w FILE] [-c FILE]"

while getopts nbw:c: opt; do
	case "$opt" in
	n) dry=1 ;;
	b) doButton=1 ;;
	w) writeFile=$OPTARG ;;
	c) compareFile=$OPTARG ;;
	*)
		printf '%s\n' "$usage" >&2
		exit 2
		;;
	esac
done
shift $((OPTIND - 1))
if [ $# -ne 0 ] || { [ -n "$writeFile" ] && [ -n "$compareFile" ]; } ||
    { [ "$doButton" -eq 1 ] && { [ -n "$writeFile" ] || [ -n "$compareFile" ]; }; }; then
	printf '%s\n' "$usage" >&2
	exit 2
fi

needUint RPISOC_RTC_SETTLE "$settle"
needUint RPISOC_RTC_TOL "$tol"
needUint RPISOC_BUTTON_SECS "$buttonSecs"
[ -z "$compareFile" ] || needUint RPISOC_OFF_MIN "${RPISOC_OFF_MIN:-}"

plan() {
	planLine "dmesg | grep -i efirtc; dmesg | grep time-of-day"
	planLine "sysctl -a | grep -i '^machdep.*efi'; sysctl -n machdep.disable_rtc_set"
	planLine "devinfo -v | grep -i -E 'rtc|efirtc|button|acpi_button'"
	planLine "date -u +%s; sysctl -n kern.boottime   (date not before boottime)"
	[ -z "$writeFile" ] || planLine "date -u +%s > $writeFile; date -u <same time to the second>   (the kernel writes the RTC; needs disable_rtc_set 0); sleep $settle; dmesg | grep CLOCK_SETTIME"
	[ -z "$compareFile" ] || planLine "read $compareFile; sysctl -n kern.boottime; boottime - saved - RPISOC_OFF_MIN*60 within $tol s"
	[ "$doButton" -eq 0 ] || planLine "sysctl -n hw.acpi.power_button_state   (refuse unless NONE or RPISOC_BUTTON_OK=1); dmesg; operator presses the button; sleep $buttonSecs; dmesg"
	planEnd rtc-check
}

[ "$dry" -eq 0 ] || plan
toolInit rtc-check
requireRoot

# stopRefused MESSAGE STEP: nothing was changed; exit 3.
stopRefused() {
	logWarn "$1"
	stepDone "$2" 0 "stopped: $1"
	addExtra "outcome=stopped"
	rpisocPassExit=3
	toolFinish
}

# listing NAME PATTERN: the devinfo -v lines that match, as INFO lines; prints
# their number.
listing() {
	devinfo -v 2>/dev/null | grep -i -E "$2" >"$rpisocTmp/list.$1"
	while read -r line; do logInfo "$1: $line" >&2; done <"$rpisocTmp/list.$1"
	wc -l <"$rpisocTmp/list.$1" | tr -d ' '
}

# bootSeconds: the seconds of kern.boottime, "{ sec = N, usec = M } ..." or N.
bootSeconds() {
	sysctl -n kern.boottime 2>/dev/null |
	    sed -n -e 's/^\([0-9][0-9]*\)$/\1/p' \
	    -e 's/^[^0-9]*sec = \([0-9][0-9]*\).*/\1/p'
}

# ---- read only survey ------------------------------------------------------

# The message buffer may have wrapped since boot; the saved copy has not.
cat "$bootLog" >"$rpisocTmp/dmesg.0" 2>/dev/null
dmesg >>"$rpisocTmp/dmesg.0" 2>/dev/null
if grep -i efirtc "$rpisocTmp/dmesg.0" >"$rpisocTmp/efi"; then
	while read -r line; do logInfo "dmesg: $line"; done <"$rpisocTmp/efi"
	stepDone efirtc 0 "efirtc present in dmesg"
else
	stepDone efirtc 1 "no efirtc line in dmesg: firmware may lack GetTime/SetTime or efirt is off [U]"
fi
if grep -i -E 'no time-of-day|CLOCK_SETTIME' "$rpisocTmp/dmesg.0" >"$rpisocTmp/tod"; then
	while read -r line; do logFail "dmesg: $line"; done <"$rpisocTmp/tod"
	stepDone tod 1 "the kernel could not use the clock"
else
	stepDone tod 0 "no time-of-day warning in dmesg"
fi
sysctl -a 2>/dev/null | grep -i '^machdep.*efi' >"$rpisocTmp/mach"
while read -r line; do logInfo "sysctl: $line"; done <"$rpisocTmp/mach"
disableSet=$(sysctl -n machdep.disable_rtc_set 2>/dev/null || echo na)
logInfo "machdep.disable_rtc_set=$disableSet (1 stops the kernel writing the RTC)"
n=$(listing rtc 'rtc|efirtc')
stepDone dev-rtc 0 "$n rtc lines in devinfo"
n=$(listing button 'button|acpi_button')
stepDone dev-button 0 "$n button lines in devinfo"
nowSec=$(date -u +%s)
bootSec=$(bootSeconds)
if numLe "${bootSec:-na}" "${nowSec:-na}"; then
	stepDone clock 0 "now=$nowSec boottime=$bootSec"
else
	stepDone clock 1 "now=${nowSec:-na} boottime=${bootSec:-na}"
fi

# ---- -w: write ---------------------------------------------------------------

writeRtc() {
	[ "${RPISOC_OWNER_PRESENT:-0}" = 1 ] ||
		toolDie 2 "the system clock is set: set RPISOC_OWNER_PRESENT=1"
	[ "$disableSet" = 0 ] ||
		stopRefused "machdep.disable_rtc_set is '$disableSet', the kernel would not write the RTC: set it to 0 first" write
	printf 'savedEpoch=%s\n' "$nowSec" >"$writeFile" ||
		toolDie 2 "cannot write $writeFile"
	setText=$(date -u +%Y%m%d%H%M.%S)
	date -u "$setText" >/dev/null
	stepDone write $? "saved $nowSec to $writeFile, system clock set to $setText"
	sleep "$settle"
	if dmesg 2>/dev/null | grep -i 'CLOCK_SETTIME error' >"$rpisocTmp/seterr"; then
		cat "$rpisocTmp/seterr" >&2
		stepDone write-error 1 "the RTC write failed"
	else
		stepDone write-error 0 "no CLOCK_SETTIME error after $settle s"
	fi
	logInfo "survival test: 1 power the board off now and note the minutes"
	logInfo "survival test: 2 power on; before ntpd or date run RPISOC_OFF_MIN=<minutes> rtc-check.sh -c $writeFile"
}

# ---- -c: compare ---------------------------------------------------------------

compareRtc() {
	saved=$(sed -n 's/^savedEpoch=\([0-9][0-9]*\)$/\1/p' "$compareFile" 2>/dev/null)
	[ -n "$saved" ] || toolDie 2 "no savedEpoch in $compareFile"
	expect=$((saved + RPISOC_OFF_MIN * 60))
	drift=$(absDiff "${bootSec:-0}" "$expect")
	detail="saved=$saved offMin=$RPISOC_OFF_MIN boottime=${bootSec:-na} expected=$expect driftS=$drift tolS=$tol"
	if [ -n "$bootSec" ] && [ "$bootSec" -lt "$saved" ]; then
		stepDone drift 1 "boottime before the saved time: the RTC did not keep the time ($detail)"
	elif numLe "$drift" "$tol"; then
		stepDone drift 0 "$detail"
	else
		stepDone drift 1 "$detail"
	fi
	addExtra "driftS=$drift"
}

# ---- -b: power button ---------------------------------------------------------

watchButton() {
	[ "${RPISOC_OWNER_PRESENT:-0}" = 1 ] ||
		toolDie 2 "the operator presses the button: set RPISOC_OWNER_PRESENT=1"
	state=$(sysctl -n hw.acpi.power_button_state 2>/dev/null || echo unreadable)
	logInfo "hw.acpi.power_button_state=$state"
	if [ "$state" != NONE ] && [ "${RPISOC_BUTTON_OK:-0}" != 1 ]; then
		toolDie 2 "hw.acpi.power_button_state is '$state' and a press may shut the board down: set it to NONE or RPISOC_BUTTON_OK=1"
	fi
	dmesg >"$rpisocTmp/before" 2>/dev/null
	logInfo "press the power button once now; watching dmesg for $buttonSecs s"
	sleep "$buttonSecs"
	dmesg >"$rpisocTmp/after" 2>/dev/null
	diff "$rpisocTmp/before" "$rpisocTmp/after" | sed -n 's/^> //p' >"$rpisocTmp/new"
	while read -r line; do logInfo "new: $line"; done <"$rpisocTmp/new"
	if grep -q -i -E 'button|power' "$rpisocTmp/new"; then
		stepDone button 0 "a button or power line appeared in dmesg"
	else
		stepDone button 1 "no button line in dmesg: the event may be in devd only [U]"
	fi
	addExtra "powerButtonState=$state"
}

[ -z "$writeFile" ] || writeRtc
[ -z "$compareFile" ] || compareRtc
[ "$doButton" -eq 0 ] || watchButton
toolFinish
