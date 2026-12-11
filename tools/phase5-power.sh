#!/bin/sh
# Phase 5, Pi 4 and Zero 2 W: rpipower, firmware power domains.
#
#   phase5-power.sh                      read only (default)
#   phase5-power.sh --toggle [DOMAIN]    switch one domain and back
#
# Read-only run: loads rpipower, lists the domains from
# dev.rpipower.0.domain.<name>.id, checks hw.rpipower.allow_control is 0 and
# that id, state and settle_us of every domain read back, then does
# RPISOC_CYCLES (20) unload/load cycles; after every load all states must
# equal the ones seen first.  Pause: RPISOC_CYCLE_DELAY (1).
#
# --toggle: switches hardware, so it needs RPISOC_OWNER_PRESENT=1 and
# refuses "sdcard" (the root file system lives there; the driver answers
# EBUSY anyway).  Without DOMAIN the domain follows dev.rpipower.0.board
# (boardDomain below).  It saves hw.rpipower.allow_control from the kernel
# environment, sets it to 1 (kenv) before kldload, switches the domain to
# the opposite of its state and back, checking the state after each,
# unloads (the module puts back what it switched), loads again and checks
# the state equals the one before the test.  At exit the kenv value is
# restored, or removed if there was none.
#
# Outcome of --toggle, in RESULT as outcome=:
#   switched  both switches took; exit 0 when every check passed
#   refused   the firmware ignored the first switch: the write failed with
#             EIO and the state stayed as it was.  Nothing was switched, so
#             the back-switch is skipped; exit 3 when every other check
#             passed
#   failed    any other error of the first switch; counted as FAILs
#
# RPISOC_MODDIR: directory with the .ko files.  Needs root.

# shellcheck disable=SC2329 # functions are passed by name to check/collectSamples
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"
toolInit phase5-power

cycles=${RPISOC_CYCLES:-20}
cycleDelay=${RPISOC_CYCLE_DELAY:-1}
tunable=hw.rpipower.allow_control
domOid=dev.rpipower.0.domain
toggle=0
toggleDom=""
outcome=""
switchErr=""
kenvSaved=""
kenvHad=0
kenvTouched=0
baseline=""
badFields=0

case "${1:-}" in
'') ;;
--toggle)
	toggle=1
	toggleDom=${2:-}
	;;
*) toolDie 2 "usage: phase5-power.sh [--toggle [DOMAIN]]" ;;
esac

# restoreKenv: put the tunable back as found, once.
restoreKenv() {
	[ "$kenvTouched" -eq 1 ] || return 0
	kenvTouched=0
	if [ "$kenvHad" -eq 1 ]; then
		kenv "$tunable=$kenvSaved" >/dev/null
	else
		kenv -u "$tunable" >/dev/null
	fi
}

# listDomains: the domain names the module offers.
listDomains() {
	sysctl -N "$domOid" 2>/dev/null |
	    sed -n "s/^dev\\.rpipower\\.0\\.domain\\.\\([^.]*\\)\\.id\$/\\1/p"
}

# snapshot: "name=state ..." of all domains, na for an unreadable state.
snapshot() {
	out=""
	for d in $domains; do
		st=$(readNumber "$domOid.$d.state") || st=na
		out="$out$d=$st "
	done
	printf '%s\n' "$out"
}

statesUnchanged() { [ "$(snapshot)" = "$baseline" ]; }

# fieldsReadable: id, state and settle_us of every domain read; counts the bad.
fieldsReadable() {
	bad=0
	for d in $domains; do
		for f in id state settle_us; do
			readNumber "$domOid.$d.$f" >/dev/null || bad=$((bad + 1))
		done
	done
	badFields=$bad
	[ "$bad" -eq 0 ]
}

stateIs() { numEq "$(readNumber "$domOid.$1.state")" "$2"; }

# boardDomain BOARD: the domain --toggle switches when none is named.
#   Zero 2 W: id9, off at boot, switched on and off by the firmware [M].
#   Pi 4: id9, switched on and off by the firmware [M].
#   Pi 3 B: i2c0, which the firmware of the Pi 4 and Zero 2 W refuses [M];
#   no domain there is known to switch, so the run is expected to show the
#   refused outcome and change nothing.
boardDomain() {
	case "$1" in
	"Raspberry Pi Zero 2 W"|"Raspberry Pi 4 Model B") echo id9 ;;
	"Raspberry Pi 3 Model B") echo i2c0 ;;
	esac
}

