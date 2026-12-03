#!/bin/sh
# Cases of tools/phase1-temp-vs-fan.sh.  Sourced by test_tools.sh.

loadCount() { grep -c "^kldload" "$STUB_STATE/calls"; }

p1Base() {
	markLoaded rp1fan
	setOid hw.rp1fan.temp 50000
	setOid hw.rp1fan.rpm 3000
	setOid hw.rp1fan.speed 75
	setSeq hw.rp1fan.temp 50000 51400 52000 52600 54200
	setSeq hw.rpitemp.temperature 50.0C 51.0C 52.0C 53.0C 54.0C
	setOid hw.rpitemp.temperature 50.0C
	export RPISOC_SAMPLES=4 RPISOC_CYCLES=3 RPISOC_SAMPLE_DELAY=0 RPISOC_CYCLE_DELAY=0
}

p1Name=phase1-temp-vs-fan

case_p1_pass() {
	p1Base
	runTool phase1-temp-vs-fan.sh
	expectRc 0
	expectResult $p1Name "pass=11 total=11"
	expectOut 'samples=4 errors=0'
	expectOut 'dMaxAbs=0.400'
	expectOut 'corr=0.96'
	expectOut 'cycles=3'
	expectOut 'fan oids: temp=hw.rp1fan.temp rpm=hw.rp1fan.rpm speed=hw.rp1fan.speed'
	expectClean
	expect "loaded once and 3 cycles" test "$(loadCount)" -eq 4
	expect "rp1fan never unloaded" sh -c "! grep -q 'kldunload rp1fan' '$STUB_STATE/calls'"
}

case_p1_usage() {
	p1Base
	RPISOC_SAMPLES=abc runTool phase1-temp-vs-fan.sh
	expectRc 2
	expectOut 'RPISOC_SAMPLES must be a positive integer'
}

case_p1_usage_cycles() {
	p1Base
	RPISOC_CYCLES=0 runTool phase1-temp-vs-fan.sh
	expectRc 2
}

case_p1_usage_tolerance() {
	p1Base
	RPISOC_TOLERANCE=x runTool phase1-temp-vs-fan.sh
	expectRc 2
	expectOut 'RPISOC_TOLERANCE must be a number'
}

case_p1_notroot() {
	p1Base
	STUB_UID=1000 runTool phase1-temp-vs-fan.sh
	expectRc 2
	expectOut 'must run as root'
	expectResult $p1Name "pass=0 total=0"
	expectOut 'aborted=1'
}

case_p1_mktemp_fail() {
	STUB_MKTEMP_FAIL=1 runTool phase1-temp-vs-fan.sh
	expectRc 2
	expectOut 'cannot create a scratch directory'
}

case_p1_rp1fan_missing() {
	p1Base
	rm -rf "$STUB_STATE/loaded/rp1fan"
	runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectResult $p1Name "pass=1 total=2"
	expectOut 'FAIL rp1fan is loaded'
}

case_p1_no_fan_temp_oid() {
	p1Base
	dropOid hw.rp1fan.temp
	rm -f "$STUB_STATE/seq/hw.rp1fan.temp"
	runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'FAIL fan temperature oid found'
}

case_p1_oid_overrides() {
	p1Base
	for f in temp rpm speed; do rm -f "$STUB_STATE/val/hw.rp1fan.$f" "$STUB_STATE/seq/hw.rp1fan.$f"; done
	setOid x.fan.t 50000
	setOid x.fan.r 100
	setOid x.fan.s 0
	RPISOC_TOLERANCE=5 RPISOC_FAN_TEMP_OID=x.fan.t RPISOC_FAN_RPM_OID=x.fan.r \
	    RPISOC_FAN_SPEED_OID=x.fan.s runTool phase1-temp-vs-fan.sh
	expectRc 0
	expectOut 'fan oids: temp=x.fan.t rpm=x.fan.r speed=x.fan.s'
	expectResult $p1Name "pass=11 total=11"
}

case_p1_fan_stopped() {
	p1Base
	setOid hw.rp1fan.rpm 0
	setOid hw.rp1fan.speed 0
	runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'FAIL fan healthy before'
	expectClean
}

case_p1_fan_stopped_allowed() {
	p1Base
	setOid hw.rp1fan.rpm 0
	setOid hw.rp1fan.speed 0
	RPISOC_FAN_REQUIRE_RUNNING=0 runTool phase1-temp-vs-fan.sh
	expectRc 0
	expectResult $p1Name "pass=11 total=11"
}

