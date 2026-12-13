#!/bin/sh
# Pi 5: switch WL_ON through rpigio and bring Wi-Fi back, issue #1.
#
#   wlon-cycle.sh [-n]
#
# The Wi-Fi chip is the board's only way in, so everything runs detached on
# the board.  The caller takes the board lock first (board-lock acquire
# <board> ...); this script does not.  Needs root.  Started with no option it
# checks the board and the network, starts two background jobs of itself and
# returns at once:
#
#   -m  dead-man: waits RPISOC_WLON_DEADMAN seconds (default 480) for the
#       file net-ok; at the deadline it restarts the board unless the default
#       gateway answers a ping.  It does not depend on the run: the run only
#       writes net-ok after the gateway answered.
#   -r  run: loads rpigio with hw.rpigio.write=1 (in check mode the tunable
#       cannot be changed, so a loaded rpigio is refused), finds the gpioc
#       unit whose pin 28 is named WL_ON, takes the pin low, waits, takes it
#       high, then brings Wi-Fi back as the board's own procedure does:
#       stop wpa_supplicant and dhclient, destroy wlan0, unload cywfm, load
#       cywfm, create wlan0 with country RPISOC_WLON_COUNTRY (default GB),
#       service netif start wlan0.  The state of the pin, of rpigio and of
#       the network is logged before the first step and after each one, and
#       the log is synced to disk after each.  A second recovery is tried if
#       the gateway does not answer within RPISOC_WLON_WAIT seconds (default
#       90).  At the end rpigio is unloaded and the tunable removed.
#
# Files in RPISOC_WLON_DIR (default /root/wlon-cycle): run.log, deadman.log,
# net-ok.  Read run.log after the network is back, or after the restart.
#
# -n prints what would be done and changes nothing (no root, no board).
#
# Environment: RPISOC_WLON_RPIGIO (module, default rpigio),
# RPISOC_WLON_LOW (seconds the pin stays low, default 15), RPISOC_DEV_DIR
# (where the gpioc nodes are, default /dev).
# Exit (launcher): 0 started; 2 usage or not root; 3 refused with nothing
# changed (not a Pi 5, rpigio already loaded, network not up, a job of an
# earlier start still running).  Exit (run):
# 0 the network is back; 1 it is not, or a step failed; 3 refused.

set -u

dir=${RPISOC_WLON_DIR:-/root/wlon-cycle}
module=${RPISOC_WLON_RPIGIO:-rpigio}
lowSecs=${RPISOC_WLON_LOW:-15}
deadSecs=${RPISOC_WLON_DEADMAN:-480}
waitSecs=${RPISOC_WLON_WAIT:-90}
country=${RPISOC_WLON_COUNTRY:-GB}
devDir=${RPISOC_DEV_DIR:-/dev}
product="Raspberry Pi 5 Model B"
usage="usage: wlon-cycle.sh [-n]"
mode=launch
dry=0
gateway=""

while getopts nmrg: opt; do
	case "$opt" in
	n) dry=1 ;;
	m) mode=deadman ;;
	r) mode=run ;;
	g) gateway=$OPTARG ;;
	*)
		printf '%s\n' "$usage" >&2
		exit 2
		;;
	esac
done
shift $((OPTIND - 1))
if [ $# -ne 0 ]; then
	printf '%s\n' "$usage" >&2
	exit 2
fi
for v in "$lowSecs" "$deadSecs" "$waitSecs"; do
	case "$v" in
	'' | *[!0-9]* | 0)
		printf '%s\n' "wlon-cycle: seconds must be positive integers" >&2
		exit 2
		;;
	esac
done

say() { printf '%s %s\n' "$(date -u +%H:%M:%S)" "$*"; }

# gatewayUp: the default gateway answers one ping.
gatewayUp() { [ -n "$gateway" ] && ping -c 1 -t 2 "$gateway" >/dev/null 2>&1; }

# ---- dry run and launcher ---------------------------------------------------

