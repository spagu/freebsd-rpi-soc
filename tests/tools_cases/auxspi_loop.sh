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
	expectCall 'spi -f .*spigen0 -m 2 -s 1000000 -C a5 -v'
	expectCall 'kldunload spigen'
	expectClean
}

case_ax_spi_output_with_0x_prefix() {
	axBase
	setFlag spi.fmt0x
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
	expectOut '^DRY spi -f <spigen> -m 3 -s 1000000 -C "<64 bytes>" -v'
	expectOut '^RESULT auxspi-loop pass=0 total=0 dryRun=1'
	expect "no stub called" sh -c "[ ! -s '$STUB_STATE/calls' ]"
}

case_ax_usage_and_root() {
	runTool auxspi-loop.sh --bogus
	expectRc 2
	expectOut 'usage: auxspi-loop.sh \[-n\]'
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
	expectOut "STEP echo-m2-n1 FAIL mode=2 bytes=1 sent='a5' got='ff'"
	expectOut 'STEP echo-m2-n4 FAIL'
	expectOut 'STEP echo-m1-n4 PASS'
	expectOut 'echoFail=4'
}

case_ax_spi_fails() {
	axBase
	setFlag spi.fail
	runTool auxspi-loop.sh
	expectRc 1
	expectOut "STEP echo-m0-n1 FAIL mode=0 bytes=1 sent='a5' got=''"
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
