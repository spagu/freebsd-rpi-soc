#!/bin/sh
# Pi 5: the firmware measurements of rpifreq (issue #6): get_throttled, the
# PMIC temperature and the rails of pmic_read_adc, read only.
#
#   gencmd-check.sh [-n]
#
# The caller takes the board lock first (board-lock acquire <board> ...);
# this script does not.  Needs root.  RPISOC_MODDIR names the directory of
# rpifreq.ko (default: driver/rpifreq in the tree).  It loads rpifreq, which
# it refuses to find already loaded, and unloads it at the end; it writes no
# sysctl and changes no file.  rp1fan stays loaded and must keep the fan
# running; the fan is read at the start and at the end.
#
# Steps: board, load, nodes, identity, throttled, pmic-temp, rails, loop, cycles,
# dmesg, fan.
#   board      kenv smbios.system.product is "Raspberry Pi 5 Model B"
#   nodes      dev.rpifreq.0.throttled.raw and pmic.temperature exist, and
#              at least one pmic.volts and pmic.amps rail
#   identity   board.serial is 16 hex digits, board.mac six bytes,
#              revision 8 hex digits, customer_otp 8 rows (values not
#              shown); the Pi 5 firmware does not answer board.model
#   throttled  raw is a number below 2^20
#   pmic-temp  0 to 100 degrees C; within RPISOC_GENCMD_TEMP_TOL decikelvin
#              (default 150) of the SoC temperature when RPISOC_SOC_TEMP_OID
#              names a sysctl in decikelvin
#   rails      every voltage 0 to 6000 mV; a rail whose name starts with 3V3
#              within 10 percent of 3300 mV, EXT5V within 4500 to 5500 mV
#   loop       RPISOC_GENCMD_LOOPS (default 200) reads of every node, each
#              with a read of dev.cpu.0.freq that must still answer
#   cycles     RPISOC_GENCMD_CYCLES (default 20) unload and load cycles of
#              rpifreq, a read of every node after each
#   dmesg      no new line with error, timeout or panic since the start
#   fan        the fan rpm (RPISOC_FAN_OID, found by name when unset) is above
#              0 at the start and at the end
# Exit: 0 all passed; 1 a step failed; 2 usage or not allowed.

# shellcheck disable=SC2329 # the step functions run through stepRun
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

dry=0
loops=${RPISOC_GENCMD_LOOPS:-200}
cycles=${RPISOC_GENCMD_CYCLES:-20}
tempTol=${RPISOC_GENCMD_TEMP_TOL:-150}
socOid=${RPISOC_SOC_TEMP_OID:-}
fanOid=${RPISOC_FAN_OID:-}
base=dev.rpifreq.0
product="Raspberry Pi 5 Model B"
usage="usage: gencmd-check.sh [-n]"

while getopts n opt; do
	case "$opt" in
	n) dry=1 ;;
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
needUint RPISOC_GENCMD_LOOPS "$loops"
needUint RPISOC_GENCMD_CYCLES "$cycles"
needUint RPISOC_GENCMD_TEMP_TOL "$tempTol"

plan() {
	planLine "kenv smbios.system.product   (must be $product)"
	planLine "kldload rpifreq"
	planLine "sysctl -N $base.throttled $base.pmic"
	planLine "sysctl -n $base.board.{revision,serial,mac,customer_otp}   (format only)"
	planLine "sysctl -n $base.throttled.raw $base.pmic.temperature $base.pmic.volts.* $base.pmic.amps.*"
	planLine "sysctl -n dev.cpu.0.freq   ($loops times with every node)"
	planLine "kldunload rpifreq; kldload rpifreq   ($cycles times, nodes read after each)"
	planLine "dmesg   (no new error, timeout or panic line)"
	planLine "sysctl -n <rp1fan rpm>   (above 0 at the start and the end)"
	planEnd gencmd-check
}

[ "$dry" -eq 0 ] || plan
toolInit gencmd-check
requireRoot

# nodeNames: every leaf of the measurement nodes, one per line.
nodeNames() {
	sysctl -N "$base.throttled.raw" "$base.pmic.temperature" 2>/dev/null
	sysctl -aN 2>/dev/null | grep -E "^$base\.pmic\.(volts|amps)\."
}

# readAll: every node once; fails on the first that does not read.
readAll() {
	for oid in $(nodeNames); do
		sysctl -n "$oid" >/dev/null 2>&1 || {
			logFail "cannot read $oid"
			return 1
		}
	done
	sysctl -n dev.cpu.0.freq >/dev/null 2>&1 || {
		logFail "dev.cpu.0.freq does not answer"
		return 1
	}
}

# fanRpm: the fan rpm of rp1fan, 0 when it cannot be read.
fanRpm() {
	[ -n "$fanOid" ] ||
		fanOid=$(sysctl -N hw.rp1fan dev.rp1fan 2>/dev/null | grep -E '\.rpm$' | sed -n '1p')
	[ -n "$fanOid" ] && sysctl -n "$fanOid" 2>/dev/null || echo 0
}

