#!/bin/sh
# Phase 5, Pi 4 and Zero 2 W: rpipower, firmware power domains.
#
#   phase5-power.sh                    read only (default)
#   phase5-power.sh --toggle DOMAIN    switch one domain off and on
#
# Read-only run: loads rpipower, lists the domains from
# dev.rpipower.0.domain.<name>.id, checks hw.rpipower.allow_control is 0 and
# that id, state and settle_us of every domain read back, then does
# RPISOC_CYCLES (20) unload/load cycles; after every load all states must
# equal the ones seen first.  Pause: RPISOC_CYCLE_DELAY (1).
#
# --toggle DOMAIN: switches hardware, so it needs RPISOC_OWNER_PRESENT=1 and
# refuses "sdcard" (the root file system lives there; the driver answers
# EBUSY anyway).  It saves hw.rpipower.allow_control from the kernel
# environment, sets it to 1 (kenv) before kldload, writes enable=0 then
# enable=1 and checks the state readback after each, unloads (the module puts
# back what it switched), loads again and checks the state equals the one
# before the test.  At exit the kenv value is restored, or removed if there
# was none.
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
toggleDom=""
kenvSaved=""
kenvHad=0
kenvTouched=0
baseline=""
badFields=0

case "${1:-}" in
'') ;;
--toggle)
	toggleDom=${2:-}
	[ -n "$toggleDom" ] || toolDie 2 "usage: phase5-power.sh [--toggle DOMAIN]"
	;;
*) toolDie 2 "usage: phase5-power.sh [--toggle DOMAIN]" ;;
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

needUint RPISOC_CYCLES "$cycles"
if [ -n "$toggleDom" ]; then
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

if [ -n "$toggleDom" ]; then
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
baseline=$(snapshot)
logInfo "states: $baseline"
check "id, state, settle_us readable for every domain" fieldsReadable
logInfo "unreadable fields: $badFields"
if [ -z "$toggleDom" ]; then
	check "$tunable is 0 in the read-only run" \
	    numEq "$(readNumber "$tunable")" 0
	cycleModule rpipower "$cycles" "$cycleDelay" statesUnchanged
	check "$cycles unload/load cycles with states unchanged" \
	    test "$rpisocCycleFail" -eq 0
	check "rpipower unloads" unloadModule rpipower
else
	# shellcheck disable=SC2016 # the script is for the inner sh, $1 and $2 must not expand here
	mustPass "domain $toggleDom exists" sh -c \
	    'case " $1 " in *" $2 "*) exit 0 ;; esac; exit 1' sh "$domains" "$toggleDom"
	check "$tunable is 1" numEq "$(readNumber "$tunable")" 1
	orig=$(readNumber "$domOid.$toggleDom.state")
	mustPass "state of $toggleDom readable" test -n "$orig"
	check "$toggleDom switched off" sysctl "$domOid.$toggleDom.enable=0"
	check "state reads 0 after off" stateIs "$toggleDom" 0
	check "$toggleDom switched on" sysctl "$domOid.$toggleDom.enable=1"
	check "state reads 1 after on" stateIs "$toggleDom" 1
	check "rpipower unloads" unloadModule rpipower
	check "rpipower loads again" loadModule rpipower
	check "state of $toggleDom equals the one before ($orig)" \
	    stateIs "$toggleDom" "$orig"
	addExtra "domain=$toggleDom original=$orig"
fi
addExtra "domains=$(printf '%s' "$domains" | wc -w | tr -d ' ') cycles=$cycles"
toolFinish
