#!/bin/sh
# Cases of tools/pwm-check.sh.  Sourced by test_tools.sh.

pwName=pwm-check
pwOid=dev.pwm.0
pwJump=dev.gpio.0.pin.17.function

# pwBase: node okay, the driver attached with mode 0, the jumper pin 17 a free
# input, gpiocount reading the three settings (frequency, duty).
pwBase() {
	echo okay >"$STUB_STATE/ofw.status"
	setOid $pwOid.freq 125000000
	setOid $pwOid.mode 0
	setOid $pwOid.period 10000
	setOid $pwOid.ratio 2500
	setSeq $pwOid.pwm_freq 1000 1000 1250
	setOid $pwJump input
	export RPISOC_OWNER_PRESENT=1
	setCounts "$(countLine 1000 25)" "$(countLine 1000 50)" "$(countLine 1250 75)"
}

# pwRun [ARG...]: pwm-check.sh with the jumper on pin 17.
pwRun() { runTool pwm-check.sh -j 17 "$@"; }

case_pw_pass() {
	pwBase
	pwRun
	expectRc 0
	expectResult $pwName "pass=16 total=16"
	expectOut "STEP node PASS node /soc/pwm@7e20c000 status 'okay'"
	expectOut 'STEP jumper PASS GPIO17 is an input and free'
	expectOut 'STEP freqA PASS expected=1000 measured=1000 errPct=0.0000'
	expectOut 'STEP freqC PASS expected=1250 measured=1250'
	expectOut 'STEP C-duty PASS expected=75.0000 measured=75 diffPoints=0.0000 tolPoints=2.0 min=20.000 max=30.000'
	expectOut 'jumper=17'
	expectCall 'gpiocount -c -f /dev/gpioc0 17'
	expectCall 'gpiocount -f /dev/gpioc0 -t 3 -e both 17'
	expectCall "sysctl $pwOid.period=800"
	expectOut 'STEP restore PASS mode back to 0'
	expectOut 'WARN kldunload of the PWM module writes CTL=0'
	expectCall "sysctl $pwOid.mode=1"
	expectCall 'kldunload bcm283x_pwm'
	expectClean
}

case_pw_module_order() {
	pwBase
	pwRun
	expect "the clock manager is left to the linker" sh -c \
	    "! grep -q 'kldload bcm283x_clkman' '$STUB_STATE/calls'"
	: >"$STUB_STATE/calls"
	pwBase
	RPISOC_PWM_MODULES="bcm283x_clkman bcm283x_pwm" pwRun
	expect "modules unloaded in reverse order" sh -c \
	    "grep '^kld' '$STUB_STATE/calls' | tr '\\n' ' ' | grep -q 'kldload bcm283x_clkman kldload bcm283x_pwm kldunload bcm283x_pwm kldunload bcm283x_clkman'"
}

case_pw_no_status_property() {
	pwBase
	: >"$STUB_STATE/ofw.status"
	pwRun
	expectRc 0
	expectOut "status 'none'"
}

case_pw_dry_run() {
	runTool pwm-check.sh -n -j 17
	expectRc 0
	expectOut '^DRY ofwdump -P status -S /soc/pwm@7e20c000'
	expectOut '^DRY sysctl -n dev.gpio.0.pin.17.function; gpiocount -c 17'
	expectOut 'dev.pwm.0.ratio=600 dev.pwm.0.mode=1'
	expectOut 'gpiocount -e both -t 3 17 (C)'
	expectOut 'WARNING: writes CTL=0'
	expectOut '^RESULT pwm-check pass=0 total=0 dryRun=1'
	expect "no stub called" sh -c "[ ! -s '$STUB_STATE/calls' ]"
	runTool pwm-check.sh -n
	expectRc 0
	expectOut '^DRY sysctl -n dev.gpio.0.pin.18.function   (must read alt\*, read only)'
	expectOut 'gpiocount -s -x <pwm_freq> -e both -t 3 18 (C)'
	expectOut 'dev.pwm.0.period=10000 dev.pwm.0.ratio=2500'
	expectNoOut 'gpiocount -c'
	RPISOC_PWM_PIN=12 runTool pwm-check.sh -n
	expectOut 'pin.12.function'
	RPISOC_PWM_PIN=x runTool pwm-check.sh -n
	expectRc 2
}

# --- no wire: the PWM pin sampled in place ---------------------------------

pwSamplePin=dev.gpio.0.pin.18.function

# pwSampleBase: as pwBase, the pwm pin on alt5, the settings of sampling.
pwSampleBase() {
	pwBase
	setOid $pwSamplePin alt5
	setSeq $pwOid.pwm_freq 100 400 1000
	setCounts "$(sampleLine 100 25)" "$(sampleLine 400 50)" "$(sampleLine 1000 75)"
}

