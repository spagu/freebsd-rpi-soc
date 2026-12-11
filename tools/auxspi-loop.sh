#!/bin/sh
# Pi 4, Zero 2 W and Pi 3 B: rpiauxspi SPI1 in loop-back (MOSI wired to MISO),
# issue #3.
#
#   auxspi-loop.sh [-n]
#
# The caller takes the board lock first (board-lock acquire <board> ...);
# this script does not.  Wire GPIO20 (MOSI) to GPIO19 (MISO) with nothing else
# on SPI1 and put GPIO18..21 on alt4 beforehand (the module never writes a
# pin function; this script does not either, and stops with exit 3 when a pin
# is not alt4).  Needs root.
#
# -n prints the commands and changes nothing (no root, no board needed).
#
# Steps:
#   1 pins    GPIO18, 19, 20, 21 read alt4
#   2 uart    state of the mini UART and Bluetooth side recorded (the
#             devinfo lines naming uart, bluetooth or ng_h4, and the
#             /dev nodes cuau* and ttyu*)
#   3 load    rpiauxspi, then spigen unless it is already there
#   4 device  the spigen node: RPISOC_SPIGEN, else the first /dev/spigen*
#   5 echo    1, 4, 5 and 64 bytes in modes 0 to 3 through spi(8); every
#             byte must come back as sent (16 results)
#   6 cycles  RPISOC_CYCLES (20) unload and load cycles, the uart state equal
#             after each, then one more echo
#   7 uart    state equal to the one before
#   8 unload  rpiauxspi (and spigen when this script loaded it) unloaded
# The mini UART and Bluetooth are only read, never configured or opened.
#
# spi(8) is run as: spi -f DEV -m MODE -s SPEED -C "hh hh ..." -v, and the
# bytes after "Input" in its answer are the echo [U]: the output format is
# not seen on a board yet, spiEcho is the one place to change.
#
# Environment: RPISOC_SPIGEN, RPISOC_SPI_SPEED (Hz, default 1000000),
# RPISOC_CYCLES, RPISOC_CYCLE_DELAY (1), RPISOC_MODDIR.
# Exit: 0 all passed; 1 a step failed; 2 usage; 3 a pin is not alt4 (nothing
# changed).

# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

cycles=${RPISOC_CYCLES:-20}
cycleDelay=${RPISOC_CYCLE_DELAY:-1}
speed=${RPISOC_SPI_SPEED:-1000000}
pins="18 19 20 21"
lengths="1 4 5 64"
dry=0
uartBefore=""
dev=""
echoFail=0

case "${1:-}" in
'') ;;
-n) dry=1 ;;
*)
	printf '%s\n' "usage: auxspi-loop.sh [-n]" >&2
	exit 2
	;;
esac

plan() {
	planLine "sysctl -n dev.gpio.0.pin.{18,19,20,21}.function   (all alt4)"
	planLine "devinfo; ls /dev   (uart and Bluetooth state, read only)"
	planLine "kldload rpiauxspi; kldload spigen   (unless loaded)"
	for m in 0 1 2 3; do
		for n in $lengths; do
			planLine "spi -f <spigen> -m $m -s $speed -C \"<$n bytes>\" -v"
		done
	done
	planLine "$cycles x (kldunload rpiauxspi; kldload rpiauxspi; compare uart state)"
	planLine "spi -f <spigen> -m 0 -s $speed -C \"<4 bytes>\" -v"
	planLine "kldunload rpiauxspi; kldunload spigen   (only the ones loaded here)"
	planEnd auxspi-loop
}

needUint RPISOC_CYCLES "$cycles"
needUint RPISOC_SPI_SPEED "$speed"
[ "$dry" -eq 0 ] || plan
toolInit auxspi-loop
requireRoot

# uartState: what the mini UART and Bluetooth side looks like, read only.
uartState() {
	devinfo 2>/dev/null | grep -i -e uart -e bluetooth -e ng_h4
	for f in /dev/cuau* /dev/ttyu*; do
		[ ! -e "$f" ] || printf '%s\n' "$f"
	done
	return 0
}

