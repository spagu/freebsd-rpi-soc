#!/bin/sh
# Pi 4, Zero 2 W and Pi 3 B: rpiauxspi SPI1 in loop-back (MOSI wired to MISO),
# issue #3.
#
#   auxspi-loop.sh [-n] [-w] [-a]
#
# The caller takes the board lock first (board-lock acquire <board> ...);
# this script does not.  Put GPIO18..21 on alt4 beforehand, with the overlay
# overlays/rpi-spi1-spigen.dts (the module never writes a pin function; this
# script stops with exit 3 when a pin is not alt4).  Needs root.
#
# -n prints the commands and changes nothing (no root, no board needed).
# Without -w wire GPIO20 (MOSI) to GPIO19 (MISO) with nothing else on SPI1:
# the full echo test.  With -w no wire is needed, see below.  -a adds the
# activity check, also without a wire.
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
# -w (no wire) replaces step 5 by two rounds, MISO (GPIO19) pulled up and
# pulled down by the SoC's internal pull.  The pull is set while the pin is
# an input (gpioctl -c 19 IN PU|PD; the pull registers do not depend on the
# pin function [R: sys/arm/broadcom/bcm2835/bcm2835_gpio.c], so it survives
# the change back to alt4, which only rewrites the function select), the
# level is read through gpioctl before and after the change, and then the
# same 16 transfers must return only 0xff (pull-up) or only 0x00
# (pull-down).  What that proves: the block is enabled and clocked, every
# transfer of 1 to 64 bytes in all four modes finishes without a timeout and
# returns exactly as many bytes as were sent (FIFO loads of four, receive
# level, chip select release), GPIO19 on alt4 reaches the block's input,
# and, in the pull-up round, the received byte is read from the right bits
# (a misaligned read gives 0x00).  What it does not prove: that SCLK, MOSI
# and chip select toggle, the bit order, the clock edge of each mode, the
# clock rate.  -a covers the activity part, the wired test the rest.
# GPIO19 ends with no pull, on alt4 (a reboot restores the firmware's pull).
#
# -a samples GPIO21 (SCLK), GPIO20 (MOSI) and GPIO18 (chip select 0) in
# place with gpiocount -s while mode 0 transfers of 64 bytes run back to
# back at RPISOC_SPI_SLOW (50000 Hz); each pin must show edges.  The
# sampling rate through gpioc is far above that clock only on a fast
# core [U], so a pin that shows none is a warning-level suspect, and the
# step says how many edges it saw.  Needs tools/gpiocount (make gpiocount).
#
# spi(8) is run as: spi -f DEV -m MODE -s SPEED -C "hh hh ..." -v, and the
# bytes after "Input" in its answer are the echo [U]: the output format is
# not seen on a board yet, spiEcho is the one place to change.
#
# Environment: RPISOC_SPIGEN, RPISOC_SPI_SPEED (Hz, default 1000000),
# RPISOC_SPI_SLOW (Hz, -a, default 50000), RPISOC_CYCLES,
# RPISOC_CYCLE_DELAY (1), RPISOC_PULL_DELAY (1, seconds after a pull change),
# RPISOC_MODDIR, RPISOC_GPIOCOUNT.
# Exit: 0 all passed; 1 a step failed; 2 usage; 3 a pin is not alt4 (nothing
# changed).

# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

cycles=${RPISOC_CYCLES:-20}
cycleDelay=${RPISOC_CYCLE_DELAY:-1}
speed=${RPISOC_SPI_SPEED:-1000000}
slowSpeed=${RPISOC_SPI_SLOW:-50000}
pullDelay=${RPISOC_PULL_DELAY:-1}
pins="18 19 20 21"
misoPin=19
lengths="1 4 5 64"
dry=0
noWire=0
activity=0
misoTouched=0
uartBefore=""
dev=""
echoFail=0