# pwSampleRun [ARG...]: pwm-check.sh without -j.
pwSampleRun() { runTool pwm-check.sh "$@"; }

case_pw_sample_pass() {
	pwSampleBase
	pwSampleRun
	expectRc 0
	expectResult $pwName "pass=16 total=16"
	expectOut "STEP jumper PASS GPIO18 reads 'alt5'; sampled in place"
	expectOut 'STEP freqA PASS expected=100 measured=100 errPct=0.0000 tolPct=1.0 events=5000 usablePct=97.5 perHalf=42.0 boundPct=0.0123'
	expectOut 'STEP C-duty PASS expected=75.0000 measured=75 diffPoints=0.0000 tolPoints=2.0 min=20.000 max=30.000 usablePct=97.5'
	expectOut 'jumper=none samplePin=18'
	expectCall "sysctl $pwOid.period=10000"
	expectCall "sysctl $pwOid.ratio=2500"
	expectCall "sysctl $pwOid.period=1000"
	expectCall 'gpiocount -s -x 100 -f /dev/gpioc0 -t 3 -e both 18'
	expectCall 'gpiocount -s -x 400 -f /dev/gpioc0 -t 3 -e both 18'
	expectCall 'gpiocount -s -x 1000 -f /dev/gpioc0 -t 3 -e both 18'
	expect "no wire pin check" sh -c "! grep -q 'gpiocount -c' '$STUB_STATE/calls'"
	expectClean
}

case_pw_sample_pin_not_alternate() {
	pwSampleBase
	setOid $pwSamplePin input
	pwSampleRun
	expectRc 3
	expectOut "STEP jumper PASS stopped: GPIO18 function is 'input', not an alternate (PWM) function"
	expect "nothing loaded" sh -c "! grep -q '^kld' '$STUB_STATE/calls'"
	dropOid $pwSamplePin
	pwSampleRun
	expectRc 3
	expectOut "function is 'unreadable'"
	setOid dev.gpio.0.pin.12.function alt0
	RPISOC_PWM_PIN=12 pwSampleRun
	expectRc 0
	expectCall 'gpiocount -s -x 100 -f /dev/gpioc0 -t 3 -e both 12'
}

case_pw_sample_needs_owner() {
	pwSampleBase
	RPISOC_OWNER_PRESENT=0 pwSampleRun
	expectRc 2
	expectOut 'RPISOC_OWNER_PRESENT=1'
}

case_pw_sample_measurement_fails() {
	pwSampleBase
	setCounts 'gpiocount pin=18 mode=sample edge=both status=gaps samples=900 events=40 rising=20 falling=20 spanS=0.100000 freqHz=100.000 dropped=0' "$(sampleLine 400 50)" "$(sampleLine 1000 75)"
	pwSampleRun
	expectRc 1
	expectOut 'STEP freqA FAIL no valid measurement: gpiocount rc=1 status=gaps'
	expectOut 'STEP B-duty PASS'
	expectClean
}

case_pw_usage_owner_root() {
	runTool pwm-check.sh --bogus
	expectRc 2
	expectOut 'usage: pwm-check.sh \[-n\] \[-j PIN\]'
	runTool pwm-check.sh -j 17 extra
	expectRc 2
	runTool pwm-check.sh -j x
	expectRc 2
	expectOut "-j needs a pin number, got 'x'"
	RPISOC_PWM_TOL=x runTool pwm-check.sh -n
	expectRc 2
	RPISOC_PWM_DUTY_TOL=x runTool pwm-check.sh -n
	expectRc 2
	pwBase
	RPISOC_OWNER_PRESENT=0 pwRun
	expectRc 2
	expectOut 'RPISOC_OWNER_PRESENT=1'
	STUB_UID=4 pwRun
	expectRc 2
	expectOut 'must run as root'
}

case_pw_no_gpiocount() {
	pwBase
	mv "$work/bin/gpiocount" "$work/bin/gpiocount.off"
	RPISOC_GPIOCOUNT=/nonexistent pwRun
	mv "$work/bin/gpiocount.off" "$work/bin/gpiocount"
	expectRc 2
	expectOut 'make gpiocount'
}

case_pw_jumper_refused() {
	pwBase
	setOid $pwJump alt5
	pwRun
	expectRc 3
	expectOut "STEP jumper PASS stopped: GPIO17 function is 'alt5', not 'input'"
	expectOut 'outcome=stopped'
	expect "nothing loaded" sh -c "! grep -q '^kld' '$STUB_STATE/calls'"
	setOid $pwJump input
	setFlag gpiocount.checkfail
	pwRun
	expectRc 3
	expectOut 'stopped: gpiocount -c: gpiocount: pin refused'
	expect "nothing loaded" sh -c "! grep -q '^kld' '$STUB_STATE/calls'"
}

