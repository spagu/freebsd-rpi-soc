#!/bin/sh
# Cases of tools/phase3-rng.sh.  Sourced by test_tools.sh.

rngName=phase3-rng

rngBase() {
	setSeq kern.random.random_sources "'Raspberry Pi 5 RNG200'" "''"
	setOid hw.rpirng.mode own
	setSeq hw.rpirng.bytes 1000 1000 2000
	setOid hw.rpirng.resets 0
	setOid hw.rpirng.empty 5
	export RPISOC_RNG_BYTES=1024 RPISOC_RNG_WAIT=3
}

case_rng_pass() {
	rngBase
	runTool phase3-rng.sh
	expectRc 0
	expectResult $rngName "pass=11 total=11"
	expectOut 'bytes=1000:2000 resets=0:0 empty=5:5'
	expectOut 'hw.rpirng.bytes grew (1000 -> 2000)'
	expectCall 'dd if=/dev/random of=/dev/null bs=1024 count=1'
	expectClean
}

case_rng_usage() {
	rngBase
	RPISOC_RNG_BYTES=0 runTool phase3-rng.sh
	expectRc 2
}

case_rng_usage_wait() {
	rngBase
	RPISOC_RNG_WAIT=-1 runTool phase3-rng.sh
	expectRc 2
}

case_rng_notroot() {
	rngBase
	STUB_UID=3 runTool phase3-rng.sh
	expectRc 2
}

case_rng_load_fails() {
	rngBase
	markFail kfail load.rpirng
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL rpirng loads'
}

case_rng_listed_by_mask() {
	rngBase
	setSeq kern.random.random_sources "''" "''"
	setSeq kern.random.harvest.mask_symbolic "[PURE_BROADCOM]" ""
	runTool phase3-rng.sh
	expectRc 0
	expectResult $rngName "pass=11 total=11"
}

case_rng_not_listed() {
	rngBase
	setSeq kern.random.random_sources "''" "''"
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL rpirng is a registered random(4) source'
	expectResult $rngName "pass=10 total=11"
}

case_rng_counters_unreadable() {
	rngBase
	rm -f "$STUB_STATE/seq/hw.rpirng.bytes"
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL hw.rpirng counters readable'
	expectClean
}

case_rng_counter_resets_missing() {
	rngBase
	dropOid hw.rpirng.resets
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL hw.rpirng counters readable'
}

case_rng_counter_empty_missing() {
	rngBase
	dropOid hw.rpirng.empty
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL hw.rpirng counters readable'
}

case_rng_read_fails() {
	rngBase
	setFlagTo ddfail 1
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL read 1024 bytes from /dev/random'
}

case_rng_no_growth() {
	rngBase
	rm -f "$STUB_STATE/seq/hw.rpirng.bytes"
	setOid hw.rpirng.bytes 1000
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL hw.rpirng.bytes grew (1000 -> 1000)'
	expect "polled once a second" sh -c "test \$(grep -c '^sleep 1' '$STUB_STATE/calls') -eq 3"
}

case_rng_counter_read_fails_in_wait() {
	rngBase
	setSeq hw.rpirng.bytes 1000 FAIL 2000
	runTool phase3-rng.sh
	expectRc 0
	expectOut 'hw.rpirng.bytes grew (1000 -> 2000)'
}

case_rng_resets_changed() {
	rngBase
	rm -f "$STUB_STATE/val/hw.rpirng.resets"
	setSeq hw.rpirng.resets 0 3
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL hw.rpirng.resets unchanged (0 -> 3)'
}

case_rng_resets_unreadable_and_empty() {
	rngBase
	rm -f "$STUB_STATE/val/hw.rpirng.resets"
	setSeq hw.rpirng.resets 0 FAIL
	setSeq hw.rpirng.empty 5 FAIL
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL hw.rpirng.resets unchanged (0 -> na)'
	expectOut 'empty reads: 5 -> na'
}

case_rng_unload_fails() {
	rngBase
	markFail kfail unload.rpirng
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL rpirng unloads'
	expectOut 'FAIL everything restored'
}

case_rng_still_listed_after_unload() {
	rngBase
	rm -f "$STUB_STATE/seq/kern.random.random_sources"
	setOid kern.random.random_sources "'Raspberry Pi 5 RNG200'"
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL rpirng source still listed after unload'
}

case_rng_random_dead_after_unload() {
	rngBase
	setFlagTo ddfail 2
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL /dev/random still delivers after unload'
}

# The Pi 4, Pi 3 and Zero 2 W: the kernel's driver reads, no counters.
rngBcmrng() {
	rngBase
	setOid hw.rpirng.mode bcmrng
	setSeq kern.random.random_sources "'Raspberry Pi hardware RNG, read by bcmrng'" "''"
	setSeq kern.random.harvest.mask_symbolic "[PURE_BROADCOM]" "[PURE_BROADCOM]" ""
	rm -f "$STUB_STATE/seq/hw.rpirng.bytes"
	dropOid hw.rpirng.resets
	dropOid hw.rpirng.empty
}

case_rng_bcmrng_pass() {
	rngBcmrng
	runTool phase3-rng.sh
	expectRc 0
	expectResult $rngName "pass=9 total=9"
	expectOut 'mode=bcmrng'
	expectOut "PASS random(4) accepts the source's data"
	expectClean
}

case_rng_bcmrng_mask_not_set() {
	rngBcmrng
	setSeq kern.random.harvest.mask_symbolic ""
	runTool phase3-rng.sh
	expectRc 1
	expectOut "FAIL random(4) accepts the source's data"
}

case_rng_mode_unreadable() {
	rngBase
	dropOid hw.rpirng.mode
	runTool phase3-rng.sh
	expectRc 1
	expectOut 'FAIL hw.rpirng.mode is own or bcmrng ()'
	expectClean
}
