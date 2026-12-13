#!/bin/sh
# Pi 4, Zero 2 W and Pi 3 B: rpibscs, the BSC slave as an I2C peripheral,
# against an I2C master made of software (tools/softwire/softwire.ko), with
# no second board and no wire.
#
#   bscs-loop.sh [-n]
#
# The caller takes the board lock first (board-lock acquire <board> ...);
# this script does not.  Build the helper module beforehand (make softwire).
# Needs root.  -n prints the commands and changes nothing (no root, no board
# needed).
#
# softwire switches the SoC's internal pulls: a pin on alt3 sees the level
# its pull gives, and the slave pulls SDA low against the pull-up when it
# answers.  SCL is an output for a few microseconds at each edge, so nothing
# may be connected to the two pins.  SDA and SCL are the
# first two pins of rpibscs (GPIO18 and GPIO19 on the Pi 3 B and the Zero 2
# W, GPIO10 and GPIO11 on the Pi 4).  The script sets them to alt3 through
# sysctl dev.gpio.0.pin.N.function and sets the functions it found back at
# the end and on every exit; a pin that reads "output" is not touched (exit 3).
#
# Steps:
#   1 pins     SDA and SCL of the board, their functions noted
#   2 load     rpibscs, then softwire; both say the same pins
#   3 alt3     the two pins on alt3
#   4 enable   address RPISOC_BSCS_ADDR (66, 0x42) set, rpibscs enabled
#   5 probe    the master addresses the slave: ACK
#   6 write    the master writes 4 bytes, every byte acked; /dev/rpibscs0
#              gives the same bytes
#   7 read     4 bytes queued through /dev/rpibscs0; the master reads the
#              same 4
#   8 nack     the master addresses another address: NACK, nothing arrives
#   9 long     40 bytes in one write, more than the 16 of the FIFO: all of
#              them arrive
#  10 repeat   write 1 byte, repeated start, read 3 queued bytes
#  11 empty    the master reads with nothing queued; the bytes and the
#              underrun counter are logged and not judged
#  12 counters rx_bytes is the sum of what the master wrote; tx_bytes is at
#              least the sum of what it read
#  13 disable  rpibscs disabled; the master's probe is no longer acked
#  14 cycles   RPISOC_CYCLES (20) unload and load cycles of rpibscs and of
#              softwire, the pins readable after each
#  15 restore  the pin functions as found, softwire and rpibscs unloaded
#
# What it proves: the master's bits reach the slave in order, the address
# match and the ACK and NACK slots, the FIFO and the poll keep up with a
# 40-byte write, data queued for the master comes out in the right order
# (the slave drives SDA against the pull-up).  What it does not prove: any
# speed above the software master's (half period RPISOC_HALF_US, 40 us, so
# about 12 kHz), the I2C timing of a real master.
#
# Environment: RPISOC_BSCS_ADDR (decimal, 8 to 119, default 66),
# RPISOC_HALF_US (5 to 1000, default 40), RPISOC_BSCS_DEV (/dev/rpibscs0),
# RPISOC_SETTLE (seconds the slave's poll gets, default 0.2), RPISOC_CYCLES,
# RPISOC_CYCLE_DELAY (1), RPISOC_MODDIR.
# Exit: 0 all passed; 1 a step failed; 2 usage; 3 a pin is driven (nothing
# changed).

# shellcheck disable=SC2329 # hooks are passed by name to onCleanup and cycleModule
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

addr=${RPISOC_BSCS_ADDR:-66}
halfUs=${RPISOC_HALF_US:-40}
dev=${RPISOC_BSCS_DEV:-/dev/rpibscs0}
settle=${RPISOC_SETTLE:-0.2}
cycles=${RPISOC_CYCLES:-20}
cycleDelay=${RPISOC_CYCLE_DELAY:-1}
gpioFn=dev.gpio.0.pin
longBytes=40
dry=0
sda=""
scl=""
sdaWas=""
sclWas=""
pinsTouched=0
enabled=0
i2cOut=""
rxSum=0
txSum=0

