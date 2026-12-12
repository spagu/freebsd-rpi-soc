#!/bin/sh
# Cases of tools/clk-pin.sh.  Sourced by test_tools.sh.

ckName=clk-pin
ckGp=dev.rpiclk.0.gp0
ckPin=dev.gpio.0.pin.4.function
ckJump=dev.gpio.0.pin.17.function

# ckBase: GP0 stopped, GPIO4 an input, the jumper pin 17 a free input, the
# unload writes GP0 back as found; gpiocount reads the two computed rates.
# Every run needs -j 17: ckRun.
ckBase() {
	setOid $ckGp.enable 0
	setOid $ckGp.source gnd
	setOid $ckGp.mash 0
	setOid $ckGp.rate 0
	setOid $ckGp.busy 0
	setOid $ckPin input
	setOid $ckJump input
	mkdir -p "$STUB_STATE/restore.rpiclk"
	echo gnd >"$STUB_STATE/restore.rpiclk/$ckGp.source"
	echo 0 >"$STUB_STATE/restore.rpiclk/$ckGp.mash"
	echo 0 >"$STUB_STATE/restore.rpiclk/$ckGp.enable"
	export RPISOC_OWNER_PRESENT=1
	setCounts "$(countLine 5000)" "$(countLine 6172)"
}

# ckRun [ARG...]: clk-pin.sh with the jumper on pin 17.
ckRun() { runTool clk-pin.sh -j 17 "$@"; }

case_ck_pass() {
	ckBase
	ckRun
	expectRc 0
	expectResult $ckName "pass=18 total=18"
	expectOut 'STEP jumper PASS GPIO17 is an input and free'
	expectOut 'STEP counter1 PASS expected=5000 measured=5000 errPct=0.0000 tolPct=0.1 events=15000'
	expectOut 'STEP counter2 PASS expected=6172 measured=6172'
	expectOut 'computed rate 6172 Hz (requested 6172, MASH 1)'
	expectOut 'lowRate=5000 fracRate=6172 jumper=17'
	expectOut 'STEP asFound PASS'
	expectCall "sysctl $ckPin=alt0"
	expectCall "sysctl $ckPin=input"
	expectCall 'gpiocount -c -f /dev/gpioc0 17'
	expectCall 'gpiocount -f /dev/gpioc0 -t 3 -e rising 17'
	expectCall 'kenv -u hw.rpiclk.allow_control'
	expectClean
}

case_ck_dry_run() {
	runTool clk-pin.sh -n -j 17
	expectRc 0
	expectOut "^DRY sysctl $ckPin=alt0"
	expectOut '^DRY sysctl -n dev.gpio.0.pin.17.function; gpiocount -c 17'
	expectOut 'gpiocount -e rising -t 3 17'
	expectOut '^RESULT clk-pin pass=0 total=0 dryRun=1'
	expect "no stub called" sh -c "[ ! -s '$STUB_STATE/calls' ]"
	runTool clk-pin.sh -n
	expectRc 0
	expectOut '^DRY sysctl dev.gpio.0.pin.4.function=alt0'
	expectOut 'gpiocount -s -x <rate above> -e rising -t 3 4   (samples GPIO4 itself, no wire)'
	expectNoOut 'gpiocount -c'
	expectOut '^RESULT clk-pin pass=0 total=0 dryRun=1'
}

# --- no wire: GPIO4 sampled in place ---------------------------------------

# ckSampleRun [ARG...]: clk-pin.sh without -j.
ckSampleRun() { runTool clk-pin.sh "$@"; }

ckSampleBase() {
	ckBase
	setCounts "$(sampleLine 5000)" "$(sampleLine 6172)"
}

case_ck_sample_pass() {
	ckSampleBase
	ckSampleRun
	expectRc 0
	expectResult $ckName "pass=17 total=17"
	expectNoOut 'STEP jumper'
	expectOut 'STEP counter1 PASS expected=5000 measured=5000 errPct=0.0000 tolPct=0.5 events=15000 usablePct=97.5 perHalf=42.0 boundPct=0.0123'
	expectOut 'STEP counter2 PASS expected=6172 measured=6172'
	expectOut 'lowRate=5000 fracRate=6172 jumper=none'
	expectCall 'gpiocount -s -x 5000 -f /dev/gpioc0 -t 3 -e rising 4'
	expectCall 'gpiocount -s -x 6172 -f /dev/gpioc0 -t 3 -e rising 4'
	expect "no pin check, no wire" sh -c "! grep -q 'gpiocount -c' '$STUB_STATE/calls'"
	expectCall "sysctl $ckPin=alt0"
	expectCall "sysctl $ckPin=input"
	expectClean
}

