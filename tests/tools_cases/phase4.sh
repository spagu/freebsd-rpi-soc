#!/bin/sh
# Cases of tools/phase4-temp-vs-fw.sh.  Sourced by test_tools.sh.

p4Name=phase4-temp-vs-fw

p4Base() {
	setSeq dev.cpu.0.temperature 50.2C 51.2C 52.0C 53.0C 54.1C
	setOid dev.cpu.0.temperature 50.2C
	setSeq hw.rpitemp.temperature 50.0C 51.0C 52.0C 53.0C 54.0C
	setOid hw.rpitemp.temperature 50.0C
	setSeq hw.rpitemp.raw 66184 66184 66184 66184 66184
	setOid hw.rpitemp.raw 66184
	setOid hw.rpitemp.board "Pi 4"
	export RPISOC_SAMPLES=4 RPISOC_CYCLES=3 RPISOC_SAMPLE_DELAY=0 RPISOC_CYCLE_DELAY=0
}

case_p4_pass_bit16() {
	p4Base
	runTool phase4-temp-vs-fw.sh
	expectRc 0
	expectResult $p4Name "pass=10 total=10"
	expectOut 'bit16=4 bit10=0 validBit=16'
	expectOut 'samples=4 errors=0'
	expectOut 'dMaxAbs=0.200'
	expectOut 'profile: Pi 4'
	expectClean
}

case_p4_pass_bit10() {
	p4Base
	setSeq hw.rpitemp.raw 1672 1700 1717 1690 1672
	runTool phase4-temp-vs-fw.sh
	expectRc 0
	expectOut 'bit16=0 bit10=4 validBit=10'
}

case_p4_both_bits() {
	p4Base
	setSeq hw.rpitemp.raw 66184 1672
	runTool phase4-temp-vs-fw.sh
	expectRc 0
	expectOut 'validBit=both'
}

case_p4_no_valid_bit() {
	p4Base
	setSeq hw.rpitemp.raw 648 648 648 648 648
	RPISOC_MAX_ERRORS=1 runTool phase4-temp-vs-fw.sh
	expectRc 1
	expectOut 'FAIL samples without a valid bit <= 1 (4)'
	expectOut 'validBit=none'
}

case_p4_usage() {
	p4Base
	RPISOC_SAMPLES=0 runTool phase4-temp-vs-fw.sh
	expectRc 2
}

case_p4_usage_cycles() {
	p4Base
	RPISOC_CYCLES=x runTool phase4-temp-vs-fw.sh
	expectRc 2
}

case_p4_usage_tolerance() {
	p4Base
	RPISOC_TOLERANCE=-x runTool phase4-temp-vs-fw.sh
	expectRc 2
}

case_p4_notroot() {
	p4Base
	STUB_UID=5 runTool phase4-temp-vs-fw.sh
	expectRc 2
}

case_p4_no_firmware_oid() {
	p4Base
	rm -f "$STUB_STATE/val/dev.cpu.0.temperature" "$STUB_STATE/seq/dev.cpu.0.temperature"
	runTool phase4-temp-vs-fw.sh
	expectRc 1
	expectOut 'FAIL firmware dev.cpu.0.temperature exists before rpitemp loads'
	expect "rpitemp never loaded" sh -c "! grep -q kldload '$STUB_STATE/calls'"
}

case_p4_load_fails() {
	p4Base
	markFail kfail load.rpitemp
	runTool phase4-temp-vs-fw.sh
	expectRc 1
	expectOut 'FAIL rpitemp loads'
}

case_p4_temperature_unreadable() {
	p4Base
	rm -f "$STUB_STATE/seq/hw.rpitemp.temperature"
	markFail fail hw.rpitemp.temperature
	runTool phase4-temp-vs-fw.sh
	expectRc 1
	expectOut 'FAIL hw.rpitemp.temperature readable'
	expectClean
}

case_p4_raw_unreadable() {
	p4Base
	rm -f "$STUB_STATE/seq/hw.rpitemp.raw"
	markFail fail hw.rpitemp.raw
	runTool phase4-temp-vs-fw.sh
	expectRc 1
	expectOut 'FAIL hw.rpitemp.raw readable'
}

case_p4_firmware_unreadable() {
	p4Base
	rm -f "$STUB_STATE/seq/dev.cpu.0.temperature"
	setOid dev.cpu.0.temperature "garbage"
	runTool phase4-temp-vs-fw.sh
	expectRc 1
	expectOut 'FAIL firmware dev.cpu.0.temperature readable'
}

case_p4_sample_errors() {
	p4Base
	setSeq hw.rpitemp.raw 66184 x x 66184 66184
	RPISOC_MAX_ERRORS=1 runTool phase4-temp-vs-fw.sh
	expectRc 1
	expectOut 'FAIL unreadable rounds <= 1 (2)'
}

case_p4_tolerance() {
	p4Base
	RPISOC_TOLERANCE=0.1 runTool phase4-temp-vs-fw.sh
	expectRc 1
	expectOut 'FAIL max |rpitemp - firmware| <= 0.1 C (0.200)'
}

case_p4_cycles_fail() {
	p4Base
	failNthLoad rpitemp 3
	runTool phase4-temp-vs-fw.sh
	expectRc 1
	expectOut 'FAIL 3 unload/load cycles'
}

case_p4_default_tolerance_pi4() {
	p4Base
	setOid hw.rpitemp.board "Raspberry Pi 4 Model B"
	setSeq hw.rpitemp.temperature 50.0C 49.2C 52.0C 53.0C 54.0C
	runTool phase4-temp-vs-fw.sh
	expectRc 0
	expectOut 'dMaxAbs=2.000'
	expectOut 'tolerance=3.0'
}

case_p4_default_tolerance_pi3() {
	p4Base
	setOid hw.rpitemp.board "Raspberry Pi 3 Model B"
	setSeq hw.rpitemp.temperature 50.0C 49.2C 52.0C 53.0C 54.0C
	runTool phase4-temp-vs-fw.sh
	expectRc 0
	expectOut 'dMaxAbs=2.000'
	expectOut 'tolerance=2.0'
}

case_p4_default_tolerance_other() {
	p4Base
	setOid hw.rpitemp.board "Raspberry Pi Zero 2 W"
	setSeq hw.rpitemp.temperature 50.0C 49.2C 52.0C 53.0C 54.0C
	runTool phase4-temp-vs-fw.sh
	expectRc 1
	expectOut 'FAIL max |rpitemp - firmware| <= 1.5 C (2.000)'
}