for opt in "$@"; do
	case "$opt" in
	-n) dry=1 ;;
	*)
		printf '%s\n' "usage: bscs-loop.sh [-n]" >&2
		exit 2
		;;
	esac
done

plan() {
	planLine "kldload rpibscs; sysctl -n hw.rpibscs.pins   (SDA and SCL are its first two)"
	planLine "sysctl -n $gpioFn.<sda>.function $gpioFn.<scl>.function   (noted, restored at the end)"
	planLine "kldload tools/softwire/softwire.ko   (make softwire); sysctl -n hw.softwire.pins"
	planLine "sysctl hw.softwire.half_us=$halfUs"
	planLine "sysctl $gpioFn.<sda>.function=alt3 $gpioFn.<scl>.function=alt3"
	planLine "sysctl hw.rpibscs.address=$addr hw.rpibscs.enable=1"
	planLine "sysctl hw.softwire.i2c=\"$(hexOf "$addr") w\"   (probe)"
	planLine "sysctl hw.softwire.i2c=\"$(hexOf "$addr") w <4 bytes>\"; head -c 4 $dev   (write)"
	planLine "printf <4 bytes> > $dev; sysctl hw.softwire.i2c=\"$(hexOf "$addr") r 4\"   (read)"
	planLine "sysctl hw.softwire.i2c=\"<other address> w <2 bytes>\"   (NACK)"
	planLine "sysctl hw.softwire.i2c=\"$(hexOf "$addr") w <$longBytes bytes>\"; head -c $longBytes $dev   (longer than the FIFO)"
	planLine "sysctl hw.softwire.i2c=\"$(hexOf "$addr") w <1 byte> r 3\"   (repeated start)"
	planLine "sysctl hw.softwire.i2c=\"$(hexOf "$addr") r 4\"   (nothing queued, logged only)"
	planLine "sysctl -n hw.rpibscs.rx_bytes hw.rpibscs.tx_bytes hw.rpibscs.overruns hw.rpibscs.underruns"
	planLine "sysctl hw.rpibscs.enable=0; sysctl hw.softwire.i2c=\"$(hexOf "$addr") w\"   (NACK)"
	planLine "$cycles x (kldunload rpibscs; kldload rpibscs)  and  $cycles x (kldunload softwire; kldload softwire)"
	planLine "sysctl $gpioFn.<sda>.function=<as found> $gpioFn.<scl>.function=<as found>"
	planLine "kldunload softwire; kldunload rpibscs"
	planEnd bscs-loop
}

# hexOf N: N in hex, no prefix.
hexOf() { printf '%x\n' "$1"; }

needUint RPISOC_BSCS_ADDR "$addr"
needUint RPISOC_HALF_US "$halfUs"
needUint RPISOC_CYCLES "$cycles"
if [ "$addr" -lt 8 ] || [ "$addr" -gt 119 ]; then
	toolDie 2 "RPISOC_BSCS_ADDR must be 8 to 119, got '$addr'"
fi
if [ "$halfUs" -lt 5 ] || [ "$halfUs" -gt 1000 ]; then
	toolDie 2 "RPISOC_HALF_US must be 5 to 1000, got '$halfUs'"
fi
needNumber RPISOC_SETTLE "$settle"
[ "$dry" -eq 0 ] || plan
toolInit bscs-loop
requireRoot

addrHex=$(hexOf "$addr")
wrongHex=$(hexOf $((addr + 1)))

# word N LIST: the Nth word of LIST.
word() { printf '%s\n' "$2" | awk -v n="$1" '{ print $n }'; }

# pinNumber WORD: 18 from "gpio18=input" or from "sda=18".
pinNumber() { printf '%s\n' "$1" | sed -n 's/^[^0-9]*\([0-9][0-9]*\).*$/\1/p'; }

# fnOf PIN: the function the gpio driver reports for PIN.
fnOf() { sysctl -n "$gpioFn.$1.function" 2>/dev/null; }