case_ck_sample_needs_owner() {
	ckSampleBase
	RPISOC_OWNER_PRESENT=0 ckSampleRun
	expectRc 2
	expectOut 'GPIO4 (header pin 7) is driven by the clock: set RPISOC_OWNER_PRESENT=1'
	expect "nothing changed" sh -c "! grep -q '^kenv\|^kld' '$STUB_STATE/calls'"
}

case_ck_sample_tolerance() {
	ckSampleBase
	setCounts "$(sampleLine 5020)" "$(sampleLine 6172)"
	ckSampleRun
	expectRc 0
	expectOut 'errPct=0.4000 tolPct=0.5'
	setCounts "$(sampleLine 5030)" "$(sampleLine 6172)"
	ckSampleRun
	expectRc 1
	expectOut 'STEP counter1 FAIL expected=5000 measured=5030 errPct=0.6000 tolPct=0.5'
	RPISOC_CLK_TOL=1 ckSampleRun
	expectRc 0
}

case_ck_sample_too_slow() {
	ckSampleBase
	setCounts 'gpiocount pin=4 mode=sample edge=rising status=lowRate samples=900 events=3 rising=2 falling=1 spanS=0.001 freqHz=na dropped=0' "$(sampleLine 6172)"
	ckSampleRun
	expectRc 1
	expectOut 'STEP counter1 FAIL no valid measurement: gpiocount rc=1 status=lowRate'
	expectOut 'STEP counter2 PASS'
	expectClean
}

case_ck_usage() {
	runTool clk-pin.sh --bogus
	expectRc 2
	expectOut 'usage: clk-pin.sh \[-n\] \[-j PIN\]'
	runTool clk-pin.sh -j 17 extra
	expectRc 2
	runTool clk-pin.sh -j x
	expectRc 2
	expectOut "-j needs a pin number, got 'x'"
	runTool clk-pin.sh -j 4
	expectRc 2
	expectOut 'GPCLK0 output itself'
	RPISOC_CLK_TOL=x runTool clk-pin.sh -n
	expectRc 2
	RPISOC_CLK_RATE=x runTool clk-pin.sh -n
	expectRc 2
	RPISOC_CLK_FRAC_RATE=25000001 runTool clk-pin.sh -n
	expectRc 2
	expectOut 'at most 25000000'
	RPISOC_CLK_FRAC_RATE=y runTool clk-pin.sh -n
	expectRc 2
}

case_ck_needs_owner_and_root() {
	ckBase
	RPISOC_OWNER_PRESENT=0 ckRun
	expectRc 2
	expectOut 'RPISOC_OWNER_PRESENT=1'
	STUB_UID=4 ckRun
	expectRc 2
	expectOut 'must run as root'
}

case_ck_no_gpiocount() {
	ckBase
	mv "$work/bin/gpiocount" "$work/bin/gpiocount.off"
	RPISOC_GPIOCOUNT=/nonexistent ckRun
	mv "$work/bin/gpiocount.off" "$work/bin/gpiocount"
	expectRc 2
	expectOut 'make gpiocount'
}

case_ck_jumper_refused() {
	ckBase
	setOid $ckJump alt0
	ckRun
	expectRc 3
	expectOut "STEP jumper PASS refused: GPIO17 function is 'alt0', not 'input'"
	expectOut 'outcome=refused'
	expect "nothing changed" sh -c "! grep -q '^kenv\|^kld' '$STUB_STATE/calls'"
	dropOid $ckJump
	ckRun
	expectRc 3
	expectOut "function is 'unreadable'"
	ckBase
	setFlag gpiocount.checkfail
	ckRun
	expectRc 3
	expectOut 'STEP jumper PASS refused: gpiocount -c: gpiocount: pin refused'
	expect "nothing changed" sh -c "! grep -q '^kenv\|^kld' '$STUB_STATE/calls'"
}

case_ck_kenv_fails() {
	ckBase
	setFlag kenvfail
	ckRun
	expectRc 1
	expectOut 'STEP kenv FAIL'
}

case_ck_prior_kenv_restored() {
	ckBase
	mkdir -p "$STUB_STATE/kenv"
	echo 7 >"$STUB_STATE/kenv/hw.rpiclk.allow_control"
	ckRun
	expectRc 0
	expectCall 'kenv hw.rpiclk.allow_control=7'
}

case_ck_low_rate_retried_for_a_slow_divider() {
	ckBase
	echo "sysctl: Numerical result out of range" >"$STUB_STATE/setfail/$ckGp.rate.5000"
	setCounts "$(countLine 15000)" "$(countLine 18517)"
	ckRun
	expectRc 0
	expectOut 'rate 5000 refused by the driver, trying the next'
	expectOut 'low: computed rate 15000 Hz (requested 15000, MASH 0)'
	expectOut 'STEP counter2 PASS expected=18517 measured=18517'
	expectOut 'lowRate=15000 fracRate=18517'
}

