#!/bin/sh
# Pi 4, Zero 2 W, Pi 3 B and Pi 2 B: rpiauxspi SPI1 in loop-back (MOSI wired to MISO),
# issue #3.
#
#   auxspi-loop.sh [-n] [-w | -s] [-a] [-c]
#
# The caller takes the board lock first (board-lock acquire <board> ...);
# this script does not.  Put GPIO18..21 on alt4 beforehand, with the overlay
# overlays/rpi-spi1-spigen.dts (the module never writes a pin function; this
# script stops with exit 3 when a pin is not alt4; with -c use
# overlays/rpi-spi1-spigen3.dts and GPIO16 to 21).  Needs root.
#
# -n prints the commands and changes nothing (no root, no board needed).
# Without -w or -s wire GPIO20 (MOSI) to GPIO19 (MISO) with nothing else on
# SPI1: the full echo test.  With -w or -s no wire is needed, see below.  -a
# adds the activity check, also without a wire.
#
# Steps:
#   1 pins    GPIO18, 19, 20, 21 read alt4
#   2 uart    state of the mini UART and Bluetooth side recorded (the
#             devinfo lines naming uart, bluetooth or ng_h4, and the
#             /dev nodes cuau* and ttyu*)
#   3 load    rpiauxspi, then spigen unless it is already there
#   4 device  the spigen node: RPISOC_SPIGEN, else the first one on an
#             auxiliary controller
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
# -s (soft wire) replaces the jumper by tools/softwire/softwire.ko (make
# softwire): around each transfer it starts a mirror that copies the level of
# GPIO20 (MOSI) to the pull of GPIO19 (MISO), which keeps its function alt4,
# so the block sees its own MOSI on MISO.  The 16 echo transfers (1, 4, 5 and
# 64 bytes, modes 0 to 3) run at the slowest clock the board's
# divider reaches (RPISOC_SPI_SLOW; a half bit of 10 us must be longer than the pull's latency of a few
# microseconds), and every byte must come back as sent: that proves the bit
# order and the clock edges of each mode, which -w cannot.  The mirror
# runs on a second CPU for at most RPISOC_MIRROR_MS (2000) milliseconds per
# transfer and is stopped after it; the step lines of the run add the number
# of edges followed and the slowest loop pass.  A pass longer than half a bit
# can miss an edge, which garbles a bit the block sent and received correctly
# (seen on the Pi 2 B, in modes 0 and 2 [M]: there MISO has half a bit to
# settle, in 1 and 3 a whole one).  Wrong bytes are therefore sent again, at most five times, when and
# only when that transfer had such a pass; mirrorRetries counts the repeats.  The pull of GPIO19 is put
# back when softwire is unloaded.  -s and -w exclude each other.
#
# -a samples GPIO21 (SCLK), GPIO20 (MOSI) and GPIO18 (chip select 0) in
# place with gpiocount -s while mode 0 transfers of 64 bytes run back to
# back at the first of RPISOC_SPI_SLOW (31000, then 50000 Hz) the board's
# divider reaches; each pin must show edges.  The
# sampling rate through gpioc is about ten times that clock on a Zero 2 W
# [M]; the step says how many edges it saw.  Needs tools/gpiocount (make gpiocount).
#
# -c (chip selects) needs the overlay with three spigen children
# (rpi-spi1-spigen3: spigen<bus>.0, .1 and .2, GPIO16 to 21 on alt4; the
# first device is RPISOC_SPIGEN or the first found, the others are the same
# name with .1 and .2).  For each chip select N it runs 64-byte mode 0
# transfers on the device of N at the first of RPISOC_SPI_SLOW and samples
# the three chip select pins in turn with gpiocount -s: the pin of N (GPIO18,
# 17, 16 for 0, 1, 2) must show edges and the other two none.  Then, with -s
# (or a wire; not with -w), the transfers of N in modes 0 to 3 (5 bytes) must come back as
# sent, which proves the pattern in the control word does not break data
# for 1 and 2.  Together with -s and -a the run is the earlier one plus these.
#
# spi(8) reads the bytes to send as hex from standard input and prints the
# ones received as hex: spi -A -d rw -f DEV -m MODE -s SPEED -c COUNT.  (With
# -C it drops what comes back.)
#
# Environment: RPISOC_SPIGEN, RPISOC_DEV_DIR (/dev), RPISOC_SPI_SPEED (Hz,
# default 1000000), RPISOC_SPI_SLOW (Hz, -a and -s, default "31000 50000"),
# RPISOC_MIRROR_MS (-s), RPISOC_CYCLES,
# RPISOC_CYCLE_DELAY (1), RPISOC_PULL_DELAY (1, seconds after a pull change),
# RPISOC_MODDIR, RPISOC_GPIOCOUNT.
# Exit: 0 all passed; 1 a step failed; 2 usage; 3 a pin is not alt4 (nothing
# changed).

# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

cycles=${RPISOC_CYCLES:-20}
cycleDelay=${RPISOC_CYCLE_DELAY:-1}
speed=${RPISOC_SPI_SPEED:-1000000}
slowSpeeds=${RPISOC_SPI_SLOW:-31000 50000}
pullDelay=${RPISOC_PULL_DELAY:-1}
devDir=${RPISOC_DEV_DIR:-/dev}
mirrorMs=${RPISOC_MIRROR_MS:-2000}
pins="18 19 20 21"
csPins="18 17 16"
misoPin=19
mosiPin=20
echoSpeed=$speed
lengths="1 4 5 64"
dry=0
noWire=0
softWire=0
activity=0
csCheck=0
misoTouched=0
uartBefore=""
dev=""
echoFail=0
mirrorStats=""
mirrorChanges=0
mirrorWorst=0
mirrorRetries=0
mirrorTries=5

for opt in "$@"; do
	case "$opt" in
	-n) dry=1 ;;
	-w) noWire=1 ;;
	-s) softWire=1 ;;
	-a) activity=1 ;;
	-c) csCheck=1 ;;
	*)
		printf '%s\n' "usage: auxspi-loop.sh [-n] [-w | -s] [-a] [-c]" >&2
		exit 2
		;;
	esac
done
if [ "$noWire" -eq 1 ] && [ "$softWire" -eq 1 ]; then
	printf '%s\n' "usage: auxspi-loop.sh [-n] [-w | -s] [-a] [-c]   (-w and -s exclude each other)" >&2
	exit 2
fi
[ "$softWire" -eq 0 ] || echoSpeed=${slowSpeeds%% *}
[ "$csCheck" -eq 0 ] || pins="16 17 18 19 20 21"

planSpiLines() {
	for m in 0 1 2 3; do
		for n in $lengths; do
			planLine "echo \"<$n bytes>\" | spi -A -d rw -f <spigen> -m $m -s $echoSpeed -c $n"
		done
	done
}