plan() {
	say "plan: kenv smbios.system.product must be '$product'; rpigio not loaded; the default gateway answers a ping"
	say "plan: daemon -f dead-man (-m): restart after $deadSecs s unless net-ok exists or the gateway answers"
	say "plan: daemon -f run (-r): kenv hw.rpigio.write=1; kldload $module; find the gpioc unit with WL_ON on pin 28"
	say "plan: gpioctl -f <gpioc> 28 0; sleep $lowSecs; gpioctl -f <gpioc> 28 1; log pin, rpigio state and network after each"
	say "plan: service dhclient and wpa_supplicant stop wlan0; ifconfig wlan0 destroy; kldunload cywfm; kldload cywfm"
	say "plan: ifconfig wlan0 create wlandev cywfm0 country $country; service netif start wlan0; wait up to $waitSecs s for the gateway"
	say "plan: net-ok when it answers; kldunload $module; kenv -u hw.rpigio.write"
	say "plan: logs in $dir"
}

if [ "$dry" -eq 1 ]; then
	plan
	exit 0
fi
[ "$(id -u)" -eq 0 ] || {
	printf '%s\n' "wlon-cycle: must run as root" >&2
	exit 2
}

# ---- the dead-man -------------------------------------------------------------

deadman() {
	elapsed=0
	say "dead-man: restart after $deadSecs s unless net-ok appears"
	while [ "$elapsed" -lt "$deadSecs" ]; do
		if [ -f "$dir/net-ok" ]; then
			say "dead-man: net-ok found, cancelled"
			exit 0
		fi
		sleep 5
		elapsed=$((elapsed + 5))
	done
	if gatewayUp; then
		say "dead-man: gateway answers, no restart"
		exit 0
	fi
	say "dead-man: network still down after $deadSecs s, restarting the board"
	sync
	reboot
	exit 1
}

# ---- the run --------------------------------------------------------------------

gpiocDev=""
gpioUnit=""
step=0

# pinValue: the level of pin 28 as gpioctl prints it, "?" when unreadable.
pinValue() {
	v=$(gpioctl -f "$gpiocDev" 28 2>/dev/null) || v="?"
	printf '%s' "$v"
}

# record LABEL: the state of the pin, of rpigio and of the network, synced.
record() {
	step=$((step + 1))
	state="-"
	[ -z "$gpioUnit" ] || state=$(sysctl -n "dev.gpio.$gpioUnit.state" 2>/dev/null || echo "unreadable")
	if gatewayUp; then net=up; else net=down; fi
	link=$(ifconfig wlan0 2>/dev/null | sed -n 's/^[[:space:]]*status: //p')
	mods=$(kldstat | awk '$5 ~ /^(cywfm|rpigio)\.ko$/ { printf "%s ", $5 }')
	say "STATE $step $1: pin28=$([ -n "$gpiocDev" ] && pinValue || echo -) rpigio='$state' wlan0='${link:-none}' gateway=$net modules='$mods'"
	[ -z "$gpiocDev" ] || gpioctl -l -f "$gpiocDev" 2>/dev/null | sed -n '/pin 20:\|pin 28:\|pin 29:/p' | sed 's/^/    /'
	dmesg | tail -4 | sed 's/^/    dmesg: /'
	sync
}

# findGpioc: sets gpiocDev and gpioUnit for the controller that names pin 28 WL_ON.
findGpioc() {
	for d in "$devDir"/gpioc*; do
		[ -e "$d" ] || continue
		if gpioctl -l -f "$d" 2>/dev/null | grep -q 'pin 28:.*WL_ON'; then
			gpiocDev=$d
		fi
	done
	[ -n "$gpiocDev" ] || return 1
	for u in $(sysctl -aN 2>/dev/null | sed -n 's/^dev\.gpio\.\([0-9]*\)\.state$/\1/p'); do
		d=$(sysctl -n "dev.gpio.$u.%desc" 2>/dev/null)
		case "$d" in *"GIO bank 0"*) gpioUnit=$u ;; esac
	done
	[ -n "$gpioUnit" ]
}

