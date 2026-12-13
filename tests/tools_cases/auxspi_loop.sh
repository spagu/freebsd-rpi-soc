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

case_ax_spigen_in_the_kernel() {
	axBase
	mkdir -p "$STUB_STATE/builtin"
	: >"$STUB_STATE/builtin/spibus_spigen"
	runTool auxspi-loop.sh
	expectRc 0
	expectResult $axName "pass=25 total=25"
	expect "spigen not loaded" sh -c "! grep -q 'kldload.*spigen' '$STUB_STATE/calls'"
}

# SPI0 has a spibus and a spigen node of its own, which comes first.
case_ax_spigen_on_the_aux_bus() {
	axBase
	unset RPISOC_SPIGEN
	export RPISOC_DEV_DIR="$work/dev"
	mkdir -p "$work/dev"
	: >"$work/dev/spigen0.0"
	: >"$work/dev/spigen1.0"
	setOid dev.spibus.0.%parent spi0
	setOid dev.spibus.1.%parent spi1
	setOid dev.spi.0.%desc "BCM2708/2835 SPI controller"
	setOid dev.spi.1.%desc "BCM2835 auxiliary SPI controller"
	runTool auxspi-loop.sh
	expectRc 0
	expectOut 'STEP device PASS device .*/dev/spigen1.0'
	unset RPISOC_DEV_DIR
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
	expectOut 'usage: auxspi-loop.sh \[-n\] \[-w | -s\] \[-a\]'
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
	expectOut 'STEP activity-sclk PASS GPIO21 events=5000 at 31000 Hz'
	expectOut 'STEP activity-mosi PASS GPIO20'
	expectOut 'STEP activity-cs0 PASS GPIO18'
	expectCall 'gpiocount -s -x 31000 -f /dev/gpioc0 -t 3 -e both 21'
	expectCall 'spi -A -d w -f .*spigen0 -m 0 -s 31000 -c 64'
	expectClean
}

# A board whose divider does not reach the first clock takes the second.
case_ax_activity_second_clock() {
	axBase
	setFlagTo spi.minHz 48000
	setCounts "$(sampleLine 50000 50)"
	runTool auxspi-loop.sh -a
	expectRc 0
	expectOut 'STEP activity-sclk PASS GPIO21 events=5000 at 50000 Hz'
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

# ---- -s: soft wire, the mirror of tools/softwire -----------------------------

axSoft() {
	axBase
	setFlag spi.softwire
	setOid hw.softwire.mirror "state=idle"
}

case_ax_softwire_pass() {
	axSoft
	runTool auxspi-loop.sh -s
	expectRc 0
	expectResult $axName "pass=28 total=28"
	expectOut 'STEP loadSoftwire PASS softwire loaded'
	expectOut 'STEP echo-m0-n1 PASS mode=0 bytes=1'
	expectOut 'STEP echo-m3-n64 PASS mode=3 bytes=64'
	expectOut 'STEP unloadSoftwire PASS'
	expectOut 'softWire=1 mirrorChanges=680 mirrorWorstNs=2500 slowHz=31000'
	expectCall 'sysctl hw.softwire.mirror=20 19 2000'
	expectCall 'sysctl hw.softwire.mirror=stop'
	expectCall 'spi -A -d rw -f .*spigen0 -m 2 -s 31000 -c 1'
	expectCall 'kldunload softwire'
	expectClean
}

case_ax_softwire_options() {
	axSoft
	RPISOC_MIRROR_MS=700 RPISOC_SPI_SLOW=30000 runTool auxspi-loop.sh -s
	expectRc 0
	expectCall 'sysctl hw.softwire.mirror=20 19 700'
	expectCall 'spi -A -d rw -f .*spigen0 -m 1 -s 30000 -c 64'
	expectOut 'slowHz=30000'
}

case_ax_softwire_without_mirror_no_echo() {
	axSoft
	setFlag softwire.fail
	runTool auxspi-loop.sh -s
	expectRc 1
	expectOut 'STEP echo-m0-n1 FAIL mode=0 bytes=1 hw.softwire.mirror refused the start'
	expectOut 'echoFail=17'
}

case_ax_softwire_wrong_bytes() {
	axSoft
	echo 00 >"$STUB_STATE/spi.mode.1"
	runTool auxspi-loop.sh -s
	expectRc 1
	expectOut "STEP echo-m1-n1 FAIL mode=1 bytes=1 want='a5' got='00'"
	expectOut 'STEP echo-m0-n1 PASS'
}

case_ax_softwire_report_unusable() {
	axSoft
	echo "state=running 20 19 2000" >"$STUB_STATE/softwire.done"
	runTool auxspi-loop.sh -s
	expectRc 1
	expectOut "STEP mirror-m0-n1 FAIL mirror report unusable: 'state=running 20 19 2000'"
	echo "state=done src=20 dst=19 changes=x loops=1 worstNs=1 meanNs=1 changeWorstNs=1" >"$STUB_STATE/softwire.done"
	runTool auxspi-loop.sh -s
	expectRc 1
	expectOut 'STEP mirror-m0-n1 FAIL'
}

case_ax_softwire_load_fails() {
	axSoft
	markFail kfail load.softwire
	runTool auxspi-loop.sh -s
	expectRc 1
	expectOut 'STEP loadSoftwire FAIL'
	expectClean
}

case_ax_softwire_unload_fails() {
	axSoft
	markFail kfail unload.softwire
	runTool auxspi-loop.sh -s
	expectRc 1
	expectOut 'STEP unloadSoftwire FAIL'
}

case_ax_softwire_with_wire_option_is_usage() {
	runTool auxspi-loop.sh -s -w
	expectRc 2
	expectOut 'exclude each other'
	runTool auxspi-loop.sh -w -s
	expectRc 2
}

case_ax_softwire_dry_run() {
	runTool auxspi-loop.sh -n -s -a
	expectRc 0
	expectOut '^DRY kldload tools/softwire/softwire.ko'
	expectOut '^DRY per transfer: sysctl hw.softwire.mirror="20 19 2000"'
	expectOut '^DRY echo "<64 bytes>" | spi -A -d rw -f <spigen> -m 3 -s 31000 -c 64'
	expectOut '^DRY kldunload softwire'
	expectOut '^DRY gpiocount -s -e both 21, 20, 18'
	expect "no stub called" sh -c "[ ! -s '$STUB_STATE/calls' ]"
}

case_ax_softwire_stopped_early_stops_mirror() {
	axSoft
	failNthLoad rpiauxspi 2
	runTool auxspi-loop.sh -s
	expectRc 1
	expect "mirror stopped on exit" sh -c "grep -q 'hw.softwire.mirror=stop' '$STUB_STATE/calls'"
	expectClean
}
