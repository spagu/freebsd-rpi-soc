#!/bin/sh
# Cases of tools/bscs-loop.sh.  Sourced by test_tools.sh.

bsName=bscs-loop
bsPin=dev.gpio.0.pin

# bsBase: a clean state (a case may start over), the pins of rpibscs and softwire, both on "input", counters at 0.
bsBase() {
	newCase
	setOid hw.rpibscs.pins "gpio18=input gpio19=input gpio20=input gpio21=input"
	setOid hw.softwire.pins "sda=18 scl=19"
	setOid $bsPin.18.function input
	setOid $bsPin.19.function input
	for c in rx_bytes tx_bytes overruns underruns enable; do
		setOid hw.rpibscs.$c 0
	done
	export RPISOC_BSCS_DEV="$work/rpibscs0" RPISOC_CYCLES=3 RPISOC_CYCLE_DELAY=0 RPISOC_SETTLE=0
	: >"$RPISOC_BSCS_DEV"
}

case_bs_pass() {
	bsBase
	runTool bscs-loop.sh
	expectRc 0
	expectResult $bsName "pass=24 total=24"
	expectOut 'STEP pins PASS SDA GPIO18 was input, SCL GPIO19 was input'
	expectOut 'STEP pinsAgree PASS'
	expectOut 'STEP alt3 PASS GPIO18 and GPIO19 read alt3'
	expectOut 'STEP probe PASS address 0x42 acked'
	expectOut 'STEP write PASS bytes=4 all acked'
	expectOut 'STEP read PASS bytes=4 the master read a5caef14'
	expectOut 'STEP nack PASS address 0x43 not acked'
	expectOut 'STEP long PASS bytes=40'
	expectOut 'STEP repeat PASS wrote a5, repeated start, read a5caef'
	expectOut "STEP empty PASS result 'status=ok rAddr=ACK rData=00,00,00,00' underruns +1"
	expectOut 'STEP counters PASS rx_bytes +45 (wrote 45), tx_bytes +7'
	expectOut 'STEP disable PASS'
	expectOut 'STEP cyclesBscs PASS 3 unload/load cycles of rpibscs'
	expectOut 'STEP cyclesSoftwire PASS'
	expectOut 'STEP pinsAsFound PASS GPIO18 is input, GPIO19 is input again'
	expectOut 'addr=66 halfUs=40 rxBytes=45 txBytes=7 cycles=3'
	expectCall 'sysctl dev.gpio.0.pin.18.function=alt3 dev.gpio.0.pin.19.function=alt3'
	expectCall 'sysctl hw.softwire.half_us=40'
	expectCall 'sysctl hw.rpibscs.address=66'
	expectCall 'sysctl hw.softwire.i2c=42 w a5 ca ef 14'
	expectCall 'sysctl hw.softwire.i2c=42 r 4'
	expectCall 'sysctl hw.softwire.i2c=43 w a5 ca'
	expectCall 'sysctl dev.gpio.0.pin.18.function=input'
	expect "pin functions back" sh -c "[ \"\$(cat '$STUB_STATE/val/$bsPin.18.function')\" = input ]"
	expectClean
}

case_bs_options_and_speed() {
	bsBase
	RPISOC_BSCS_ADDR=100 RPISOC_HALF_US=20 runTool bscs-loop.sh
	expectRc 0
	expectOut 'STEP probe PASS address 0x64 acked'
	expectOut 'STEP nack PASS address 0x65 not acked'
	expectCall 'sysctl hw.softwire.half_us=20'
}

case_bs_dry_run() {
	runTool bscs-loop.sh -n
	expectRc 0
	expectOut '^DRY kldload tools/softwire/softwire.ko'
	expectOut '^DRY sysctl hw.rpibscs.address=66 hw.rpibscs.enable=1'
	expectOut '^DRY sysctl hw.softwire.i2c="42 w <40 bytes>"'
	expectOut '^RESULT bscs-loop pass=0 total=0 dryRun=1'
	expect "no stub called" sh -c "[ ! -s '$STUB_STATE/calls' ]"
}

case_bs_usage_and_root() {
	runTool bscs-loop.sh --bogus
	expectRc 2
	expectOut 'usage: bscs-loop.sh \[-n\]'
	RPISOC_BSCS_ADDR=7 runTool bscs-loop.sh
	expectRc 2
	expectOut 'RPISOC_BSCS_ADDR must be 8 to 119'
	RPISOC_BSCS_ADDR=120 runTool bscs-loop.sh
	expectRc 2
	RPISOC_HALF_US=4 runTool bscs-loop.sh
	expectRc 2
	expectOut 'RPISOC_HALF_US must be 5 to 1000'
	RPISOC_HALF_US=1001 runTool bscs-loop.sh
	expectRc 2
	RPISOC_CYCLES=0 runTool bscs-loop.sh
	expectRc 2
	RPISOC_SETTLE=soon runTool bscs-loop.sh
	expectRc 2
	bsBase
	STUB_UID=4 runTool bscs-loop.sh
	expectRc 2
	expectOut 'must run as root'
}

case_bs_pin_is_output() {
	bsBase
	setOid $bsPin.19.function output
	runTool bscs-loop.sh
	expectRc 3
	expectOut 'refused: GPIO18 is input and GPIO19 is output'
	expectOut 'outcome=refused'
	expect "softwire never loaded" sh -c "! grep -q 'softwire' '$STUB_STATE/calls'"
	expectClean
	bsBase
	setOid $bsPin.18.function output
	runTool bscs-loop.sh
	expectRc 3
}

