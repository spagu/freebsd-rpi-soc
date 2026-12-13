#!/bin/sh
# Phase 3, every board: rpirng feeds random(4).
#
# Loads rpirng and checks:
#   - the source is registered: kern.random.random_sources contains
#     RPISOC_RNG_IDENT ("Raspberry Pi") or
#     kern.random.harvest.mask_symbolic contains PURE_BROADCOM;
#   - hw.rpirng.mode reads own or bcmrng;
#   - mode own (Pi 5, Pi 2): after RPISOC_RNG_BYTES (65536) bytes are read
#     from /dev/random, hw.rpirng.bytes grows within RPISOC_RNG_WAIT (30)
#     seconds (random(4) polls the source on its own schedule, so the
#     script polls the counter once a second), hw.rpirng.resets did not
#     change (no stall restart) and hw.rpirng.empty is reported (the delta
#     is printed, not judged);
#   - mode bcmrng (Pi 4, Pi 3, Zero 2 W): the kernel's driver reads the
#     block and the module keeps no counters, so only the source, the
#     harvest mask bit and /dev/random are checked;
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
ident=${RPISOC_RNG_IDENT:-Raspberry Pi}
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

# maskSet: random(4) accepts data of this source.
maskSet() {
	case "$(sysctl -n kern.random.harvest.mask_symbolic 2>/dev/null)" in
	*PURE_BROADCOM*) return 0 ;;
	esac
	return 1
}

modeKnown() { [ "$mode" = own ] || [ "$mode" = bcmrng ]; }

# checkCounters: mode own, the block is read by the module.
checkCounters() {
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
	check "hw.rpirng.bytes grew ($bytes0 -> $bytes1)" \
	    numGt "$bytes1" "$bytes0"
	check "hw.rpirng.resets unchanged ($resets0 -> $resets1)" \
	    numEq "$resets1" "$resets0"
	logInfo "empty reads: $empty0 -> $empty1"
	addExtra "bytes=$bytes0:$bytes1 resets=$resets0:$resets1 empty=$empty0:$empty1"
}

# checkBcmrng: mode bcmrng, the kernel's driver reads the block.
checkBcmrng() {
	check "random(4) accepts the source's data" maskSet
	check "read $readBytes bytes from $randomDev" readRandom
}

needUint RPISOC_RNG_BYTES "$readBytes"
needUint RPISOC_RNG_WAIT "$waitSeconds"
requireRoot

mustPass "rpirng loads" loadModule rpirng
check "rpirng is a registered random(4) source" sourceListed

mode=$(sysctl -n hw.rpirng.mode 2>/dev/null)
addExtra "mode=$mode"
mustPass "hw.rpirng.mode is own or bcmrng ($mode)" modeKnown
if [ "$mode" = own ]; then
	checkCounters
else
	checkBcmrng
fi

check "rpirng unloads" unloadModule rpirng
if sourceListed; then
	checkFail "rpirng source still listed after unload"
else
	checkPass "rpirng source gone after unload"
fi
check "$randomDev still delivers after unload" readRandom

toolFinish
