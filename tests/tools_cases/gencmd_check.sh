#!/bin/sh
# Cases of tools/gencmd-check.sh.  Sourced by test_tools.sh.

gcName=gencmd-check

# gcBase: a Pi 5 whose rpifreq has every node, plausible readings, a fan
# that runs and a clean dmesg.
gcBase() {
	mkdir -p "$STUB_STATE/kenv" "$STUB_STATE/val" "$STUB_STATE/loaded"
	echo "Raspberry Pi 5 Model B" >"$STUB_STATE/kenv/smbios.system.product"
	v=$STUB_STATE/val
	echo 00d04170 >"$v/dev.rpifreq.0.board.revision"
	echo 100000001234abcd >"$v/dev.rpifreq.0.board.serial"
	echo 02:00:5e:10:ff:0a >"$v/dev.rpifreq.0.board.mac"
	echo 00000000 00000000 00000000 00000000 00000000 00000000 00000000 \
	    00000000 >"$v/dev.rpifreq.0.board.customer_otp"
	echo 0 >"$v/dev.rpifreq.0.throttled.raw"
	echo 50.1C >"$v/dev.rpifreq.0.pmic.temperature"
	echo 3312 >"$v/dev.rpifreq.0.pmic.volts.3V3_SYS"
	echo 4965 >"$v/dev.rpifreq.0.pmic.volts.EXT5V"
	echo 93 >"$v/dev.rpifreq.0.pmic.amps.3V3_SYS"
	echo 2400 >"$v/dev.cpu.0.freq"
	echo 3500 >"$v/dev.rp1fan.0.rpm"
	echo 3230 >"$v/dev.soc.temperature"
	echo 'rpifreq0: firmware route: mailbox' >"$STUB_STATE/dmesg.out"
	export RPISOC_GENCMD_LOOPS=3 RPISOC_GENCMD_CYCLES=2
}

case_gc_pass() {
	gcBase
	RPISOC_SOC_TEMP_OID=dev.soc.temperature runTool gencmd-check.sh
	expectRc 0
	expectResult $gcName "pass=12 total=12"
	expectOut 'STEP identity PASS'
	expectOut 'pmic temperature 3233 decikelvin'
	expectNoOut 1234abcd
	expectOut 'STEP nodes PASS 5 nodes, 3 rails'
	expectOut 'STEP rails PASS 3 rails'
	expectOut 'STEP loop PASS 3 of 3 rounds'
	expectOut 'STEP cycles PASS'
	expectOut 'STEP fan PASS rpm before=3500 after=3500'
	expectClean
}

case_gc_not_a_pi5() {
	gcBase
	echo "Raspberry Pi 4 Model B" >"$STUB_STATE/kenv/smbios.system.product"
	runTool gencmd-check.sh
	expectRc 2
	expectOut 'this is not a Raspberry Pi 5 Model B'
	expect "rpifreq not loaded" sh -c "! grep -q '^kldload' '$STUB_STATE/calls'"
}

case_gc_dry_run_and_usage() {
	runTool gencmd-check.sh -n
	expectRc 0
	expectOut '^RESULT gencmd-check pass=0 total=0 dryRun=1'
	expect "no stub called" sh -c "[ ! -s '$STUB_STATE/calls' ]"
	runTool gencmd-check.sh --bogus
	expectRc 2
	expectOut 'usage: gencmd-check.sh'
	runTool gencmd-check.sh extra
	expectRc 2
	gcBase
	RPISOC_GENCMD_LOOPS=0 runTool gencmd-check.sh
	expectRc 2
	STUB_UID=4 runTool gencmd-check.sh
	expectRc 2
	expectOut 'must run as root'
}

case_gc_load_fails_or_already_loaded() {
	gcBase
	mkdir -p "$STUB_STATE/kfail"
	: >"$STUB_STATE/kfail/load.rpifreq"
	runTool gencmd-check.sh
	expectRc 1
	expectOut 'STEP load FAIL'
	rm -f "$STUB_STATE/kfail/load.rpifreq"
	touch "$STUB_STATE/loaded/rpifreq"
	runTool gencmd-check.sh
	expectRc 1
	expectOut 'rpifreq is already loaded'
}