# bringBack: wlan0 and cywfm again, as the board's own procedure does.
bringBack() {
	say "recovery: stop wpa_supplicant and dhclient, destroy wlan0, reload cywfm"
	service dhclient stop wlan0 >/dev/null 2>&1
	service wpa_supplicant stop wlan0 >/dev/null 2>&1
	ifconfig wlan0 destroy >/dev/null 2>&1
	sync
	kldunload cywfm 2>&1 | sed 's/^/    kldunload cywfm: /'
	sync
	kldload cywfm 2>&1 | sed 's/^/    kldload cywfm: /'
	sleep 3
	ifconfig wlan0 create wlandev cywfm0 country "$country" 2>&1 | sed 's/^/    ifconfig create: /'
	service netif start wlan0 >/dev/null 2>&1
	waited=0
	while [ "$waited" -lt "$waitSecs" ]; do
		gatewayUp && return 0
		sleep 3
		waited=$((waited + 3))
	done
	return 1
}

run() {
	mkdir -p "$dir"
	say "run: start on $(uname -r), rpigio module '$module'"
	if kldstat -q -m rpigio; then
		say "run: rpigio is loaded; hw.rpigio.write cannot change, nothing done"
		exit 3
	fi
	record before
	kenv hw.rpigio.write=1 >/dev/null
	if ! kldload "$module"; then
		say "run: kldload $module failed"
		kenv -u hw.rpigio.write >/dev/null
		exit 1
	fi
	if ! findGpioc; then
		say "run: no gpioc unit names pin 28 WL_ON; rpigio left loaded for the log"
		record no-gpioc
		kldunload rpigio
		kenv -u hw.rpigio.write >/dev/null
		exit 3
	fi
	say "run: rpigio is dev.gpio.$gpioUnit, $gpiocDev"
	record rpigio-loaded
	case "$(pinValue)" in
	1) ;;
	*)
		say "run: pin 28 does not read 1 before the change, nothing done"
		kldunload rpigio
		kenv -u hw.rpigio.write >/dev/null
		exit 3
		;;
	esac
	gpioctl -f "$gpiocDev" 28 0
	say "run: gpioctl 28 0 rc=$?"
	record low-0s
	sleep "$lowSecs"
	record low-after-wait
	gpioctl -f "$gpiocDev" 28 1
	say "run: gpioctl 28 1 rc=$?"
	sleep 3
	record high
	if bringBack; then
		recovered=1
	else
		say "run: gateway not back after $waitSecs s, second recovery"
		record first-recovery-failed
		bringBack && recovered=1 || recovered=0
	fi
	record after-recovery
	if [ "$recovered" -eq 1 ]; then
		: >"$dir/net-ok"
		say "run: network is back, net-ok written"
	fi
	sync
	kldunload rpigio 2>&1 | sed 's/^/    kldunload rpigio: /'
	kenv -u hw.rpigio.write >/dev/null
	gpiocDev=""
	gpioUnit=""
	record end
	[ "$recovered" -eq 1 ]
	exit $?
}

# ---- launcher ----------------------------------------------------------------------

case "$mode" in
deadman) deadman ;;
run) run ;;
esac

p=$(kenv smbios.system.product 2>/dev/null)
if [ "$p" != "$product" ]; then
	printf '%s\n' "wlon-cycle: only on the $product" >&2
	exit 3
fi
if kldstat -q -m rpigio; then
	printf '%s\n' "wlon-cycle: rpigio is loaded; unload it first" >&2
	exit 3
fi
gateway=$(route -n get default 2>/dev/null | sed -n 's/^ *gateway: //p')
if ! gatewayUp; then
	printf '%s\n' "wlon-cycle: the default gateway does not answer, nothing to restore" >&2
	exit 3
fi
mkdir -p "$dir" || exit 2
for job in run deadman; do
	if [ -f "$dir/$job.pid" ] && kill -0 "$(cat "$dir/$job.pid")" 2>/dev/null; then
		printf '%s\n' "wlon-cycle: a $job job of an earlier start is still running" >&2
		exit 3
	fi
done
rm -f "$dir/net-ok" "$dir/run.log" "$dir/deadman.log"
self=$(cd "$(dirname "$0")" && pwd)/$(basename "$0")
daemon -f -p "$dir/deadman.pid" -o "$dir/deadman.log" sh "$self" -m -g "$gateway" || exit 2
daemon -f -p "$dir/run.pid" -o "$dir/run.log" sh "$self" -r -g "$gateway" || exit 2
printf '%s\n' "wlon-cycle: started; follow $dir/run.log, the dead-man restarts after $deadSecs s"
exit 0
