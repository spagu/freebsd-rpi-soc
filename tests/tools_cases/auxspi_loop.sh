#!/bin/sh
# Cases of tools/auxspi-loop.sh.  Sourced by test_tools.sh.

axName=auxspi-loop
axPin=dev.gpio.0.pin

# axBase: SPI1 pins on alt4, a spigen node, uart and Bluetooth lines.
axBase() {
	for p in 18 19 20 21; do setOid $axPin.$p.function alt4; done
	printf 'uart0\nbluetooth\n' >"$STUB_STATE/devinfo.out"
	: >"$work/spigen0"
	export RPISOC_SPIGEN="$work/spigen0" RPISOC_CYCLES=3 RPISOC_CYCLE_DELAY=0
}

case_ax_pass() {
	axBase
	runTool auxspi-loop.sh
	expectRc 0
	expectResult $axName "pass=26 total=26"
	expectOut 'STEP echo-m0-n1 PASS mode=0 bytes=1'
	expectOut 'STEP echo-m3-n64 PASS mode=3 bytes=64'
	expectOut 'STEP cycles PASS 3 unload/load cycles'
	expectOut 'loadedHere=spigen'
	expectCall 'spi -A -d rw -f .*spigen0 -m 2 -s 1000000 -c 1'
	expectCall 'kldunload spigen'
	expectClean
}

case_ax_spi_output_in_upper_case() {
	axBase
	setFlag spi.upper
	runTool auxspi-loop.sh
	expectRc 0
	expectResult $axName "pass=26 total=26"
}

case_ax_spigen_already_loaded() {
	axBase
	markLoaded spigen
	runTool auxspi-loop.sh
	expectRc 0
	expectResult $axName "pass=25 total=25"
	expectNoOut 'loadedHere'
	expect "spigen left alone" sh -c "! grep -q 'kldunload spigen' '$STUB_STATE/calls'"
}

case_ax_dry_run() {
	runTool auxspi-loop.sh -n
	expectRc 0
	expectOut '^DRY kldload rpiauxspi'
	expectOut '^DRY echo "<64 bytes>" | spi -A -d rw -f <spigen> -m 3 -s 1000000 -c 64'
	expectOut '^RESULT auxspi-loop pass=0 total=0 dryRun=1'
	expect "no stub called" sh -c "[ ! -s '$STUB_STATE/calls' ]"
}

case_ax_usage_and_root() {
	runTool auxspi-loop.sh --bogus
	expectRc 2
	expectOut 'usage: auxspi-loop.sh \[-n\] \[-w\] \[-a\]'
	RPISOC_CYCLES=0 runTool auxspi-loop.sh
	expectRc 2
	axBase
	STUB_UID=4 runTool auxspi-loop.sh
	expectRc 2
	expectOut 'must run as root'
}

case_ax_pin_not_alt4() {
	axBase
	setOid $axPin.19.function in
	runTool auxspi-loop.sh
	expectRc 3
	expectOut "GPIO19 reads 'in'"
	expectOut 'outcome=refused'
	expect "nothing loaded" sh -c "! grep -q '^kld' '$STUB_STATE/calls'"
}

case_ax_pin_unreadable() {
	axBase
	dropOid $axPin.21.function
	runTool auxspi-loop.sh
	expectRc 3
	expectOut "GPIO21 reads ''"
}

case_ax_load_fails() {
	axBase
	markFail kfail load.rpiauxspi
	runTool auxspi-loop.sh
	expectRc 1
	expectOut 'STEP load FAIL'
}

case_ax_spigen_load_fails() {
	axBase
	markFail kfail load.spigen
	runTool auxspi-loop.sh
	expectRc 1
	expectOut 'STEP loadSpigen FAIL'
	expectClean
}

case_ax_no_device() {
	axBase
	RPISOC_SPIGEN="$work/none" runTool auxspi-loop.sh
	expectRc 1
	expectOut 'STEP device FAIL no spigen device'
	expectOut 'freebsd,spigen'
	expectClean
}

case_ax_echo_mismatch_in_one_mode() {
	axBase
	echo ff >"$STUB_STATE/spi.mode.2"
	runTool auxspi-loop.sh
	expectRc 1
	expectOut "STEP echo-m2-n1 FAIL mode=2 bytes=1 want='a5' got='ff'"
	expectOut 'STEP echo-m2-n4 FAIL'
	expectOut 'STEP echo-m1-n4 PASS'
	expectOut 'echoFail=4'
}

case_ax_spi_fails() {
	axBase
	setFlag spi.fail
	runTool auxspi-loop.sh
	expectRc 1
	expectOut "STEP echo-m0-n1 FAIL mode=0 bytes=1 want='a5' got=''"
	expectOut 'echoFail=17'
}