plan() {
	planLine "sysctl -n dev.gpio.0.pin.{$(printf '%s' "$pins" | tr ' ' ',')}.function   (all alt4)"
	planLine "devinfo; ls /dev   (uart and Bluetooth state, read only)"
	planLine "kldload rpiauxspi; kldload spigen   (unless loaded)"
	if [ "$softWire" -eq 1 ]; then
		planLine "kldload tools/softwire/softwire.ko   (make softwire)"
		planLine "per transfer: sysctl hw.softwire.mirror=\"$mosiPin $misoPin $mirrorMs\"; spi ...; sysctl hw.softwire.mirror=stop; sysctl -n hw.softwire.mirror"
		planSpiLines
	elif [ "$noWire" -eq 1 ]; then
		for pull in PU PD; do
			planLine "gpioctl -c $misoPin IN $pull; gpioctl $misoPin; sysctl dev.gpio.0.pin.$misoPin.function=alt4; gpioctl $misoPin   (no wire)"
			planSpiLines
		done
	else
		planSpiLines
	fi
	[ "$activity" -eq 0 ] ||
		planLine "gpiocount -s -e both 21, 20, 18 while spi -m 0 -s <$slowSpeeds> runs 64 bytes in a loop"
	[ "$csCheck" -eq 0 ] || {
		planLine "per chip select N of 0 1 2: spi -m 0 -s <$slowSpeeds> on <spigen>.N in a loop; gpiocount -s -e both 18, 17, 16 (only the pin of N may show edges)"
		planLine "per chip select N, modes 0 to 3: echo \"<5 bytes>\" | spi -A -d rw -f <spigen>.N -m <0..3> -s <slow> -c 5   (back as sent)"
	}
	planLine "$cycles x (kldunload rpiauxspi; kldload rpiauxspi; compare uart state)"
	planLine "echo \"<4 bytes>\" | spi -A -d rw -f <spigen> -m 0 -s $echoSpeed -c 4"
	[ "$softWire" -eq 0 ] ||
		planLine "kldunload softwire   (the pull of GPIO$misoPin is put back)"
	[ "$noWire" -eq 0 ] ||
		planLine "gpioctl -c $misoPin IN; sysctl dev.gpio.0.pin.$misoPin.function=alt4   (pull off, alt4 again)"
	planLine "kldunload rpiauxspi; kldunload spigen   (only the ones loaded here)"
	planEnd auxspi-loop
}

needUint RPISOC_CYCLES "$cycles"
needUint RPISOC_SPI_SPEED "$speed"
for r in $slowSpeeds; do needUint RPISOC_SPI_SLOW "$r"; done
needUint RPISOC_PULL_DELAY "$pullDelay"
needUint RPISOC_MIRROR_MS "$mirrorMs"
[ "$dry" -eq 0 ] || plan
toolInit auxspi-loop
requireRoot
[ "$activity$csCheck" = 00 ] || jumperFindTool

# uartState: what the mini UART and Bluetooth side looks like, read only.
uartState() {
	devinfo 2>/dev/null | grep -i -e uart -e bluetooth -e ng_h4
	for f in /dev/cuau* /dev/ttyu*; do
		[ ! -e "$f" ] || printf '%s\n' "$f"
	done
	return 0
}

uartSame() { [ "$(uartState)" = "$uartBefore" ]; }

# auxSpibus: the units of the spibuses whose controller is an auxiliary SPI
# (a board with SPI0 enabled has a spibus of that one too).
auxSpibus() {
	for u in 0 1 2 3 4 5 6 7; do
		spi=$(sysctl -n "dev.spibus.$u.%parent" 2>/dev/null) || continue
		case "$(sysctl -n "dev.spi.${spi#spi}.%desc" 2>/dev/null)" in
		*auxiliary*) printf '%s\n' "$u" ;;
		esac
	done
}

# firstSpigen: the first spigen node (spigen<spibus>.<cs>) on an auxiliary
# controller, nothing when there is none.
firstSpigen() {
	for u in $(auxSpibus); do
		for f in "$devDir/spigen$u".*; do
			[ ! -e "$f" ] || { printf '%s\n' "$f"; return 0; }
		done
	done
}

# spigenThere: spigen is loaded, or part of the kernel as in the armv7 GENERIC.
spigenThere() {
	moduleLoaded spigen || kldstat -q -m spibus/spigen >/dev/null 2>&1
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

# spiEcho MODE N HEX: the N bytes spi(8) read back, in lower case,
# space-separated; nothing when it fails.
spiEcho() {
	printf '%s\n' "$3" |
	    spi -A -d rw -f "$dev" -m "$1" -s "$echoSpeed" -c "$2" 2>/dev/null |
	    tr 'A-F\n' 'a-f ' | awk '{ $1 = $1; print }'
}

# repeatByte HEX N: N copies of the byte HEX, space-separated.
repeatByte() {
	awk -v b="$1" -v n="$2" 'BEGIN {
		for (i = 0; i < n; i++)
			printf "%s%s", (i ? " " : ""), b
		printf "\n"
	}'
}