case_gc_no_nodes() {
	gcBase
	rm -f "$STUB_STATE"/val/dev.rpifreq.0.pmic.*
	runTool gencmd-check.sh
	expectRc 1
	expectOut 'STEP nodes FAIL 1 nodes, 0 rails'
	expectOut 'STEP rails FAIL'
}

case_gc_implausible_readings() {
	gcBase
	echo 1048576 >"$STUB_STATE/val/dev.rpifreq.0.throttled.raw"
	echo 4000 >"$STUB_STATE/val/dev.rpifreq.0.pmic.temperature"
	echo 3700 >"$STUB_STATE/val/dev.rpifreq.0.pmic.volts.3V3_SYS"
	runTool gencmd-check.sh
	expectRc 1
	expectOut 'STEP throttled FAIL'
	expectOut 'STEP pmic-temp FAIL'
	expectOut 'STEP rails FAIL'
	gcBase
	echo 5600 >"$STUB_STATE/val/dev.rpifreq.0.pmic.volts.EXT5V"
	runTool gencmd-check.sh
	expectOut 'STEP rails FAIL'
	gcBase
	echo 7000 >"$STUB_STATE/val/dev.rpifreq.0.pmic.volts.EXT5V"
	runTool gencmd-check.sh
	expectOut 'STEP rails FAIL'
}

case_gc_identity_malformed() {
	gcBase
	echo 02:00:5e >"$STUB_STATE/val/dev.rpifreq.0.board.mac"
	runTool gencmd-check.sh
	expectRc 1
	expectOut 'STEP identity FAIL'
	expectOut 'board.mac missing or malformed'
	gcBase
	rm -f "$STUB_STATE/val/dev.rpifreq.0.board.customer_otp"
	runTool gencmd-check.sh
	expectOut 'board.customer_otp missing or malformed'
}

case_gc_temp_far_from_soc() {
	gcBase
	echo 3532 >"$STUB_STATE/val/dev.soc.temperature"
	RPISOC_SOC_TEMP_OID=dev.soc.temperature runTool gencmd-check.sh
	expectOut 'STEP pmic-temp FAIL'
	RPISOC_GENCMD_TEMP_TOL=400 RPISOC_SOC_TEMP_OID=dev.soc.temperature \
	    runTool gencmd-check.sh
	expectOut 'STEP pmic-temp PASS'
	RPISOC_SOC_TEMP_OID=dev.no.such runTool gencmd-check.sh
	expectOut 'STEP pmic-temp FAIL'
}

case_gc_read_and_cpufreq_failures() {
	gcBase
	mkdir -p "$STUB_STATE/fail"
	: >"$STUB_STATE/fail/dev.rpifreq.0.pmic.amps.3V3_SYS"
	runTool gencmd-check.sh
	expectRc 1
	expectOut 'cannot read dev.rpifreq.0.pmic.amps.3V3_SYS'
	expectOut 'STEP loop FAIL 1 of 3 rounds'
	rm -f "$STUB_STATE/fail/dev.rpifreq.0.pmic.amps.3V3_SYS"
	: >"$STUB_STATE/fail/dev.cpu.0.freq"
	runTool gencmd-check.sh
	expectOut 'dev.cpu.0.freq does not answer'
}

case_gc_dmesg_and_fan() {
	gcBase
	echo 'rpifreq0: mbox timeout waiting' >"$STUB_STATE/dmesg.after"
	runTool gencmd-check.sh
	expectRc 1
	expectOut 'STEP dmesg FAIL new error lines'
	gcBase
	rm -f "$STUB_STATE/dmesg.after"
	echo 0 >"$STUB_STATE/val/dev.rp1fan.0.rpm"
	runTool gencmd-check.sh
	expectRc 1
	expectOut 'STEP fan FAIL rpm before=0 after=0'
	RPISOC_FAN_OID=dev.no.such runTool gencmd-check.sh
	expectOut 'STEP fan FAIL rpm before=0'
}
