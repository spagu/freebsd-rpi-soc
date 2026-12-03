#!/bin/sh
# Phase 3, Pi 5: rpirng feeds random(4).
#
# Loads rpirng and checks:
#   - the source is registered: kern.random.random_sources contains
#     RPISOC_RNG_IDENT ("RNG200") or kern.random.harvest.mask_symbolic
#     contains PURE_BROADCOM;
#   - after RPISOC_RNG_BYTES (65536) bytes are read from /dev/random,
#     hw.rpirng.bytes grows within RPISOC_RNG_WAIT (30) seconds (random(4)
#     polls pure sources on its own schedule, so the script polls the
#     counter once a second) [U: whether a read triggers the poll];
#   - hw.rpirng.resets did not change (no stall restart);
#   - hw.rpirng.empty is reported (the delta is printed, not judged);
#   - unload succeeds, the source is gone from the list, /dev/random still
#     delivers bytes.
#
# Needs root.  Loads rpirng and unloads it again on every way out.

# shellcheck disable=SC2329 # functions are passed by name to check/collectSamples
# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"
toolInit phase3-rng

readBytes=${RPISOC_RNG_BYTES:-65536}
waitSeconds=${RPISOC_RNG_WAIT:-30}
ident=${RPISOC_RNG_IDENT:-RNG200}
randomDev=${RPISOC_RANDOM_DEV:-/dev/random}

# sourceListed: rpirng shows in the random(4) source list or harvest mask.
sourceListed() {
	sources=$(sysctl -n kern.random.random_sources 2>/dev/null)
	mask=$(sysctl -n kern.random.harvest.mask_symbolic 2>/dev/null)
	case "$sources" in *"$ident"*) return 0 ;; esac
	case "$mask" in *PURE_BROADCOM*) return 0 ;; esac
	return 1
}

# readRandom: take readBytes bytes from the random device.
readRandom() {
	dd if="$randomDev" of=/dev/null bs="$readBytes" count=1 >/dev/null 2>&1
}

# countersReadable: all three counters were read.
countersReadable() {
	[ -n "$bytes0" ] && [ -n "$resets0" ] && [ -n "$empty0" ]
}

needUint RPISOC_RNG_BYTES "$readBytes"
needUint RPISOC_RNG_WAIT "$waitSeconds"
requireRoot

mustPass "rpirng loads" loadModule rpirng
check "rpirng is a registered random(4) source" sourceListed

bytes0=$(readNumber hw.rpirng.bytes)
resets0=$(readNumber hw.rpirng.resets)
empty0=$(readNumber hw.rpirng.empty)
mustPass "hw.rpirng counters readable" countersReadable

check "read $readBytes bytes from $randomDev" readRandom
bytes1=$bytes0
i=0
while [ "$i" -lt "$waitSeconds" ] && ! numGt "$bytes1" "$bytes0"; do
	i=$((i + 1))
	sleep 1
	bytes1=$(readNumber hw.rpirng.bytes) || bytes1=$bytes0
done
resets1=$(readNumber hw.rpirng.resets) || resets1=na
empty1=$(readNumber hw.rpirng.empty) || empty1=na
check "hw.rpirng.bytes grew ($bytes0 -> $bytes1)" numGt "$bytes1" "$bytes0"
check "hw.rpirng.resets unchanged ($resets0 -> $resets1)" \
    numEq "$resets1" "$resets0"
logInfo "empty reads: $empty0 -> $empty1"

check "rpirng unloads" unloadModule rpirng
if sourceListed; then
	checkFail "rpirng source still listed after unload"
else
	checkPass "rpirng source gone after unload"
fi
check "$randomDev still delivers after unload" readRandom

addExtra "bytes=$bytes0:$bytes1 resets=$resets0:$resets1 empty=$empty0:$empty1"
toolFinish
