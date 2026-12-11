#!/bin/sh
# Phase 4, Pi 4 and Zero 2 W: rpitemp against the firmware's own sensor.
#
# The firmware driver publishes dev.cpu.0.temperature (prints like "52.3C").
# That OID has to exist BEFORE rpitemp is loaded, otherwise rpitemp would
# publish its own and the comparison would be with itself.  Then:
#   - RPISOC_SAMPLES (1000) rounds of hw.rpitemp.temperature, hw.rpitemp.raw
#     and dev.cpu.0.temperature; every |rpitemp - firmware| <=
#     RPISOC_TOLERANCE degrees C, at most RPISOC_MAX_ERRORS (5)
#     unreadable rounds.  The default tolerance follows hw.rpitemp.board:
#     3.0 on the Pi 4, whose AVS sensor alone gives two back-to-back
#     readings up to 2.5 apart (both through the firmware and through
#     rpitemp), 1.5 elsewhere;
#   - which valid bit the raw samples carry: bit 16 or bit 10 (the Pi 4
#     profile allows both, the Zero 2 W uses 10); a sample with neither is
#     counted, and at most RPISOC_MAX_ERRORS of them are tolerated;
#   - RPISOC_CYCLES (20) unload/load cycles of rpitemp all succeed.
# RESULT carries bit16= and bit10= (samples with that bit set) and
# validBit= (16, 10, both or none).  Pauses: RPISOC_SAMPLE_DELAY (0.1),
# RPISOC_CYCLE_DELAY (1).  RPISOC_MODDIR: directory with the .ko files.
#
# Needs root.  Loads rpitemp and unloads it again on every way out.

# shellcheck disable=SC2329 # functions are passed by name to check/collectSamples
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"
toolInit phase4-temp-vs-fw

samples=${RPISOC_SAMPLES:-1000}
cycles=${RPISOC_CYCLES:-20}
tolerance=${RPISOC_TOLERANCE:-}
maxErrors=${RPISOC_MAX_ERRORS:-5}
sampleDelay=${RPISOC_SAMPLE_DELAY:-0.1}
cycleDelay=${RPISOC_CYCLE_DELAY:-1}
fwOid=dev.cpu.0.temperature

readRpitemp() { readCelsius hw.rpitemp.temperature; }
readFw() { readCelsius "$fwOid"; }
readRaw() { readNumber hw.rpitemp.raw; }
rpitempReadable() { readRpitemp >/dev/null; }
rawReadable() { readRaw >/dev/null; }
fwReadable() { readFw >/dev/null; }
hasFwOid() { sysctl -N "$fwOid" >/dev/null 2>&1; }

# boardTolerance BOARD: the default tolerance in degrees C for a profile.
#   Pi 3 B: max difference 1.7 C over 1000 samples, both sources in about
#   0.5 C steps [M]; the Zero 2 W, same sensor, stayed within 1.5 C.
boardTolerance() {
	case "$1" in
	"Raspberry Pi 4 Model B") echo 3.0 ;;
	"Raspberry Pi 3 Model B") echo 2.0 ;;
	*) echo 1.5 ;;
	esac
}

# validBits: stdin "a b raw" -> bit16=<n> bit10=<n> neither=<n>
validBits() {
	awk 'NF >= 3 {
		hi = int($3 / 65536) % 2
		lo = int($3 / 1024) % 2
		b16 += hi; b10 += lo
		if (!hi && !lo) none++
	}
	END { printf "bit16=%d bit10=%d neither=%d\n", b16, b10, none }'
}

needUint RPISOC_SAMPLES "$samples"
needUint RPISOC_CYCLES "$cycles"
[ -z "$tolerance" ] || needNumber RPISOC_TOLERANCE "$tolerance"
requireRoot

mustPass "firmware $fwOid exists before rpitemp loads" hasFwOid
mustPass "rpitemp loads" loadModule rpitemp
mustPass "hw.rpitemp.temperature readable" rpitempReadable
mustPass "hw.rpitemp.raw readable" rawReadable
mustPass "firmware $fwOid readable" fwReadable
board=$(sysctl -n hw.rpitemp.board 2>/dev/null)
logInfo "profile: $board"
tolerance=${tolerance:-$(boardTolerance "$board")}

collectSamples "$samples" "$sampleDelay" "$rpisocTmp/rows" \
    readRpitemp readFw readRaw
stats=$(pairStats <"$rpisocTmp/rows")
bits=$(validBits <"$rpisocTmp/rows")
logInfo "stats $stats"
logInfo "valid bits $bits"
check "unreadable rounds <= $maxErrors ($rpisocSampleErrors)" \
    test "$rpisocSampleErrors" -le "$maxErrors"
maxAbs=$(statField dMaxAbs "$stats")
check "max |rpitemp - firmware| <= $tolerance C ($maxAbs)" \
    numLe "$maxAbs" "$tolerance"
bit16=$(statField bit16 "$bits")
bit10=$(statField bit10 "$bits")
neither=$(statField neither "$bits")
check "samples without a valid bit <= $maxErrors ($neither)" \
    test "$neither" -le "$maxErrors"

cycleModule rpitemp "$cycles" "$cycleDelay" readRpitemp
check "$cycles unload/load cycles" test "$rpisocCycleFail" -eq 0

validBit=none
if [ "$bit16" -gt 0 ] && [ "$bit10" -gt 0 ]; then
	validBit=both
elif [ "$bit16" -gt 0 ]; then
	validBit=16
elif [ "$bit10" -gt 0 ]; then
	validBit=10
fi
addExtra "samples=$(statField n "$stats") errors=$rpisocSampleErrors"
addExtra "dMin=$(statField dMin "$stats") dMax=$(statField dMax "$stats")"
addExtra "dMean=$(statField dMean "$stats") dMaxAbs=$maxAbs"
addExtra "corr=$(statField corr "$stats") cycles=$cycles tolerance=$tolerance"
addExtra "bit16=$bit16 bit10=$bit10 validBit=$validBit"
toolFinish