# echoTry MODE N [FILL]: one transfer, 0 when the bytes are the wanted ones.
# Without FILL the bytes sent must come back, with FILL (ff or 00) every byte
# must be that one.
echoTry() {
	sent=$(hexPattern "$2")
	want=$sent
	[ -z "${3:-}" ] || want=$(repeatByte "$3" "$2")
	got=$(spiEcho "$1" "$2" "$sent")
	[ "$got" = "$want" ]
}

# echoJudge MODE N [TAG [NOTE]]: the result line of the last echoTry, with
# mode and length.
echoJudge() {
	if [ "$got" = "$want" ]; then
		stepDone "${3:-echo}-m$1-n$2" 0 "mode=$1 bytes=$2${4:-}"
	else
		echoFail=$((echoFail + 1))
		stepDone "${3:-echo}-m$1-n$2" 1 "mode=$1 bytes=$2 want='$want' got='$got'${4:-}"
	fi
}

# echoOne MODE N [FILL [TAG]]: one transfer, compared.
echoOne() {
	echoTry "$1" "$2" "${3:-}"
	echoJudge "$1" "$2" "${4:-}"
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

# pickSlow: the first of slowSpeeds a transfer succeeds at.
pickSlow() {
	for slowSpeed in $slowSpeeds; do
		echo 00 | spi -A -d w -f "$dev" -m 0 -s "$slowSpeed" -c 1 \
		    >/dev/null 2>&1 && return 0
	done
}

# mirrorStop: end the mirror (safe when none runs) and keep its report.
mirrorStop() {
	sysctl hw.softwire.mirror=stop >/dev/null 2>&1
	mirrorStats=$(sysctl -n hw.softwire.mirror 2>/dev/null)
	return 0
}

# mirrorField KEY: a value of the mirror's report, empty when absent.
mirrorField() {
	printf '%s\n' "$mirrorStats" | awk -v k="$1" '{
		for (i = 1; i <= NF; i++)
			if (index($i, k "=") == 1) { print substr($i, length(k) + 2); exit }
	}'
}

# softOne MODE N: one echo transfer with the mirror running around it; the
# edges followed and the slowest pass are summed for the RESULT line.
softOne() {
	softTry=0
	while :; do
		softTry=$((softTry + 1))
		if ! sysctl "hw.softwire.mirror=$mosiPin $misoPin $mirrorMs" >/dev/null 2>&1; then
			echoFail=$((echoFail + 1))
			stepDone "echo-m$1-n$2" 1 "mode=$1 bytes=$2 hw.softwire.mirror refused the start"
			return 1
		fi
		softOk=0
		echoTry "$1" "$2" || softOk=1
		mirrorStop
		softChanges=$(mirrorField changes)
		softWorst=$(mirrorField worstNs)
		if [ "$(mirrorField state)" != "done" ] || ! isNumber "$softChanges" || ! isNumber "$softWorst"; then
			echoJudge "$1" "$2" "${3:-}"
			stepDone "mirror-m$1-n$2" 1 "mirror report unusable: '$mirrorStats'"
			return 1
		fi
		mirrorChanges=$((mirrorChanges + softChanges))
		! numGt "$softWorst" "$mirrorWorst" || mirrorWorst=$softWorst
		if [ "$softOk" -eq 0 ] || [ "$softTry" -ge "$mirrorTries" ] ||
		    ! numGt "$softWorst" $((500000000 / echoSpeed)); then
			break
		fi
		mirrorRetries=$((mirrorRetries + 1))
	done
	softNote=""
	[ "$softTry" -eq 1 ] || softNote=" tries=$softTry (mirror late)"
	echoJudge "$1" "$2" "${3:-}" "$softNote"
}

# softAll: the 16 transfers of modes 0 to 3 and every length through the mirror.
softAll() {
	for m in 0 1 2 3; do
		for n in $lengths; do
			softOne "$m" "$n"
		done
	done
}