# switchTo DOMAIN VALUE: write enable; the error text is kept in switchErr.
switchTo() {
	sysctl "$domOid.$1.enable=$2" >/dev/null 2>"$rpisocTmp/switch.err"
	st=$?
	switchErr=$(tr "\n" " " <"$rpisocTmp/switch.err" | sed "s/ *\$//")
	[ -z "$switchErr" ] || logInfo "sysctl: $switchErr"
	return "$st"
}

# refusedByFirmware: the last switch failed with EIO, which the driver
# answers when the firmware left the state alone.
refusedByFirmware() {
	case "$switchErr" in *"Input/output error"*) return 0 ;; esac
	return 1
}

# toggleDomain: switch to the opposite state and back; sets outcome.
toggleDomain() {
	if [ "$orig" = 1 ]; then flip=0; else flip=1; fi
	if switchTo "$toggleDom" "$flip"; then
		outcome=switched
		checkPass "$toggleDom switched to $flip"
		check "state reads $flip after the switch" stateIs "$toggleDom" "$flip"
		check "$toggleDom switched back to $orig" switchTo "$toggleDom" "$orig"
		check "state reads $orig after switching back" \
		    stateIs "$toggleDom" "$orig"
	elif refusedByFirmware && stateIs "$toggleDom" "$orig"; then
		outcome=refused
		rpisocPassExit=3
		checkPass "firmware refused $toggleDom=$flip (EIO), state stays $orig"
	else
		outcome=failed
		checkFail "$toggleDom switched to $flip"
		check "state reads $flip after the switch" stateIs "$toggleDom" "$flip"
	fi
}

needUint RPISOC_CYCLES "$cycles"
if [ "$toggle" -eq 1 ]; then
	if [ "$toggleDom" = sdcard ]; then
		logFail "sdcard is critical: the root file system lives there"
		addExtra "refused=1"
		rpisocFinished=1
		printResult
		exit 2
	fi
	if [ "${RPISOC_OWNER_PRESENT:-0}" != 1 ]; then
		logFail "--toggle switches hardware; set RPISOC_OWNER_PRESENT=1 if the owner is present"
		addExtra "refused=1"
		rpisocFinished=1
		printResult
		exit 2
	fi
fi
requireRoot

if [ "$toggle" -eq 1 ]; then
	if kenvSaved=$(kenv -q "$tunable" 2>/dev/null); then
		kenvHad=1
	fi
	onCleanup restoreKenv
	kenvTouched=1
	mustPass "kenv $tunable=1" kenv "$tunable=1"
fi

mustPass "rpipower loads" loadModule rpipower
domains=$(listDomains | tr "\n" " " | sed "s/ *$//")
mustPass "domains listed ($(printf '%s' "$domains" | wc -w | tr -d ' '))" \
    test -n "$domains"
logInfo "domains: $domains"
board=$(sysctl -n dev.rpipower.0.board 2>/dev/null)
logInfo "profile: $board"
baseline=$(snapshot)
logInfo "states: $baseline"
check "id, state, settle_us readable for every domain" fieldsReadable
logInfo "unreadable fields: $badFields"
if [ "$toggle" -eq 0 ]; then
	check "$tunable is 0 in the read-only run" \
	    numEq "$(readNumber "$tunable")" 0
	cycleModule rpipower "$cycles" "$cycleDelay" statesUnchanged
	check "$cycles unload/load cycles with states unchanged" \
	    test "$rpisocCycleFail" -eq 0
	check "rpipower unloads" unloadModule rpipower
else
	if [ -z "$toggleDom" ]; then
		toggleDom=$(boardDomain "$board")
		mustPass "toggle domain for this board (${toggleDom:-none})" \
		    test -n "$toggleDom"
	fi
	# shellcheck disable=SC2016 # the script is for the inner sh, $1 and $2 must not expand here
	mustPass "domain $toggleDom exists" sh -c \
	    'case " $1 " in *" $2 "*) exit 0 ;; esac; exit 1' sh "$domains" "$toggleDom"
	check "$tunable is 1" numEq "$(readNumber "$tunable")" 1
	orig=$(readNumber "$domOid.$toggleDom.state")
	mustPass "state of $toggleDom readable" test -n "$orig"
	toggleDomain
	check "rpipower unloads" unloadModule rpipower
	check "rpipower loads again" loadModule rpipower
	check "state of $toggleDom equals the one before ($orig)" \
	    stateIs "$toggleDom" "$orig"
	addExtra "domain=$toggleDom original=$orig outcome=$outcome"
fi
addExtra "domains=$(printf '%s' "$domains" | wc -w | tr -d ' ') cycles=$cycles"
toolFinish
