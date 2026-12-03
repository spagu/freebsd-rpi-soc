#!/bin/sh
# Cases of tools/phase2-freq.sh.  Sourced by test_tools.sh.

p2Name=phase2-freq

p2Base() {
	setOid dev.cpu.0.freq_levels "2400/-1 2000/-1 1500/-1"
	setOid dev.cpu.0.freq 2400
	setOid hw.rpitemp.temperature 50.0C
	setOid hw.ncpu 2
	setFlagTo powerd.target 2400
	export RPISOC_SETTLE=1 RPISOC_BENCH_ITERS=10 RPISOC_POWERD_WAIT=1
	export RPISOC_LOADCMD=busy
}

freqIs() { grep -qx "$1" "$STUB_STATE/val/dev.cpu.0.freq"; }

case_p2_pass() {
	p2Base
	runTool phase2-freq.sh
	expectRc 0
	expectResult $p2Name "pass=9 total=9"
	expectOut 'LEVEL mhz=2400 readback=2400 tempC=50.000 rate=5'
	expectOut 'LEVEL mhz=1500 readback=1500'
	expectOut 'levels=3'
	expect "original frequency back" freqIs 2400
	expect "set each level" sh -c "grep -c '^sysctl dev.cpu.0.freq=' '$STUB_STATE/calls' | grep -qx 4"
	expectClean
	expect "powerd untouched" sh -c "! grep -q '^service powerd onestop\\|^powerd' '$STUB_STATE/calls'"
}

case_p2_usage() {
	runTool phase2-freq.sh --nope
	expectRc 2
	expectOut 'usage: phase2-freq.sh'
}

case_p2_usage_iters() {
	p2Base
	RPISOC_BENCH_ITERS=0 runTool phase2-freq.sh
	expectRc 2
}

case_p2_usage_margin() {
	p2Base
	RPISOC_BENCH_MARGIN=fast runTool phase2-freq.sh
	expectRc 2
}

case_p2_notroot() {
	p2Base
	STUB_UID=7 runTool phase2-freq.sh
	expectRc 2
	expectOut 'must run as root'
}

case_p2_rpifreq_load_fails() {
	p2Base
	markFail kfail load.rpifreq
	runTool phase2-freq.sh
	expectRc 1
	expectOut 'FAIL rpifreq loads'
}

case_p2_rpitemp_beside_fails() {
	p2Base
	markFail kfail load.rpitemp
	runTool phase2-freq.sh
	expectRc 1
	expectOut 'FAIL rpitemp loads beside rpifreq'
	expectClean
}

case_p2_no_levels() {
	p2Base
	dropOid dev.cpu.0.freq_levels
	runTool phase2-freq.sh
	expectRc 1
	expectOut 'FAIL freq_levels lists at least one level'
	expectClean
}

case_p2_freq_unreadable() {
	p2Base
	dropOid dev.cpu.0.freq
	runTool phase2-freq.sh
	expectRc 1
	expectOut 'FAIL dev.cpu.0.freq readable'
}

case_p2_powerd_stopped_and_restarted() {
	p2Base
	setFlag powerd.running
	runTool phase2-freq.sh
	expectRc 0
	expectCall 'service powerd onestop'
	expectCall 'service powerd onestart'
	expect "powerd running again" test -f "$STUB_STATE/powerd.running"
}

case_p2_set_refused() {
	p2Base
	markFail setfail dev.cpu.0.freq
	runTool phase2-freq.sh
	expectRc 1
	expectOut 'FAIL every level accepted (3 refused of 3)'
}

case_p2_readback_differs() {
	p2Base
	markFail noset dev.cpu.0.freq
	runTool phase2-freq.sh
	expectRc 1
	expectOut 'FAIL every readback equals the level (2 differ)'
	expect "restore attempt did not break" freqIs 2400
}

case_p2_slower_at_top() {
	p2Base
	RPISOC_BENCH_MARGIN=2 runTool phase2-freq.sh
	expectRc 1
	expectOut 'FAIL rate at highest level'
}

case_p2_single_level() {
	p2Base
	setOid dev.cpu.0.freq_levels "2400/-1"
	runTool phase2-freq.sh
	expectRc 0
	expectResult $p2Name "pass=8 total=8"
}

case_p2_no_temperature() {
	p2Base
	dropOid hw.rpitemp.temperature
	runTool phase2-freq.sh
	expectRc 0
	expectOut 'tempC=na'
}

case_p2_readback_unreadable() {
	p2Base
	setOid dev.cpu.0.freq_levels "2400/-1"
	setSeq dev.cpu.0.freq 2400 FAIL 2400
	runTool phase2-freq.sh
	expectRc 1
	expectOut 'readback=na'
}

case_p2_restore_unreadable() {
	p2Base
	setOid dev.cpu.0.freq_levels "2400/-1"
	setSeq dev.cpu.0.freq 2400 2400 FAIL
	runTool phase2-freq.sh
	expectRc 1
	expectOut 'FAIL original frequency restored (na, was 2400)'
}

case_p2_powerd_raises_clock() {
	p2Base
	runTool phase2-freq.sh --powerd
	expectRc 0
	expectResult $p2Name "pass=10 total=10"
	expectOut 'powerd under load: 2400 MHz, lowest 1500 MHz'
	expectOut 'powerdMhz=2400'
	expectCall 'powerd -P .* -a hiadaptive -n hiadaptive'
	expect "original frequency back" freqIs 2400
	/bin/sleep 0.4
	expect "powerd told to stop" test -s "$STUB_STATE/powerd.terms"
	expect "both load workers told to stop" test "$(wc -l <"$STUB_STATE/busy.terms")" -eq 2
}

case_p2_powerd_does_not_raise() {
	p2Base
	setFlag powerdnoraise
	runTool phase2-freq.sh --powerd
	expectRc 1
	expectOut 'FAIL powerd raised the clock under load (1500 > 1500)'
}

case_p2_powerd_one_cpu() {
	p2Base
	dropOid hw.ncpu
	runTool phase2-freq.sh --powerd
	expectRc 0
}
