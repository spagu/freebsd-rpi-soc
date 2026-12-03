#!/bin/sh
# Cases of tools/phase3-wdog.sh.  Sourced by test_tools.sh.

wdName=phase3-wdog

wdBase() {
	setOid hw.rpiwdog.timeout_ms 0
	setOid hw.rpiwdog.armed_count 0
	: >"$work/fido"
	export RPISOC_FIDO=$work/fido RPISOC_WDOG_SETTLE=1 RPISOC_HANG_WAIT=1
	export STUB_REALSLEEP=1
}

case_wdog_pass() {
	wdBase
	runTool phase3-wdog.sh
	expectRc 0
	expectResult $wdName "pass=11 total=11"
	expectOut 'armed=0:1'
	expectCall 'watchdogd -t 8 -P '
	expectClean
	expect "disarmed" grep -qx 0 "$STUB_STATE/val/hw.rpiwdog.timeout_ms"
}

case_wdog_usage() {
	runTool phase3-wdog.sh --bogus
	expectRc 2
	expectOut 'usage: phase3-wdog.sh'
}

case_wdog_usage_settle() {
	wdBase
	RPISOC_WDOG_SETTLE=0 runTool phase3-wdog.sh
	expectRc 2
}

case_wdog_usage_hangwait() {
	wdBase
	RPISOC_HANG_WAIT=q runTool phase3-wdog.sh
	expectRc 2
}

case_wdog_hang_refused() {
	wdBase
	runTool phase3-wdog.sh --hang
	expectRc 2
	expectOut 'resets the board'
	expectResult $wdName "pass=0 total=0"
	expectOut 'refused=1'
	expect "nothing loaded" sh -c "! grep -q kld '$STUB_STATE/calls'"
	RPISOC_OWNER_PRESENT=0 runTool phase3-wdog.sh --hang
	expectRc 2
}

case_wdog_notroot() {
	wdBase
	STUB_UID=9 runTool phase3-wdog.sh
	expectRc 2
}

case_wdog_load_fails() {
	wdBase
	markFail kfail load.rpiwdog
	runTool phase3-wdog.sh
	expectRc 1
	expectOut 'FAIL rpiwdog loads'
}

case_wdog_no_fido() {
	wdBase
	rm -f "$work/fido"
	runTool phase3-wdog.sh
	expectRc 1
	expectOut 'FAIL .*/fido exists'
	expectClean
}

case_wdog_armed_at_load() {
	wdBase
	setOid hw.rpiwdog.timeout_ms 1000
	runTool phase3-wdog.sh
	expectRc 1
	expectOut 'FAIL watchdog off after load'
}

case_wdog_count_unreadable() {
	wdBase
	dropOid hw.rpiwdog.armed_count
	runTool phase3-wdog.sh
	expectRc 1
	expectOut 'FAIL hw.rpiwdog.armed_count readable'
	expectClean
}

case_wdog_watchdogd_fails() {
	wdBase
	setFlag wdfail
	runTool phase3-wdog.sh
	expectRc 1
	expectOut 'FAIL watchdogd -t 8 starts'
	expectClean
}

case_wdog_no_pid() {
	wdBase
	setFlag wdnopid
	runTool phase3-wdog.sh
	expectRc 1
	expectOut 'FAIL watchdogd left a pid'
}

case_wdog_not_armed() {
	wdBase
	setFlag wdnoarm
	runTool phase3-wdog.sh
	expectRc 1
	expectOut 'FAIL watchdog armed'
	expectOut 'FAIL armed_count grew (0 -> 0)'
}

case_wdog_timeout_too_long() {
	wdBase
	setFlagTo wdvalue 20000
	runTool phase3-wdog.sh
	expectRc 1
	expectOut 'FAIL watchdog armed (timeout_ms 20000)'
}

case_wdog_timeout_unreadable_when_armed() {
	wdBase
	setSeq hw.rpiwdog.timeout_ms 0 8589 FAIL 0
	runTool phase3-wdog.sh
	expectRc 1
	expectOut 'FAIL watchdog armed'
	expectClean
}

case_wdog_not_disarmed() {
	wdBase
	setFlag wdnodisarm
	runTool phase3-wdog.sh
	expectRc 1
	expectOut 'FAIL watchdog disarmed after watchdogd stopped'
	expectOut 'FAIL rpiwdog unloads'
}

case_wdog_hang() {
	wdBase
	RPISOC_OWNER_PRESENT=1 runTool phase3-wdog.sh --hang
	expectRc 1
	expectOut 'HANG TEST'
	expectOut 'RESULT phase3-wdog pass=8 total=8 hang=pending'
	expectOut 'FAIL board reset within 1 s'
	expectResult $wdName "pass=9 total=10"
	expectClean
}
