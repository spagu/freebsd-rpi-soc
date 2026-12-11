#!/bin/sh
# Cases of tools/clk-pin.sh.  Sourced by test_tools.sh.

ckName=clk-pin
ckGp=dev.rpiclk.0.gp0
ckPin=dev.gpio.0.pin.4.function

# ckBase: GP0 stopped, pin in, the unload writes GP0 back as found.
ckBase() {
	setOid $ckGp.enable 0
	setOid $ckGp.source gnd
	setOid $ckGp.mash 0
	setOid $ckGp.rate 0
	setOid $ckGp.busy 0
	setOid $ckPin in
	mkdir -p "$STUB_STATE/restore.rpiclk"
	echo gnd >"$STUB_STATE/restore.rpiclk/$ckGp.source"
	echo 0 >"$STUB_STATE/restore.rpiclk/$ckGp.mash"
	echo 0 >"$STUB_STATE/restore.rpiclk/$ckGp.enable"
	export RPISOC_OWNER_PRESENT=1 RPISOC_READINGS="1000000 1234567"
}

case_ck_pass() {
	ckBase
	runTool clk-pin.sh
	expectRc 0
	expectResult $ckName "pass=17 total=17"
	expectOut 'STEP counter1 PASS expected=1000000 measured=1000000 errPct=0.0000'
	expectOut 'STEP counter2 PASS expected=1234567 measured=1234567'
	expectOut 'computed rate 1234567 Hz (requested 1234567, MASH 1)'
	expectOut 'STEP asFound PASS'
	expectCall "sysctl $ckPin=alt0"
	expectCall "sysctl $ckPin=in"
	expectCall 'kenv -u hw.rpiclk.allow_control'
	expectClean
}

case_ck_dry_run() {
	runTool clk-pin.sh -n
	expectRc 0
	expectOut "^DRY sysctl $ckPin=alt0"
	expectOut '^RESULT clk-pin pass=0 total=0 dryRun=1'
	expect "no stub called" sh -c "[ ! -s '$STUB_STATE/calls' ]"
}

case_ck_usage() {
	runTool clk-pin.sh --bogus
	expectRc 2
	expectOut 'usage: clk-pin.sh \[-n\]'
	RPISOC_CLK_TOL=x runTool clk-pin.sh -n
	expectRc 2
	RPISOC_CLK_FRAC_RATE=25000001 runTool clk-pin.sh -n
	expectRc 2
	expectOut 'at most 25000000'
}

case_ck_needs_owner_and_root() {
	ckBase
	RPISOC_OWNER_PRESENT=0 runTool clk-pin.sh
	expectRc 2
	expectOut 'RPISOC_OWNER_PRESENT=1'
	STUB_UID=4 runTool clk-pin.sh
	expectRc 2
	expectOut 'must run as root'
}

case_ck_kenv_fails() {
	ckBase
	setFlag kenvfail
	runTool clk-pin.sh
	expectRc 1
	expectOut 'STEP kenv FAIL'
}

case_ck_prior_kenv_restored() {
	ckBase
	mkdir -p "$STUB_STATE/kenv"
	echo 7 >"$STUB_STATE/kenv/hw.rpiclk.allow_control"
	runTool clk-pin.sh
	expectRc 0
	expectCall 'kenv hw.rpiclk.allow_control=7'
}

case_ck_load_fails() {
	ckBase
	markFail kfail load.rpiclk
	runTool clk-pin.sh
	expectRc 1
	expectOut 'STEP load FAIL'
	expectCall 'kenv -u'
}

case_ck_refused_when_enabled() {
	ckBase
	setOid $ckGp.enable 1
	runTool clk-pin.sh
	expectRc 3
	expectOut 'STEP idle PASS refused: GP0 is enabled at start'
	expectOut 'outcome=refused'
	expect "pin untouched" sh -c "! grep -q 'pin.4.function=' '$STUB_STATE/calls'"
	expectClean
}

case_ck_pin_unreadable() {
	ckBase
	dropOid $ckPin
	runTool clk-pin.sh
	expectRc 1
	expectOut 'STEP pinRead FAIL'
}

case_ck_pin_already_alt0() {
	ckBase
	setOid $ckPin alt0
	runTool clk-pin.sh
	expectRc 0
	expectOut "STEP pin PASS GPIO4 reads alt0 (was 'alt0')"
	expectNoOut 'STEP pinBack'
	expect "pin never written" sh -c "! grep -q 'pin.4.function=' '$STUB_STATE/calls'"
}

case_ck_pin_refused() {
	ckBase
	echo "sysctl: not permitted" >"$STUB_STATE/setfail/$ckPin"
	runTool clk-pin.sh
	expectRc 3
	expectOut 'STEP pin PASS refused: cannot set GPIO4 to alt0 with sysctl'
	expectOut 'overlay or pinctrl'
	expectClean
}

case_ck_pin_readback_wrong() {
	ckBase
	setFlag "noset/$ckPin"
	runTool clk-pin.sh
	expectRc 1
	expectOut "STEP pin FAIL GPIO4 reads alt0 (was 'in')"
}

case_ck_config_fails_pin_restored() {
	ckBase
	echo "sysctl: Numerical result out of range" >"$STUB_STATE/setfail/$ckGp.rate"
	runTool clk-pin.sh
	expectRc 1
	expectOut 'STEP start1 FAIL'
	expectCall "sysctl $ckPin=in"
	expectClean
}

case_ck_enable_readback_wrong() {
	ckBase
	setFlag "noset/$ckGp.enable"
	runTool clk-pin.sh
	expectRc 1
	expectOut 'STEP start1 FAIL'
}

case_ck_counter_off() {
	ckBase
	RPISOC_READINGS="1100000 1234567" runTool clk-pin.sh
	expectRc 1
	expectOut 'STEP counter1 FAIL expected=1000000 measured=1100000 errPct=10.0000'
	expectOut 'STEP counter2 PASS'
}

case_ck_tolerance_boundary() {
	ckBase
	RPISOC_CLK_TOL=0.1 RPISOC_READINGS="1001000 1234567" runTool clk-pin.sh
	expectRc 0
	expectOut 'errPct=0.1000 tolPct=0.1'
}

case_ck_no_reading() {
	ckBase
	RPISOC_READINGS="" runTool clk-pin.sh
	expectRc 1
	expectOut 'STEP counter1 FAIL no usable reading'
	expectOut 'STEP counter2 FAIL no usable reading'
	RPISOC_READINGS="abc 5" runTool clk-pin.sh
	expectRc 1
	expectOut 'STEP counter1 FAIL no usable reading'
}

case_ck_stop_busy() {
	ckBase
	setOid $ckGp.busy 1
	runTool clk-pin.sh
	expectRc 1
	expectOut 'STEP stop FAIL'
}

case_ck_not_as_found() {
	ckBase
	rm -rf "$STUB_STATE/restore.rpiclk"
	runTool clk-pin.sh
	expectRc 1
	expectOut 'STEP asFound FAIL'
}

case_ck_unload_fails() {
	ckBase
	markFail kfail unload.rpiclk
	runTool clk-pin.sh
	expectRc 1
	expectOut 'STEP unload FAIL'
}

case_ck_reload_fails() {
	ckBase
	failNthLoad rpiclk 2
	runTool clk-pin.sh
	expectRc 1
	expectOut 'STEP reload FAIL'
	expectOut 'STEP unload2 FAIL'
}