case_ax_uart_state_changes_in_cycles() {
	axBase
	echo "uart0 reset" >"$STUB_STATE/devinfo.late"
	runTool auxspi-loop.sh
	expectRc 1
	expectOut 'FAIL cycle 1 of 3: uartSame'
	expectOut 'STEP cycles FAIL'
	expectOut 'STEP uartAfter FAIL'
}

case_ax_cycle_unload_fails() {
	axBase
	markFail kfail unload.rpiauxspi
	runTool auxspi-loop.sh
	expectRc 1
	expectOut 'STEP cycles FAIL'
	expectOut 'STEP unload FAIL'
}

# ---- -w: no wire, MISO pulled up and down ----------------------------------

axWire() {
	axBase
	setFlag spi.pullaware
	export RPISOC_PULL_DELAY=1
}

case_ax_nowire_pass() {
	axWire
	runTool auxspi-loop.sh -w
	expectRc 0
	expectResult $axName "pass=45 total=45"
	expectOut 'STEP pull-up PASS GPIO19 reads 1 as input and on alt4'
	expectOut 'STEP pull-down PASS GPIO19 reads 0 as input and on alt4'
	expectOut 'STEP pullUp-m3-n64 PASS mode=3 bytes=64'
	expectOut 'STEP pullDown-m0-n1 PASS mode=0 bytes=1'
	expectOut 'noWire=1'
	expectCall 'gpioctl -c 19 IN PU'
	expectCall 'gpioctl -c 19 IN PD'
	expectCall 'sysctl dev.gpio.0.pin.19.function=alt4'
	expectOut 'STEP misoRestore PASS GPIO19: no pull, alt4'
	expect "pull off at the end" sh -c "[ ! -f '$STUB_STATE/pull.19' ]"
	expectClean
}

case_ax_nowire_wrong_byte() {
	axWire
	echo "00 00 00 00" >"$STUB_STATE/spi.mode.1"
	runTool auxspi-loop.sh -w
	expectRc 1
	expectOut "STEP pullUp-m1-n4 FAIL mode=1 bytes=4 want='ff ff ff ff' got='00 00 00 00'"
	expectOut 'STEP pullDown-m1-n4 PASS'
}

case_ax_nowire_pull_lost_on_alt4() {
	axWire
	setFlag gpioctl.pullLost
	runTool auxspi-loop.sh -w
	expectRc 1
	expectOut "STEP pull-up FAIL GPIO19 reads '1' as input and '0' on 'alt4', want 1 and alt4"
	expectOut 'STEP pull-down PASS'
}

case_ax_nowire_gpioctl_fails() {
	axWire
	setFlag gpioctl.fail
	runTool auxspi-loop.sh -w
	expectRc 1
	expectOut 'STEP pull-up FAIL gpioctl -c 19 IN PU failed'
	expectOut 'STEP pull-down FAIL gpioctl -c 19 IN PD failed'
}

case_ax_nowire_restores_on_stop() {
	axWire
	failNthLoad rpiauxspi 1
	runTool auxspi-loop.sh -w
	expectRc 1
	expect "pull never touched, nothing to restore" sh -c "! grep -q 'gpioctl' '$STUB_STATE/calls'"
	axWire
	markFail kfail unload.rpiauxspi
	runTool auxspi-loop.sh -w
	expectRc 1
	expectCall 'gpioctl -c 19 IN$'
}

case_ax_nowire_dry_run() {
	runTool auxspi-loop.sh -n -w -a
	expectRc 0
	expectOut '^DRY gpioctl -c 19 IN PU;'
	expectOut '^DRY gpioctl -c 19 IN PD;'
	expectOut '^DRY gpiocount -s -e both 21, 20, 18'
	expectOut '^DRY gpioctl -c 19 IN; sysctl'
	expect "no stub called" sh -c "[ ! -s '$STUB_STATE/calls' ]"
}

# ---- -a: edges on SCLK, MOSI and CS ----------------------------------------

case_ax_activity_pass() {
	axBase
	setCounts "$(sampleLine 50000 50)"
	runTool auxspi-loop.sh -a
	expectRc 0
	expectOut 'STEP activity-sclk PASS GPIO21 events=5000 at 50000 Hz'
	expectOut 'STEP activity-mosi PASS GPIO20'
	expectOut 'STEP activity-cs0 PASS GPIO18'
	expectCall 'gpiocount -s -x 50000 -f /dev/gpioc0 -t 3 -e both 21'
	expectCall 'spi -A -d w -f .*spigen0 -m 0 -s 50000 -c 64'
	expectClean
}

case_ax_activity_no_edges() {
	axBase
	setCounts "gpiocount pin=21 mode=sample status=no_edges events=0 rising=0 falling=0"
	runTool auxspi-loop.sh -a
	expectRc 1
	expectOut "STEP activity-sclk FAIL GPIO21 events='0'"
}

case_ax_activity_measurement_fails() {
	axBase
	setCounts FAIL
	runTool auxspi-loop.sh -a
	expectRc 1
	expectOut "STEP activity-mosi FAIL GPIO20 events=''"
}