uartSame() { [ "$(uartState)" = "$uartBefore" ]; }

# firstSpigen: the first /dev/spigen* node, nothing when there is none.
firstSpigen() {
	for f in /dev/spigen*; do
		[ ! -e "$f" ] || { printf '%s\n' "$f"; return 0; }
	done
}

# pinsAlt4: GPIO18 to 21 read alt4; the first other one is named.
pinsAlt4() {
	for p in $pins; do
		f=$(sysctl -n "dev.gpio.0.pin.$p.function" 2>/dev/null)
		if [ "$f" != alt4 ]; then
			logWarn "GPIO$p reads '$f', set it before the run: sysctl dev.gpio.0.pin.$p.function=alt4"
			return 1
		fi
	done
}

# pattern N: N bytes in hex, "a5 dc 13 ...", never all equal for N > 1.
pattern() {
	awk -v n="$1" 'BEGIN {
		for (i = 0; i < n; i++)
			printf "%s%02x", (i ? " " : ""), (165 + i * 37) % 256
		printf "\n"
	}'
}

# spiEcho MODE HEX: the bytes spi(8) read back, in lower case, space-separated.
spiEcho() {
	spi -f "$dev" -m "$1" -s "$speed" -C "$2" -v 2>&1 |
	    awk 'tolower($0) ~ /input/ {
		sub(/^[^:]*:/, "")
		out = out " " $0
	    } END {
		n = split(tolower(out), w, /[ \t]+/)
		s = ""
		for (i = 1; i <= n; i++) {
			sub(/^0x/, "", w[i])
			if (w[i] ~ /^[0-9a-f][0-9a-f]$/)
				s = s (s == "" ? "" : " ") w[i]
		}
		print s
	    }'
}

# echoOne MODE N: one transfer, compared; the result line names mode and length.
echoOne() {
	sent=$(pattern "$2")
	got=$(spiEcho "$1" "$sent")
	if [ "$got" = "$sent" ]; then
		stepDone "echo-m$1-n$2" 0 "mode=$1 bytes=$2"
	else
		echoFail=$((echoFail + 1))
		stepDone "echo-m$1-n$2" 1 "mode=$1 bytes=$2 sent='$sent' got='$got'"
	fi
}

if ! pinsAlt4; then
	stepDone pins 0 "refused: a pin is not alt4, nothing changed"
	addExtra "outcome=refused"
	rpisocPassExit=3
	toolFinish
fi
stepDone pins 0 "GPIO $pins read alt4"

uartBefore=$(uartState)
stepDone uart 0 "state recorded ($(printf '%s\n' "$uartBefore" | wc -l | tr -d ' ') lines)"

loaded=""
loadModule rpiauxspi
stepMust load $? "rpiauxspi loaded"
if ! moduleLoaded spigen; then
	loadModule spigen
	stepMust loadSpigen $? "spigen loaded"
	loaded=spigen
fi

dev=${RPISOC_SPIGEN:-$(firstSpigen)}
if [ -n "$dev" ] && [ -e "$dev" ]; then
	stepDone device 0 "device $dev"
else
	logWarn "no spigen node: the SPI1 child needs a device tree node (compatible freebsd,spigen) [U]"
	stepMust device 1 "no spigen device (set RPISOC_SPIGEN)"
fi

for m in 0 1 2 3; do
	for n in $lengths; do
		echoOne "$m" "$n"
	done
done

cycleModule rpiauxspi "$cycles" "$cycleDelay" uartSame
stepDone cycles $rpisocCycleFail "$cycles unload/load cycles, uart state equal after each"
dev=${RPISOC_SPIGEN:-$(firstSpigen)}
echoOne 0 4

uartSame
stepDone uartAfter $? "mini UART and Bluetooth state equal to the one before"

unloadModule rpiauxspi
stepDone unload $? "rpiauxspi unloaded"
addExtra "cycles=$cycles speed=$speed echoFail=$echoFail${loaded:+ loadedHere=$loaded}"
toolFinish