# railsPlausible: voltages of pmic.volts, in millivolts.
railsPlausible() {
	sysctl -aN 2>/dev/null | grep -E "^$base\.pmic\.volts\." >"$rpisocTmp/volts"
	[ -s "$rpisocTmp/volts" ] || return 1
	while read -r oid; do
		mv=$(sysctl -n "$oid") || return 1
		name=${oid##*.}
		logInfo "rail $name = $mv mV"
		numGt "$mv" -1 && numLe "$mv" 6000 || return 1
		case "$name" in
		3V3*) numGt "$mv" 2970 && numLe "$mv" 3630 || return 1 ;;
		EXT5V*) numGt "$mv" 4500 && numLe "$mv" 5500 || return 1 ;;
		esac
	done <"$rpisocTmp/volts"
}

# deciKelvin OID: a temperature sysctl in tenths of a kelvin.  sysctl(8)
# prints an "IK" one as "47.1C".
deciKelvin() {
	sysctl -n "$1" | awk '{
		if (sub(/C$/, ""))
			$0 = sprintf("%d", ($0 + 273.15) * 10 + 0.5)
		print
	}'
}

tempPlausible() {
	dk=$(deciKelvin "$base.pmic.temperature")
	[ -n "$dk" ] || return 1
	logInfo "pmic temperature $dk decikelvin"
	numGt "$dk" 2731 && numLe "$dk" 3731 || return 1
	[ -n "$socOid" ] || return 0
	soc=$(deciKelvin "$socOid")
	[ -n "$soc" ] || return 1
	logInfo "soc temperature $soc decikelvin"
	awk -v a="$dk" -v b="$soc" -v t="$tempTol" 'BEGIN {
		d = a - b
		if (d < 0) d = -d
		exit !(d <= t)
	}'
}

# stepRun NAME DETAIL COMMAND...: the step passes when the command does.
stepRun() {
	srName=$1
	srDetail=$2
	shift 2
	"$@"
	stepDone "$srName" $? "$srDetail"
}

# identityOk: the form of the board strings; the values are never printed.
identityOk() {
	hex8='[0-9a-f]{8}'
	while read -r name form; do
		sysctl -n "$base.board.$name" 2>/dev/null | grep -qE "^$form\$" || {
			logInfo "board.$name missing or malformed"
			return 1
		}
	done <<-EOF
		revision $hex8
		serial $hex8$hex8
		mac ([0-9a-f]{2}:){5}[0-9a-f]{2}
		customer_otp $hex8( $hex8){7}
	EOF
}

throttledOk() { isNumber "$raw" && numLe "$raw" 1048575; }
fanOk() { numGt "$fanBefore" 0 && numGt "$fanAfter" 0; }

# ---- the board and the fan before ------------------------------------------

[ "$(kenv smbios.system.product 2>/dev/null)" = "$product" ] ||
	toolDie 2 "this is not a $product"
stepDone board 0 "$product"
fanBefore=$(fanRpm)
dmesg >"$rpisocTmp/dmesg.before" 2>/dev/null
before=$(wc -l <"$rpisocTmp/dmesg.before" | tr -d ' ')

if loadModule rpifreq; then
	stepMust load 0 "rpifreq loaded"
else
	stepMust load 1 "rpifreq did not load or was already loaded"
fi

nodeCount=$(nodeNames | wc -l | tr -d ' ')
rails=$(sysctl -aN 2>/dev/null | grep -cE "^$base\.pmic\.(volts|amps)\.")
nodesOk=1
if [ "$nodeCount" -ge 2 ] && [ "$rails" -ge 1 ]; then
	nodesOk=0
fi
stepDone nodes "$nodesOk" "$nodeCount nodes, $rails rails"

stepRun identity "four board strings" identityOk

raw=$(sysctl -n "$base.throttled.raw" 2>/dev/null)
logInfo "throttled raw=$raw"
stepRun throttled "raw=$raw" throttledOk
stepRun pmic-temp "see INFO lines" tempPlausible
stepRun rails "$rails rails" railsPlausible

# ---- reads next to cpufreq, then load cycles -------------------------------

i=0
loopFail=0
while [ "$i" -lt "$loops" ]; do
	i=$((i + 1))
	readAll || {
		loopFail=1
		break
	}
done
stepDone loop "$loopFail" "$i of $loops rounds"

cycleModule rpifreq "$cycles" 1 readAll
stepDone cycles "$rpisocCycleFail" "$cycles load/unload cycles with reads"

# ---- the end ---------------------------------------------------------------

dmesg 2>/dev/null | sed -n "$((before + 1)),\$p" |
    grep -i -E 'error|timeout|panic' >"$rpisocTmp/dmesg.new"
if [ -s "$rpisocTmp/dmesg.new" ]; then
	while read -r line; do logInfo "dmesg: $line"; done <"$rpisocTmp/dmesg.new"
	stepDone dmesg 1 "new error lines"
else
	stepDone dmesg 0 "no new error, timeout or panic line"
fi

fanAfter=$(fanRpm)
stepRun fan "rpm before=$fanBefore after=$fanAfter" fanOk
toolFinish