# spiLoop: back-to-back 64-byte transfers at the slow speed until killed.
spiLoop() {
	sent=$(hexPattern 64)
	while :; do
		printf '%s\n' "$sent" | spi -A -d w -f "$dev" -m 0 \
		    -s "$slowSpeed" -c 64 >/dev/null 2>&1 || sleep 1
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

# csDevice N: the spigen node of chip select N, next to the first one.
csDevice() { printf '%s\n' "${dev%.*}.$1"; }

# csWatch N: back-to-back transfers on the device of chip select N while each
# chip select pin is sampled in turn; the pin of N needs edges, the others
# none.  One step, csN-edges, lists the events of all three pins.
csWatch() {
	csSel=$1
	csBase=$dev
	dev=$(csDevice "$csSel")
	if [ ! -e "$dev" ]; then
		stepDone "cs$csSel-edges" 1 "no device $dev: use the overlay with three spigen children"
		dev=$csBase
		return 1
	fi
	spiLoop &
	loopPid=$!
	csBad=""
	csInfo=""
	csIdx=0
	for csPin in $csPins; do
		jumperUseSample "$csPin"
		jumperMeasure both "$slowSpeed"
		csEdges=$(jumperField events)
		csInfo="$csInfo GPIO$csPin=$csEdges"
		if ! isNumber "$csEdges"; then
			csBad="$csBad GPIO$csPin unreadable;"
		elif [ "$csIdx" -eq "$csSel" ] && ! numGt "$csEdges" 0; then
			csBad="$csBad GPIO$csPin (own) has no edges;"
		elif [ "$csIdx" -ne "$csSel" ] && numGt "$csEdges" 0; then
			csBad="$csBad GPIO$csPin (not selected) has edges;"
		fi
		csIdx=$((csIdx + 1))
	done
	kill "$loopPid" 2>/dev/null
	wait "$loopPid" 2>/dev/null
	if [ -z "$csBad" ]; then
		stepDone "cs$csSel-edges" 0 "$dev events:$csInfo at $slowSpeed Hz"
	else
		stepDone "cs$csSel-edges" 1 "$dev events:$csInfo at $slowSpeed Hz;$csBad"
	fi
	csEcho
	dev=$csBase
}

# csEcho: five bytes in modes 0 to 3 on the device of the chip select under
# test, back as sent (through the mirror with -s, else through a wire).
csEcho() {
	[ "$noWire" -eq 0 ] || return 0
	for m in 0 1 2 3; do
		if [ "$softWire" -eq 1 ]; then
			softOne "$m" 5 "cs$csSel"
		else
			echoOne "$m" 5 "" "cs$csSel"
		fi
	done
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
if ! spigenThere; then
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

[ "$softWire$activity$csCheck" = 000 ] || pickSlow
if [ "$softWire" -eq 1 ]; then
	loadModule softwire
	stepMust loadSoftwire $? "softwire loaded (the mirror runs GPIO$mosiPin to GPIO$misoPin)"
	onCleanup mirrorStop
	echoSpeed=$slowSpeed
	softAll
elif [ "$noWire" -eq 1 ]; then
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

if [ "$csCheck" -eq 1 ]; then
	csWatch 0
	csWatch 1
	csWatch 2
fi

cycleModule rpiauxspi "$cycles" "$cycleDelay" uartSame
stepDone cycles $rpisocCycleFail "$cycles unload/load cycles, uart state equal after each"
dev=${RPISOC_SPIGEN:-$(firstSpigen)}
if [ "$softWire" -eq 1 ]; then
	softOne 0 4
elif [ "$noWire" -eq 1 ]; then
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
if [ "$softWire" -eq 1 ]; then
	unloadModule softwire
	stepDone unloadSoftwire $? "softwire unloaded, the pull of GPIO$misoPin is back as it was"
	addExtra "softWire=1 mirrorChanges=$mirrorChanges mirrorWorstNs=$mirrorWorst mirrorRetries=$mirrorRetries slowHz=$slowSpeed"
fi
addExtra "noWire=$noWire cycles=$cycles speed=$speed echoFail=$echoFail${loaded:+ loadedHere=$loaded}"
toolFinish