for opt in "$@"; do
	case "$opt" in
	-n) dry=1 ;;
	-w) noWire=1 ;;
	-a) activity=1 ;;
	*)
		printf '%s\n' "usage: auxspi-loop.sh [-n] [-w] [-a]" >&2
		exit 2
		;;
	esac
done

planSpiLines() {
	for m in 0 1 2 3; do
		for n in $lengths; do
			planLine "spi -f <spigen> -m $m -s $speed -C \"<$n bytes>\" -v"
		done
	done
}

plan() {
	planLine "sysctl -n dev.gpio.0.pin.{18,19,20,21}.function   (all alt4)"
	planLine "devinfo; ls /dev   (uart and Bluetooth state, read only)"
	planLine "kldload rpiauxspi; kldload spigen   (unless loaded)"
	if [ "$noWire" -eq 1 ]; then
		for pull in PU PD; do
			planLine "gpioctl -c $misoPin IN $pull; gpioctl $misoPin; sysctl dev.gpio.0.pin.$misoPin.function=alt4; gpioctl $misoPin   (no wire)"
			planSpiLines
		done
	else
		planSpiLines
	fi
	[ "$activity" -eq 0 ] ||
		planLine "gpiocount -s -e both 21, 20, 18 while spi -m 0 -s $slowSpeed runs 64 bytes in a loop"
	planLine "$cycles x (kldunload rpiauxspi; kldload rpiauxspi; compare uart state)"
	planLine "spi -f <spigen> -m 0 -s $speed -C \"<4 bytes>\" -v"
	[ "$noWire" -eq 0 ] ||
		planLine "gpioctl -c $misoPin IN; sysctl dev.gpio.0.pin.$misoPin.function=alt4   (pull off, alt4 again)"
	planLine "kldunload rpiauxspi; kldunload spigen   (only the ones loaded here)"
	planEnd auxspi-loop
}

needUint RPISOC_CYCLES "$cycles"
needUint RPISOC_SPI_SPEED "$speed"
needUint RPISOC_SPI_SLOW "$slowSpeed"
needUint RPISOC_PULL_DELAY "$pullDelay"
[ "$dry" -eq 0 ] || plan
toolInit auxspi-loop
requireRoot
[ "$activity" -eq 0 ] || jumperFindTool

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

# repeatByte HEX N: N copies of the byte HEX, space-separated.
repeatByte() {
	awk -v b="$1" -v n="$2" 'BEGIN {
		for (i = 0; i < n; i++)
			printf "%s%s", (i ? " " : ""), b
		printf "\n"
	}'
}

# echoOne MODE N [FILL [TAG]]: one transfer, compared; the result line names
# mode and length.  Without FILL the bytes sent must come back, with FILL
# (ff or 00) every byte must be that one.
echoOne() {
	sent=$(pattern "$2")
	want=$sent
	[ -z "${3:-}" ] || want=$(repeatByte "$3" "$2")
	got=$(spiEcho "$1" "$sent")
	if [ "$got" = "$want" ]; then
		stepDone "${4:-echo}-m$1-n$2" 0 "mode=$1 bytes=$2"
	else
		echoFail=$((echoFail + 1))
		stepDone "${4:-echo}-m$1-n$2" 1 "mode=$1 bytes=$2 want='$want' got='$got'"
	fi
}

# allModes [FILL [TAG]]: the 16 transfers of modes 0 to 3 and every length.
allModes() {
	for m in 0 1 2 3; do
		for n in $lengths; do
			echoOne "$m" "$n" "${1:-}" "${2:-}"
		done
	done
}

# pinLevel PIN: the level gpioctl reads, 0 or 1 (GPLEV, whatever the function).
pinLevel() { gpioctl "$1" 2>/dev/null | tr -d ' \t\r\n'; }

# misoAlt4: GPIO19 back on alt4 through the gpio driver's sysctl.
misoAlt4() { sysctl "dev.gpio.0.pin.$misoPin.function=alt4" >/dev/null 2>&1; }