case_p1_fan_speed_only() {
	p1Base
	dropOid hw.rp1fan.rpm
	runTool phase1-temp-vs-fan.sh
	expectRc 0
	expectOut 'rpm= speed=hw.rp1fan.speed'
}

case_p1_fan_rpm_zero_speed_on() {
	p1Base
	setOid hw.rp1fan.rpm 0
	runTool phase1-temp-vs-fan.sh
	expectRc 0
}

case_p1_fan_temp_unreadable() {
	p1Base
	rm -f "$STUB_STATE/seq/hw.rp1fan.temp"
	markFail fail hw.rp1fan.temp
	runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'FAIL fan healthy before'
}

case_p1_rpitemp_already_loaded() {
	p1Base
	markLoaded rpitemp
	runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'rpitemp is already loaded'
	expectOut 'FAIL rpitemp loads beside rp1fan'
	expect "pre-loaded module is left alone" sh -c "! grep -q kldunload '$STUB_STATE/calls'"
}

case_p1_rpitemp_load_fails() {
	p1Base
	markFail kfail load.rpitemp
	runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'FAIL rpitemp loads beside rp1fan'
}

case_p1_temperature_unreadable() {
	p1Base
	rm -f "$STUB_STATE/seq/hw.rpitemp.temperature" "$STUB_STATE/val/hw.rpitemp.temperature"
	runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'FAIL hw.rpitemp.temperature readable'
	expectClean
}

case_p1_sample_errors() {
	p1Base
	setSeq hw.rpitemp.temperature 50.0C FAIL FAIL 51.0C 52.0C
	RPISOC_MAX_ERRORS=1 runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'FAIL unreadable rounds <= 1 (2)'
}

case_p1_no_samples() {
	p1Base
	setSeq hw.rpitemp.temperature 50.0C FAIL
	RPISOC_SAMPLES=1 runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'FAIL max |rpitemp - fan| <= 4.0 C (na)'
	expectOut 'samples=0'
}

case_p1_tolerance() {
	p1Base
	RPISOC_TOLERANCE=0.1 runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'FAIL max |rpitemp - fan| <= 0.1 C'
}

case_p1_tolerance_boundary() {
	p1Base
	RPISOC_TOLERANCE=0.4 runTool phase1-temp-vs-fan.sh
	expectRc 0
}

case_p1_cycle_unload_fails() {
	p1Base
	markFail kfail unload.rpitemp
	runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'cycle 1 of 3: rpitemp unload'
	expectOut 'FAIL 3 unload/load cycles with the fan healthy'
	expectOut 'FAIL everything restored'
}

case_p1_cycle_load_fails() {
	p1Base
	failNthLoad rpitemp 2
	runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'cycle 1 of 3: rpitemp load'
}

case_p1_cycle_hook_fails() {
	p1Base
	dropOid hw.rp1fan.speed
	setSeq hw.rp1fan.rpm 3000 3000 0
	runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'cycle 2 of 3: fanHealthy'
}

case_p1_temperature_lost_after_cycles() {
	p1Base
	setSeq hw.rpitemp.temperature 50.0C 50.0C FAIL
	RPISOC_SAMPLES=1 RPISOC_CYCLES=1 runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'FAIL hw.rpitemp.temperature readable after cycles'
	expectClean
}

case_p1_fan_lost_after() {
	p1Base
	dropOid hw.rp1fan.speed
	setSeq hw.rp1fan.rpm 3000 3000 0
	RPISOC_CYCLES=1 runTool phase1-temp-vs-fan.sh
	expectRc 1
	expectOut 'FAIL fan healthy after'
}

case_p1_term_signal_cleans_up() {
	p1Base
	# a hang in the sample loop is cut short by TERM; the trap unloads
	PATH="$work/bin:$PATH" STUB_REALSLEEP=1 RPISOC_SAMPLES=100000 \
	    sh "$tools/phase1-temp-vs-fan.sh" >"$work/out" 2>&1 &
	pid=$!
	/bin/sleep 1
	kill -TERM "$pid"
	wait "$pid"
	rc=$?
	expectRc 143
	expectOut 'unloaded rpitemp'
	expectOut 'aborted=1'
	expectClean
}