# pinsRestore: both pins back on the function found; safe to call twice.
pinsRestore() {
	[ "$pinsTouched" -eq 1 ] || return 0
	pinsTouched=0
	rc=0
	sysctl "$gpioFn.$sda.function=$sdaWas" >/dev/null 2>&1 || rc=1
	sysctl "$gpioFn.$scl.function=$sclWas" >/dev/null 2>&1 || rc=1
	return "$rc"
}

# bscsOff: the slave disabled; safe to call twice.
bscsOff() {
	[ "$enabled" -eq 1 ] || return 0
	enabled=0
	sysctl hw.rpibscs.enable=0 >/dev/null 2>&1
}

# counter NAME: a hw.rpibscs counter, 0 when unreadable.
counter() { sysctl -n "hw.rpibscs.$1" 2>/dev/null || echo 0; }

# i2c COMMAND: one master transfer; i2cOut is its result line.  Fails when
# softwire refuses the command.
i2c() {
	sysctl "hw.softwire.i2c=$1" >/dev/null 2>&1 || return 1
	i2cOut=$(sysctl -n hw.softwire.i2c 2>/dev/null)
}

# i2cField KEY: the value of KEY=VALUE in the last result line.
i2cField() {
	printf '%s\n' "$i2cOut" | awk -v k="$1" '{
		for (i = 1; i <= NF; i++)
			if (index($i, k "=") == 1) { print substr($i, length(k) + 2); exit }
	}'
}

# compact HEX: "a5 dc 13" -> a5dc13.
compact() { printf '%s\n' "$1" | tr -d ' \n'; }

# listOf WORD N: WORD N times, comma separated (ACK,ACK).
listOf() {
	awk -v w="$1" -v n="$2" 'BEGIN {
		for (i = 0; i < n; i++)
			printf "%s%s", (i ? "," : ""), w
		printf "\n"
	}'
}

# commaHex HEX: a5dc13 -> a5,dc,13 (the form of rData).
commaHex() {
	printf '%s\n' "$1" | awk '{
		for (i = 1; i < length($0); i += 2)
			printf "%s%s", (i > 1 ? "," : ""), substr($0, i, 2)
		printf "\n"
	}'
}

# rawBytes HEX: the bytes of a5dc13 on standard output, through octal escapes.
rawBytes() {
	fmt=$(printf '%s\n' "$1" | awk '{
		h = "0123456789abcdef"
		for (i = 1; i < length($0); i += 2) {
			v = (index(h, substr($0, i, 1)) - 1) * 16 + index(h, substr($0, i + 1, 1)) - 1
			printf "\\%03o", v
		}
	}')
	# shellcheck disable=SC2059 # the format is the escapes built above
	printf "$fmt"
}

# devRead N: the next N bytes of the slave's device as compact hex, empty
# after three seconds when fewer arrive.
devRead() {
	timeout 3 head -c "$1" "$dev" 2>/dev/null | od -An -tx1 | tr -d ' \n'
}

# devQueue HEX: queue bytes for the master to read.
devQueue() { rawBytes "$1" >"$dev"; }

# pause: the slave's poll moves bytes between FIFO and ring.
pause() { sleep "$settle"; }

# stepWrite NAME N: the master writes N bytes; they must all be acked and
# come out of the device the same.
stepWrite() {
	swData=$(compact "$(hexPattern "$2")")
	pretty=$(hexPattern "$2")
	if ! i2c "$addrHex w $pretty"; then
		stepDone "$1" 1 "hw.softwire.i2c refused the write"
		return 1
	fi
	pause
	swGot=$(devRead "$2")
	swAcks=$(listOf ACK "$2")
	if [ "$(i2cField status)" = ok ] && [ "$(i2cField wAddr)" = ACK ] &&
	    [ "$(i2cField wData)" = "$swAcks" ] && [ "$swGot" = "$swData" ]; then
		rxSum=$((rxSum + $2))
		stepDone "$1" 0 "bytes=$2 all acked, the device returned them"
	else
		stepDone "$1" 1 "bytes=$2 result='$i2cOut' device='$swGot' want='$swData'"
		return 1
	fi
}

