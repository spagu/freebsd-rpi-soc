#!/bin/sh
# Cases of tools/pwm-check.sh.  Sourced by test_tools.sh.

pwName=pwm-check
pwOid=dev.pwm.0

# pwBase: node okay, the driver attached with mode 0, the three counter
# readings (frequency, duty) given.
pwBase() {
	echo okay >"$STUB_STATE/ofw.status"
	setOid $pwOid.freq 125000000
	setOid $pwOid.mode 0
	setOid $pwOid.period 10000
	setOid $pwOid.ratio 2500
	setSeq $pwOid.pwm_freq 1000 1000 10000
	export RPISOC_OWNER_PRESENT=1
	export RPISOC_READINGS="1000 25 1000 50 10000 75"
}

case_pw_pass() {
	pwBase
	runTool pwm-check.sh
	expectRc 0
	expectResult $pwName "pass=17 total=17"
	expectOut "STEP node PASS node /soc/pwm@7e20c000 status 'okay'"
	expectOut 'STEP freqA PASS expected=1000 measured=1000 errPct=0.0000'
	expectOut 'STEP C-duty PASS expected=75.0000 measured=75'
	expectOut 'STEP restore PASS mode back to 0'
	expectOut 'WARN kldunload of the PWM module writes CTL=0'
	expectCall "sysctl $pwOid.mode=1"
	expectCall 'kldunload bcm283x_pwm'
	expectClean
}

case_pw_module_order() {
	pwBase
	runTool pwm-check.sh
	expect "clkman loaded before pwm" sh -c \
	    "grep '^kld' '$STUB_STATE/calls' | tr '\\n' ' ' | grep -q 'kldload bcm283x_clkman kldload bcm283x_pwm kldunload bcm283x_pwm kldunload bcm283x_clkman'"
}

case_pw_no_status_property() {
	pwBase
	: >"$STUB_STATE/ofw.status"
	runTool pwm-check.sh
	expectRc 0
	expectOut "status 'none'"
}

case_pw_dry_run() {
	runTool pwm-check.sh -n
	expectRc 0
	expectOut '^DRY ofwdump -P status /soc/pwm@7e20c000'
	expectOut 'dev.pwm.0.ratio=750 dev.pwm.0.mode=1'
	expectOut 'WARNING: writes CTL=0'
	expectOut '^RESULT pwm-check pass=0 total=0 dryRun=1'
	expect "no stub called" sh -c "[ ! -s '$STUB_STATE/calls' ]"
}

case_pw_usage_owner_root() {
	runTool pwm-check.sh --bogus
	expectRc 2
	expectOut 'usage: pwm-check.sh \[-n\]'
	RPISOC_PWM_TOL=x runTool pwm-check.sh -n
	expectRc 2
	pwBase
	RPISOC_OWNER_PRESENT=0 runTool pwm-check.sh
	expectRc 2
	expectOut 'RPISOC_OWNER_PRESENT=1'
	STUB_UID=4 runTool pwm-check.sh
	expectRc 2
	expectOut 'must run as root'
}

case_pw_node_missing() {
	pwBase
	rm -f "$STUB_STATE/ofw.status"
	runTool pwm-check.sh
	expectRc 1
	expectOut 'STEP node FAIL no node at /soc/pwm@7e20c000'
	expect "nothing loaded" sh -c "! grep -q '^kld' '$STUB_STATE/calls'"
}

case_pw_node_disabled() {
	pwBase
	echo disabled >"$STUB_STATE/ofw.status"
	runTool pwm-check.sh
	expectRc 3
	expectOut 'STEP node PASS stopped: the pwm node is disabled in the device tree'
	expectOut 'enable it with the board'
	expectOut 'outcome=stopped'
	expect "nothing loaded" sh -c "! grep -q '^kld' '$STUB_STATE/calls'"
	RPISOC_OWNER_PRESENT=0 runTool pwm-check.sh
	expectRc 3
	expectOut 'outcome=stopped'
}

case_pw_node_override() {
	pwBase
	RPISOC_PWM_NODE=/soc/pwm@x runTool pwm-check.sh
	expectCall 'ofwdump -P status /soc/pwm@x'
}

case_pw_module_load_fails() {
	pwBase
	markFail kfail load.bcm283x_pwm
	runTool pwm-check.sh
	expectRc 1
	expectOut 'STEP load-bcm283x_pwm FAIL'
	expectClean
}

case_pw_not_attached() {
	pwBase
	dropOid $pwOid.freq
	runTool pwm-check.sh
	expectRc 3
	expectOut 'STEP attach PASS stopped: no dev.pwm.0'
	expectClean
}

case_pw_mode_not_zero_at_attach() {
	pwBase
	setOid $pwOid.mode 1
	runTool pwm-check.sh
	expectRc 1
	expectOut 'STEP attach FAIL'
}

case_pw_set_fails_mode_restored() {
	pwBase
	echo "sysctl: Invalid argument" >"$STUB_STATE/setfail/$pwOid.ratio"
	runTool pwm-check.sh
	expectRc 1
	expectOut 'STEP setA FAIL'
	expectClean
}

case_pw_frequency_off() {
	pwBase
	RPISOC_READINGS="1100 25 1000 50 10000 75" runTool pwm-check.sh
	expectRc 1
	expectOut 'STEP freqA FAIL expected=1000 measured=1100 errPct=10.0000'
	expectOut 'STEP A-duty PASS'
}

case_pw_duty_off_and_boundary() {
	pwBase
	RPISOC_READINGS="1000 28 1000 50 10000 75" runTool pwm-check.sh
	expectRc 1
	expectOut 'STEP A-duty FAIL expected=25.0000 measured=28 diffPoints=3.0000 tolPoints=2.0'
	pwBase
	RPISOC_READINGS="1000 27 1000 50 10000 75" runTool pwm-check.sh
	expectRc 0
	expectOut 'STEP A-duty PASS expected=25.0000 measured=27 diffPoints=2.0000'
}

case_pw_no_reading() {
	pwBase
	RPISOC_READINGS="" runTool pwm-check.sh
	expectRc 1
	expectOut 'STEP freqA FAIL no usable reading'
	expectOut 'STEP C-duty FAIL no usable reading'
	RPISOC_READINGS="1000 x" runTool pwm-check.sh
	expectOut 'STEP A-duty FAIL no usable reading'
}

case_pw_pwm_freq_unreadable() {
	pwBase
	rm -f "$STUB_STATE/seq/$pwOid.pwm_freq"
	runTool pwm-check.sh
	expectRc 1
	expectOut 'STEP freqA FAIL no usable reading\|STEP freqA FAIL expected=0'
}

case_pw_restore_fails() {
	pwBase
	setSeq $pwOid.mode 0 1
	runTool pwm-check.sh
	expectRc 1
	expectOut 'STEP restore FAIL'
}

case_pw_unload_fails() {
	pwBase
	markFail kfail unload.bcm283x_pwm
	runTool pwm-check.sh
	expectRc 1
	expectOut 'STEP unload-bcm283x_pwm FAIL'
}