# misoRestore: no pull on GPIO19, alt4 again; safe to call twice.
misoRestore() {
	[ "$misoTouched" -eq 1 ] || return 0
	misoTouched=0
	gpioctl -c "$misoPin" IN >/dev/null 2>&1
	misoAlt4
}

# misoPull up|down: the pull is set while GPIO19 is an input, the level read,
# the pin put on alt4 again and the level read once more; both must be the
# one the pull gives.  The step is named pull-up or pull-down.
misoPull() {
	if [ "$1" = up ]; then
		flag=PU
		level=1
	else
		flag=PD
		level=0
	fi
	misoTouched=1
	if ! gpioctl -c "$misoPin" IN "$flag" >/dev/null 2>&1; then
		stepDone "pull-$1" 1 "gpioctl -c $misoPin IN $flag failed"
		return 1
	fi
	sleep "$pullDelay"
	asInput=$(pinLevel "$misoPin")
	misoAlt4
	sleep "$pullDelay"
	asAlt4=$(pinLevel "$misoPin")
	func=$(sysctl -n "dev.gpio.0.pin.$misoPin.function" 2>/dev/null)
	if [ "$asInput" = "$level" ] && [ "$asAlt4" = "$level" ] && [ "$func" = alt4 ]; then
		stepDone "pull-$1" 0 "GPIO$misoPin reads $level as input and on $func"
	else
		stepDone "pull-$1" 1 "GPIO$misoPin reads '$asInput' as input and '$asAlt4' on '$func', want $level and alt4"
		return 1
	fi
}

# spiLoop: back-to-back 64-byte transfers at the slow speed until killed.
spiLoop() {
	sent=$(pattern 64)
	while :; do
		spi -f "$dev" -m 0 -s "$slowSpeed" -C "$sent" >/dev/null 2>&1 || sleep 1
	done
}

# activityOne NAME PIN: gpiocount -s on PIN while spiLoop runs; edges needed.
activityOne() {
	spiLoop &
	loopPid=$!
	jumperUseSample "$2"
	jumperMeasure both "$slowSpeed"
	kill "$loopPid" 2>/dev/null
	wait "$loopPid" 2>/dev/null
	edges=$(jumperField events)
	if isNumber "$edges" && numGt "$edges" 0; then
		stepDone "activity-$1" 0 "GPIO$2 events=$edges at $slowSpeed Hz$(jumperQuality)"
	else
		stepDone "activity-$1" 1 "GPIO$2 events='$edges' at $slowSpeed Hz, gpiocount rc=$jumperRc $jumperReason"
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

if [ "$noWire" -eq 1 ]; then
	onCleanup misoRestore
	misoPull up
	allModes ff pullUp
	misoPull down
	allModes 00 pullDown
else
	allModes
fi

if [ "$activity" -eq 1 ]; then
	activityOne sclk 21
	activityOne mosi 20
	activityOne cs0 18
fi

cycleModule rpiauxspi "$cycles" "$cycleDelay" uartSame
stepDone cycles $rpisocCycleFail "$cycles unload/load cycles, uart state equal after each"
dev=${RPISOC_SPIGEN:-$(firstSpigen)}
if [ "$noWire" -eq 1 ]; then
	echoOne 0 4 00 pullDown
else
	echoOne 0 4
fi
if [ "$noWire" -eq 1 ]; then
	misoRestore
	stepDone misoRestore 0 "GPIO$misoPin: no pull, $(sysctl -n "dev.gpio.0.pin.$misoPin.function" 2>/dev/null)"
fi

uartSame
stepDone uartAfter $? "mini UART and Bluetooth state equal to the one before"

unloadModule rpiauxspi
stepDone unload $? "rpiauxspi unloaded"
addExtra "noWire=$noWire cycles=$cycles speed=$speed echoFail=$echoFail${loaded:+ loadedHere=$loaded}"
toolFinish