# stepRead NAME N: N bytes queued, the master reads them.
stepRead() {
	srData=$(compact "$(hexPattern "$2")")
	devQueue "$srData"
	if ! i2c "$addrHex r $2"; then
		stepDone "$1" 1 "hw.softwire.i2c refused the read"
		return 1
	fi
	if [ "$(i2cField status)" = ok ] && [ "$(i2cField rAddr)" = ACK ] &&
	    [ "$(i2cField rData)" = "$(commaHex "$srData")" ]; then
		txSum=$((txSum + $2))
		stepDone "$1" 0 "bytes=$2 the master read $srData"
	else
		stepDone "$1" 1 "bytes=$2 result='$i2cOut' want=$(commaHex "$srData")"
		return 1
	fi
}

loadModule rpibscs
stepMust load $? "rpibscs loaded"
bscsPins=$(sysctl -n hw.rpibscs.pins 2>/dev/null)
sda=$(pinNumber "$(word 1 "$bscsPins")")
scl=$(pinNumber "$(word 2 "$bscsPins")")
sdaWas=$(fnOf "$sda")
sclWas=$(fnOf "$scl")
if [ -z "$sda" ] || [ -z "$scl" ] || [ -z "$sdaWas" ] || [ -z "$sclWas" ]; then
	stepMust pins 1 "cannot read the pins of rpibscs ('$bscsPins') or their functions"
fi
if [ "$sdaWas" = output ] || [ "$sclWas" = output ]; then
	stepDone pins 0 "refused: GPIO$sda is $sdaWas and GPIO$scl is $sclWas, an output is never touched"
	addExtra "outcome=refused"
	rpisocPassExit=3
	toolFinish
fi
stepDone pins 0 "SDA GPIO$sda was $sdaWas, SCL GPIO$scl was $sclWas"

loadModule softwire
stepMust loadSoftwire $? "softwire loaded"
softPins=$(sysctl -n hw.softwire.pins 2>/dev/null)
if [ "$softPins" = "sda=$sda scl=$scl" ]; then
	stepDone pinsAgree 0 "softwire and rpibscs use SDA GPIO$sda and SCL GPIO$scl"
else
	stepMust pinsAgree 1 "softwire says '$softPins', rpibscs says SDA GPIO$sda and SCL GPIO$scl"
fi
sysctl "hw.softwire.half_us=$halfUs" >/dev/null 2>&1
stepMust halfPeriod $? "half period $halfUs us"

onCleanup pinsRestore
pinsTouched=1
sysctl "$gpioFn.$sda.function=alt3" "$gpioFn.$scl.function=alt3" >/dev/null 2>&1
if [ "$(fnOf "$sda")" = alt3 ] && [ "$(fnOf "$scl")" = alt3 ]; then
	stepDone alt3 0 "GPIO$sda and GPIO$scl read alt3"
else
	stepMust alt3 1 "GPIO$sda reads '$(fnOf "$sda")', GPIO$scl reads '$(fnOf "$scl")'"
fi

onCleanup bscsOff
sysctl "hw.rpibscs.address=$addr" >/dev/null 2>&1
stepMust address $? "slave address $addr (0x$addrHex)"
sysctl hw.rpibscs.enable=1 >/dev/null 2>&1
rc=$?
enabled=1
stepMust enable $rc "rpibscs enabled"
rx0=$(counter rx_bytes)
tx0=$(counter tx_bytes)
under0=$(counter underruns)
over0=$(counter overruns)

# 5 probe
if i2c "$addrHex w" && [ "$(i2cField status)" = ok ] && [ "$(i2cField wAddr)" = ACK ]; then
	stepDone probe 0 "address 0x$addrHex acked"
else
	stepDone probe 1 "result '$i2cOut'"
fi

stepWrite write 4
stepRead read 4

# 8 nack
rxBefore=$(counter rx_bytes)
if i2c "$wrongHex w $(hexPattern 2)" && [ "$(i2cField status)" = nack ] &&
    [ "$(i2cField wAddr)" = NACK ] && [ "$(counter rx_bytes)" = "$rxBefore" ]; then
	stepDone nack 0 "address 0x$wrongHex not acked, nothing received"