case_bs_pins_unreadable() {
	bsBase
	dropOid hw.rpibscs.pins
	runTool bscs-loop.sh
	expectRc 1
	expectOut "STEP pins FAIL cannot read the pins of rpibscs ('')"
	bsBase
	dropOid $bsPin.19.function
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP pins FAIL'
	bsBase
	setOid hw.rpibscs.pins "gpio18=input"
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP pins FAIL'
}

case_bs_load_failures() {
	bsBase
	markFail kfail load.rpibscs
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP load FAIL'
	bsBase
	markFail kfail load.softwire
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP loadSoftwire FAIL'
	expect "pins untouched" sh -c "! grep -q 'function=' '$STUB_STATE/calls'"
	expectClean
}

case_bs_pins_disagree() {
	bsBase
	setOid hw.softwire.pins "sda=10 scl=11"
	runTool bscs-loop.sh
	expectRc 1
	expectOut "STEP pinsAgree FAIL softwire says 'sda=10 scl=11', rpibscs says SDA GPIO18 and SCL GPIO19"
	expectClean
}

case_bs_half_period_refused() {
	bsBase
	echo "Invalid argument" >"$STUB_STATE/setfail/hw.softwire.half_us"
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP halfPeriod FAIL'
}

case_bs_pins_not_alt3_restores() {
	bsBase
	: >"$STUB_STATE/noset/$bsPin.19.function"
	runTool bscs-loop.sh
	expectRc 1
	expectOut "STEP alt3 FAIL GPIO18 reads 'alt3', GPIO19 reads 'input'"
	expectCall 'sysctl dev.gpio.0.pin.18.function=input'
	expectClean
}

case_bs_address_and_enable_refused() {
	bsBase
	echo "Invalid argument" >"$STUB_STATE/setfail/hw.rpibscs.address"
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP address FAIL'
	expectCall 'sysctl dev.gpio.0.pin.18.function=input'
	bsBase
	echo "No such device" >"$STUB_STATE/setfail/hw.rpibscs.enable.1"
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP enable FAIL'
	expectCall 'sysctl hw.rpibscs.enable=0'
	expectCall 'sysctl dev.gpio.0.pin.19.function=input'
}

case_bs_slave_does_not_ack() {
	bsBase
	setFlag i2c.nack
	runTool bscs-loop.sh
	expectRc 1
	expectOut "STEP probe FAIL result 'status=nack wAddr=NACK'"
	expectOut 'STEP write FAIL bytes=4 result='
	expectOut 'STEP read FAIL bytes=4 result='
	expectOut 'STEP long FAIL'
	expectOut 'STEP repeat FAIL result '
	expectOut 'STEP counters PASS rx_bytes +0 (wrote 0)'
	expectOut 'STEP disable PASS'
}

case_bs_softwire_refuses_commands() {
	bsBase
	setFlag i2c.fail
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP probe FAIL'
	expectOut 'STEP write FAIL hw.softwire.i2c refused the write'
	expectOut 'STEP read FAIL hw.softwire.i2c refused the read'
	expectOut 'STEP nack FAIL'
	expectOut 'STEP repeat FAIL hw.softwire.i2c refused the command'
	expectOut 'STEP empty FAIL hw.softwire.i2c refused the read'
	expectOut 'STEP disable FAIL'
}

case_bs_bus_error() {
	bsBase
	setFlag i2c.bus
	runTool bscs-loop.sh
	expectRc 1
	expectOut "STEP probe FAIL result 'status=bus'"
}

case_bs_bytes_lost() {
	bsBase
	setFlag bscs.rxlost
	runTool bscs-loop.sh
	expectRc 1
	expectOut "STEP write FAIL bytes=4 result='status=ok wAddr=ACK wData=ACK,ACK,ACK,ACK' device=''"
	expectOut 'STEP long FAIL'
	bsBase
	setFlag bscs.txlost
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP read FAIL bytes=4 result='
	expectOut 'STEP counters FAIL'
}

case_bs_address_matches_wrong_address() {
	bsBase
	setFlag i2c.ackall
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP nack FAIL'
	expectOut 'STEP disable FAIL'
}

case_bs_counters_stand_still() {
	bsBase
	setFlag bscs.nocount
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP counters FAIL rx_bytes +0 want 45, tx_bytes +0 want at least 7'
}

case_bs_disable_refused() {
	bsBase
	echo "Invalid argument" >"$STUB_STATE/setfail/hw.rpibscs.enable.0"
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP disable FAIL rc=1'
}

case_bs_cycles_fail() {
	bsBase
	markFail kfail unload.rpibscs
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP cyclesBscs FAIL'
	expectOut 'STEP unload FAIL'
	bsBase
	markFail kfail unload.softwire
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP cyclesSoftwire FAIL'
	expectOut 'STEP unloadSoftwire FAIL'
}

case_bs_cycle_hooks_see_a_change() {
	bsBase
	mkdir -p "$STUB_STATE/restore.softwire"
	echo "sda=1 scl=2" >"$STUB_STATE/restore.softwire/hw.softwire.pins"
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'FAIL cycle 1 of 3: softReadable'
	expectOut 'STEP cyclesSoftwire FAIL'
	bsBase
	mkdir -p "$STUB_STATE/restore.rpibscs"
	echo 1 >"$STUB_STATE/restore.rpibscs/hw.rpibscs.enable"
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'FAIL cycle 1 of 3: bscsReadable'
	expectOut 'STEP cyclesBscs FAIL'
}

case_bs_pins_not_restored() {
	bsBase
	echo "Invalid argument" >"$STUB_STATE/setfail/$bsPin.18.function.input"
	runTool bscs-loop.sh
	expectRc 1
	expectOut 'STEP restore FAIL'
	expectOut "STEP pinsAsFound FAIL GPIO18 reads 'alt3' (was input)"
}