case_pw_node_missing() {
	pwBase
	rm -f "$STUB_STATE/ofw.status"
	pwRun
	expectRc 1
	expectOut 'STEP node FAIL no node at /soc/pwm@7e20c000'
	expect "nothing loaded" sh -c "! grep -q '^kld' '$STUB_STATE/calls'"
}

case_pw_node_disabled() {
	pwBase
	echo disabled >"$STUB_STATE/ofw.status"
	pwRun
	expectRc 3
	expectOut 'STEP node PASS stopped: the pwm node is disabled in the device tree'
	expectOut 'enable it with the board'
	expectOut 'outcome=stopped'
	expect "nothing loaded" sh -c "! grep -q '^kld' '$STUB_STATE/calls'"
	RPISOC_OWNER_PRESENT=0 pwRun
	expectRc 3
	expectOut 'outcome=stopped'
}

case_pw_node_override() {
	pwBase
	RPISOC_PWM_NODE=/soc/pwm@x pwRun
	expectCall 'ofwdump -P status -S /soc/pwm@x'
}

case_pw_module_load_fails() {
	pwBase
	markFail kfail load.bcm283x_pwm
	pwRun
	expectRc 1
	expectOut 'STEP load-bcm283x_pwm FAIL'
	expectClean
}

case_pw_not_attached() {
	pwBase
	dropOid $pwOid.freq
	pwRun
	expectRc 3
	expectOut 'STEP attach PASS stopped: no dev.pwm.0'
	expectClean
}

case_pw_mode_not_zero_at_attach() {
	pwBase
	setOid $pwOid.mode 1
	pwRun
	expectRc 1
	expectOut 'STEP attach FAIL'
}

case_pw_set_fails_mode_restored() {
	pwBase
	echo "sysctl: Invalid argument" >"$STUB_STATE/setfail/$pwOid.ratio"
	pwRun
	expectRc 1
	expectOut 'STEP setA FAIL'
	expectClean
}

case_pw_frequency_off() {
	pwBase
	setCounts "$(countLine 1100 25)" "$(countLine 1000 50)" "$(countLine 1250 75)"
	pwRun
	expectRc 1
	expectOut 'STEP freqA FAIL expected=1000 measured=1100 errPct=10.0000'
	expectOut 'STEP A-duty PASS'
}

case_pw_duty_off_and_boundary() {
	pwBase
	setCounts "$(countLine 1000 28)" "$(countLine 1000 50)" "$(countLine 1250 75)"
	pwRun
	expectRc 1
	expectOut 'STEP A-duty FAIL expected=25.0000 measured=28 diffPoints=3.0000 tolPoints=2.0'
	pwBase
	setCounts "$(countLine 1000 27)" "$(countLine 1000 50)" "$(countLine 1250 75)"
	pwRun
	expectRc 0
	expectOut 'STEP A-duty PASS expected=25.0000 measured=27 diffPoints=2.0000'
}

case_pw_measurement_fails() {
	pwBase
	setCounts 'gpiocount pin=17 edge=both status=overrun events=16383 rising=8192 falling=8191 spanS=3.000000 freqHz=2730.000 dropped=2' "$(countLine 1000 50)" "$(countLine 1250 75)"
	pwRun
	expectRc 1
	expectOut 'STEP freqA FAIL no valid measurement: gpiocount rc=1 status=overrun'
	expectOut 'STEP A-duty FAIL no valid measurement'
	expectOut 'STEP B-duty PASS'
	setCounts FAIL FAIL FAIL
	pwRun
	expectRc 1
	expectOut 'STEP freqC FAIL no valid measurement: gpiocount rc=1 status= gpiocount: read'
	expectClean
}

case_pw_no_duty_keys() {
	pwBase
	setCounts "$(countLine 1000)" "$(countLine 1000 50)" "$(countLine 1250 75)"
	pwRun
	expectRc 1
	expectOut 'STEP freqA PASS'
	expectOut 'STEP A-duty FAIL expected=25.0000 measured= '
}

case_pw_pwm_freq_unreadable() {
	pwBase
	rm -f "$STUB_STATE/seq/$pwOid.pwm_freq"
	pwRun
	expectRc 1
	expectOut 'STEP freqA FAIL expected=0 measured=1000'
}

case_pw_restore_fails() {
	pwBase
	setSeq $pwOid.mode 0 1
	pwRun
	expectRc 1
	expectOut 'STEP restore FAIL'
}

case_pw_unload_fails() {
	pwBase
	markFail kfail unload.bcm283x_pwm
	pwRun
	expectRc 1
	expectOut 'STEP unload-bcm283x_pwm FAIL'
}
