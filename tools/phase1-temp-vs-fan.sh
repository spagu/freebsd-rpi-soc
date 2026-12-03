#!/bin/sh
# Phase 1, Pi 5: rpitemp beside the fan module rp1fan.
#
# rp1fan reads the same temperature register once a second.  This script
# loads rpitemp next to it and checks that
#   - rp1fan is loaded and the fan runs before, after every load cycle and
#     at the end (rpitemp must not disturb it);
#   - RPISOC_SAMPLES (1000) pairs of hw.rpitemp.temperature and the fan
#     module's temperature differ by at most RPISOC_TOLERANCE (4.0) degrees C
#     in every sample, with at most RPISOC_MAX_ERRORS (5) unreadable rounds.
#     The two are separate reads of a register that moves by itself: on the
#     Pi 5 at steady load 1000 back-to-back reads spread over 7 codes
#     (3.85 C) and the fan module's value is up to a second old, so the
#     tolerance is the sensor's own spread, not the conversion's error
#     (dMean in RESULT shows that);
#   - RPISOC_CYCLES (20) unload/load cycles of rpitemp all succeed.
# hw.rpitemp.temperature prints like "52.3C"; the fan module's value is in
# milli-degrees; both are converted to degrees C.
#
# Fan OIDs are found at run time with `sysctl -N hw.rp1fan dev.rp1fan`;
# override with RPISOC_FAN_TEMP_OID, RPISOC_FAN_RPM_OID, RPISOC_FAN_SPEED_OID.
# RPISOC_FAN_REQUIRE_RUNNING=0 accepts a fan that is stopped by its own
# thresholds (rpm and speed 0) as long as the module answers.
# RPISOC_MODDIR: directory with the .ko files.  RPISOC_SAMPLE_DELAY (0.1) and
# RPISOC_CYCLE_DELAY (1) are pauses in seconds.
#
# Needs root.  Loads rpitemp and unloads it again on every way out.

# shellcheck disable=SC2329 # functions are passed by name to check/collectSamples
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"
toolInit phase1-temp-vs-fan

samples=${RPISOC_SAMPLES:-1000}
cycles=${RPISOC_CYCLES:-20}
tolerance=${RPISOC_TOLERANCE:-4.0}
maxErrors=${RPISOC_MAX_ERRORS:-5}
sampleDelay=${RPISOC_SAMPLE_DELAY:-0.1}
cycleDelay=${RPISOC_CYCLE_DELAY:-1}
requireRunning=${RPISOC_FAN_REQUIRE_RUNNING:-1}
fanTempOid=${RPISOC_FAN_TEMP_OID:-}
fanRpmOid=${RPISOC_FAN_RPM_OID:-}
fanSpeedOid=${RPISOC_FAN_SPEED_OID:-}

# discoverOid PATTERN: first rp1fan OID whose name matches PATTERN.
discoverOid() {
	sysctl -N hw.rp1fan dev.rp1fan 2>/dev/null | grep -E "$1" | sed -n '1p'
}

readFan() { readCelsius "$fanTempOid"; }
readRpitemp() { readCelsius hw.rpitemp.temperature; }
rpitempReadable() { readRpitemp >/dev/null; }

# fanRunning: the rpm or the speed in effect is above zero.
fanRunning() {
	if [ -n "$fanRpmOid" ] && rpm=$(readNumber "$fanRpmOid") &&
	    numGt "$rpm" 0; then
		return 0
	fi
	if [ -n "$fanSpeedOid" ] && speed=$(readNumber "$fanSpeedOid") &&
	    numGt "$speed" 0; then
		return 0
	fi
	return 1
}

# fanHealthy: the module still answers and, if required, the fan turns.
fanHealthy() {
	readFan >/dev/null || return 1
	[ "$requireRunning" != 1 ] || fanRunning
}

needUint RPISOC_SAMPLES "$samples"
needUint RPISOC_CYCLES "$cycles"
needNumber RPISOC_TOLERANCE "$tolerance"
requireRoot

mustPass "rp1fan is loaded" moduleLoaded rp1fan
[ -n "$fanTempOid" ] || fanTempOid=$(discoverOid '\.temp(erature)?$')
[ -n "$fanRpmOid" ] || fanRpmOid=$(discoverOid '\.rpm$')
[ -n "$fanSpeedOid" ] || fanSpeedOid=$(discoverOid '\.speed$')
logInfo "fan oids: temp=$fanTempOid rpm=$fanRpmOid speed=$fanSpeedOid"
mustPass "fan temperature oid found" test -n "$fanTempOid"
mustPass "fan healthy before" fanHealthy

mustPass "rpitemp loads beside rp1fan" loadModule rpitemp
mustPass "hw.rpitemp.temperature readable" rpitempReadable

collectSamples "$samples" "$sampleDelay" "$rpisocTmp/pairs" readRpitemp readFan
stats=$(pairStats <"$rpisocTmp/pairs")
logInfo "stats $stats"
check "unreadable rounds <= $maxErrors ($rpisocSampleErrors)" \
    test "$rpisocSampleErrors" -le "$maxErrors"
maxAbs=$(statField dMaxAbs "$stats")
check "max |rpitemp - fan| <= $tolerance C ($maxAbs)" \
    numLe "$maxAbs" "$tolerance"

cycleModule rpitemp "$cycles" "$cycleDelay" fanHealthy
check "$cycles unload/load cycles with the fan healthy" \
    test "$rpisocCycleFail" -eq 0
mustPass "hw.rpitemp.temperature readable after cycles" rpitempReadable
check "fan healthy after" fanHealthy

addExtra "samples=$(statField n "$stats") errors=$rpisocSampleErrors"
addExtra "dMin=$(statField dMin "$stats") dMax=$(statField dMax "$stats")"
addExtra "dMean=$(statField dMean "$stats") dMaxAbs=$maxAbs"
addExtra "corr=$(statField corr "$stats") cycles=$cycles"
toolFinish