else
	stepDone nack 1 "result '$i2cOut' rx_bytes before=$rxBefore after=$(counter rx_bytes)"
fi

stepWrite long "$longBytes"

# 10 repeat
srData=$(compact "$(hexPattern 3)")
rpData=$(compact "$(hexPattern 1)")
devQueue "$srData"
if i2c "$addrHex w $(hexPattern 1) r 3"; then
	pause
	rpGot=$(devRead 1)
	if [ "$(i2cField status)" = ok ] && [ "$(i2cField wData)" = ACK ] &&
	    [ "$(i2cField rAddr)" = ACK ] && [ "$(i2cField rData)" = "$(commaHex "$srData")" ] &&
	    [ "$rpGot" = "$rpData" ]; then
		rxSum=$((rxSum + 1))
		txSum=$((txSum + 3))
		stepDone repeat 0 "wrote $rpData, repeated start, read $srData"
	else
		stepDone repeat 1 "result '$i2cOut' device='$rpGot' want write $rpData read $srData"
	fi
else
	stepDone repeat 1 "hw.softwire.i2c refused the command"
fi

# 11 empty: nothing queued; the answer is logged, not judged
under1=$(counter underruns)
if i2c "$addrHex r 4"; then
	stepDone empty 0 "result '$i2cOut' underruns +$(($(counter underruns) - under1)) (logged, not judged)"
else
	stepDone empty 1 "hw.softwire.i2c refused the read"
fi

# 12 counters
rxNow=$(($(counter rx_bytes) - rx0))
txNow=$(($(counter tx_bytes) - tx0))
if [ "$rxNow" -eq "$rxSum" ] && [ "$txNow" -ge "$txSum" ]; then
	stepDone counters 0 "rx_bytes +$rxNow (wrote $rxSum), tx_bytes +$txNow (read $txSum or more), overruns +$(($(counter overruns) - over0)), underruns +$(($(counter underruns) - under0))"
else
	stepDone counters 1 "rx_bytes +$rxNow want $rxSum, tx_bytes +$txNow want at least $txSum"
fi

# 13 disable
sysctl hw.rpibscs.enable=0 >/dev/null 2>&1
rc=$?
enabled=0
if [ "$rc" -eq 0 ] && i2c "$addrHex w" && [ "$(i2cField status)" = nack ]; then
	stepDone disable 0 "rpibscs disabled, the probe is not acked"
else
	stepDone disable 1 "rc=$rc result '$i2cOut'"
fi

# 14 cycles
bscsReadable() { sysctl -n hw.rpibscs.pins >/dev/null 2>&1 && [ "$(sysctl -n hw.rpibscs.enable 2>/dev/null)" = 0 ]; }
softReadable() { [ "$(sysctl -n hw.softwire.pins 2>/dev/null)" = "sda=$sda scl=$scl" ]; }
cycleModule rpibscs "$cycles" "$cycleDelay" bscsReadable
stepDone cyclesBscs $rpisocCycleFail "$cycles unload/load cycles of rpibscs"
cycleModule softwire "$cycles" "$cycleDelay" softReadable
stepDone cyclesSoftwire $rpisocCycleFail "$cycles unload/load cycles of softwire"

# 15 restore
pinsRestore
stepDone restore $? "GPIO$sda and GPIO$scl set back"
if [ "$(fnOf "$sda")" = "$sdaWas" ] && [ "$(fnOf "$scl")" = "$sclWas" ]; then
	stepDone pinsAsFound 0 "GPIO$sda is $sdaWas, GPIO$scl is $sclWas again"
else
	stepDone pinsAsFound 1 "GPIO$sda reads '$(fnOf "$sda")' (was $sdaWas), GPIO$scl reads '$(fnOf "$scl")' (was $sclWas)"
fi
unloadModule softwire
stepDone unloadSoftwire $? "softwire unloaded, the pulls are back"
unloadModule rpibscs
stepDone unload $? "rpibscs unloaded"
addExtra "addr=$addr halfUs=$halfUs rxBytes=$rxSum txBytes=$txSum cycles=$cycles"
toolFinish