case_ck_rate_overrides() {
	ckBase
	setCounts "$(countLine 8000)" "$(countLine 7000)"
	RPISOC_CLK_RATE=8000 RPISOC_CLK_FRAC_RATE=7000 ckRun
	expectRc 0
	expectOut 'STEP counter1 PASS expected=8000'
	expectOut 'STEP counter2 PASS expected=7000'
	expectOut 'lowRate=8000 fracRate=7000'
}

case_ck_load_fails() {
	ckBase
	markFail kfail load.rpiclk
	ckRun
	expectRc 1
	expectOut 'STEP load FAIL'
	expectCall 'kenv -u'
}

case_ck_refused_when_enabled() {
	ckBase
	setOid $ckGp.enable 1
	ckRun
	expectRc 3
	expectOut 'STEP idle PASS refused: GP0 is enabled at start'
	expectOut 'outcome=refused'
	expect "pin untouched" sh -c "! grep -q 'pin.4.function=' '$STUB_STATE/calls'"
	expectClean
}

case_ck_pin_unreadable() {
	ckBase
	dropOid $ckPin
	ckRun
	expectRc 1
	expectOut 'STEP pinRead FAIL'
}

case_ck_pin_already_alt0() {
	ckBase
	setOid $ckPin alt0
	ckRun
	expectRc 0
	expectOut "STEP pin PASS GPIO4 reads alt0 (was 'alt0')"
	expectNoOut 'STEP pinBack'
	expect "pin never written" sh -c "! grep -q 'pin.4.function=' '$STUB_STATE/calls'"
}

case_ck_pin_refused() {
	ckBase
	echo "sysctl: not permitted" >"$STUB_STATE/setfail/$ckPin"
	ckRun
	expectRc 3
	expectOut 'STEP pin PASS refused: cannot set GPIO4 to alt0 with sysctl'
	expectOut 'overlay or pinctrl'
	expectClean
}

case_ck_pin_readback_wrong() {
	ckBase
	setFlag "noset/$ckPin"
	ckRun
	expectRc 1
	expectOut "STEP pin FAIL GPIO4 reads alt0 (was 'input')"
}

case_ck_config_fails_pin_restored() {
	ckBase
	echo "sysctl: Numerical result out of range" >"$STUB_STATE/setfail/$ckGp.rate"
	ckRun
	expectRc 1
	expectOut 'STEP start1 FAIL'
	expectOut 'rate 15000 refused by the driver'
	expectCall "sysctl $ckPin=input"
	expectClean
}

case_ck_enable_readback_wrong() {
	ckBase
	setFlag "noset/$ckGp.enable"
	ckRun
	expectRc 1
	expectOut 'STEP start1 FAIL'
}

case_ck_counter_off() {
	ckBase
	setCounts "$(countLine 5500)" "$(countLine 6172)"
	ckRun
	expectRc 1
	expectOut 'STEP counter1 FAIL expected=5000 measured=5500 errPct=10.0000'
	expectOut 'STEP counter2 PASS'
}

case_ck_tolerance_boundary() {
	ckBase
	setCounts "$(countLine 5005)" "$(countLine 6172)"
	RPISOC_CLK_TOL=0.1 ckRun
	expectRc 0
	expectOut 'errPct=0.1000 tolPct=0.1'
}

case_ck_measurement_fails() {
	ckBase
	setCounts 'gpiocount pin=17 edge=rising status=overrun events=16383 rising=16383 falling=0 spanS=3.000000 freqHz=5461.000 dropped=0' "$(countLine 6172)"
	ckRun
	expectRc 1
	expectOut 'STEP counter1 FAIL no valid measurement: gpiocount rc=1 status=overrun'
	expectOut 'failed measurement'
	expectOut 'STEP counter2 PASS'
	setCounts FAIL FAIL
	ckRun
	expectRc 1
	expectOut 'STEP counter1 FAIL no valid measurement: gpiocount rc=1 status= gpiocount: read'
	expectOut 'STEP counter2 FAIL no valid measurement'
	expectClean
}

case_ck_stop_busy() {
	ckBase
	setOid $ckGp.busy 1
	ckRun
	expectRc 1
	expectOut 'STEP stop FAIL'
}

case_ck_not_as_found() {
	ckBase
	rm -rf "$STUB_STATE/restore.rpiclk"
	ckRun
	expectRc 1
	expectOut 'STEP asFound FAIL'
}

case_ck_unload_fails() {
	ckBase
	markFail kfail unload.rpiclk
	ckRun
	expectRc 1
	expectOut 'STEP unload FAIL'
}

case_ck_reload_fails() {
	ckBase
	failNthLoad rpiclk 2
	ckRun
	expectRc 1
	expectOut 'STEP reload FAIL'
	expectOut 'STEP unload2 FAIL'
}
