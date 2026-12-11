#!/bin/sh
# Cases of tools/phase5-power.sh.  Sourced by test_tools.sh.

p5Name=phase5-power
p5Dom=dev.rpipower.0.domain

p5Eio='sysctl: dev.rpipower.0.domain.uart0.enable=1: Input/output error'

# p5AddDom NAME STATE: one domain with its four oids.
p5AddDom() {
	setOid $p5Dom.$1.id 1
	setOid $p5Dom.$1.state "$2"
	setOid $p5Dom.$1.settle_us 0
	setOid $p5Dom.$1.enable "$2"
}

p5Base() {
	p5AddDom sdcard 1
	p5AddDom uart0 1
	p5AddDom usb 0
	setOid dev.rpipower.0.board "Raspberry Pi Zero 2 W"
	setOid hw.rpipower.allow_control 0
	export RPISOC_CYCLES=3 RPISOC_CYCLE_DELAY=0
}

# p5Toggle: the toggle run; the module is told to put uart0 back to on.
p5Toggle() {
	p5Base
	setOid hw.rpipower.allow_control 1
	mkdir -p "$STUB_STATE/power.orig"
	echo 1 >"$STUB_STATE/power.orig/uart0"
	export RPISOC_OWNER_PRESENT=1
}

case_p5_pass() {
	p5Base
	runTool phase5-power.sh
	expectRc 0
	expectResult $p5Name "pass=7 total=7"
	expectOut 'domains=3 cycles=3'
	expectOut 'states: sdcard=1 uart0=1 usb=0'
	expectClean
	expect "never wrote an enable" sh -c "! grep -q 'enable=' '$STUB_STATE/calls'"
	expect "no kenv change" sh -c "! grep -q '^kenv' '$STUB_STATE/calls'"
}

case_p5_usage() {
	runTool phase5-power.sh --bogus
	expectRc 2
	expectOut 'usage: phase5-power.sh'
	runTool phase5-power.sh -t
	expectRc 2
	expectOut 'usage: phase5-power.sh \[--toggle \[DOMAIN\]\]'
}

case_p5_usage_cycles() {
	p5Base
	RPISOC_CYCLES=0 runTool phase5-power.sh
	expectRc 2
}

case_p5_notroot() {
	p5Base
	STUB_UID=4 runTool phase5-power.sh
	expectRc 2
}

case_p5_load_fails() {
	p5Base
	markFail kfail load.rpipower
	runTool phase5-power.sh
	expectRc 1
	expectOut 'FAIL rpipower loads'
}

case_p5_no_domains() {
	setOid hw.rpipower.allow_control 0
	runTool phase5-power.sh
	expectRc 1
	expectOut 'FAIL domains listed (0)'
	expectClean
}

case_p5_field_unreadable() {
	p5Base
	dropOid $p5Dom.uart0.settle_us
	runTool phase5-power.sh
	expectRc 1
	expectOut 'FAIL id, state, settle_us readable for every domain'
	expectOut 'unreadable fields: 1'
}

case_p5_control_on_in_readonly() {
	p5Base
	setOid hw.rpipower.allow_control 1
	runTool phase5-power.sh
	expectRc 1
	expectOut 'FAIL hw.rpipower.allow_control is 0 in the read-only run'
}

case_p5_state_changes_between_cycles() {
	p5Base
	rm -f "$STUB_STATE/val/$p5Dom.usb.state"
	setSeq $p5Dom.usb.state 0 0 1
	runTool phase5-power.sh
	expectRc 1
	expectOut 'FAIL cycle 1 of 3: statesUnchanged'
}

case_p5_cycle_unload_fails() {
	p5Base
	markFail kfail unload.rpipower
	runTool phase5-power.sh
	expectRc 1
	expectOut 'cycle 1 of 3: rpipower unload'
}

case_p5_toggle_refused() {
	p5Base
	runTool phase5-power.sh --toggle sdcard
	expectRc 2
	expectOut 'sdcard is critical'
	expectOut 'refused=1'
	RPISOC_OWNER_PRESENT=1 runTool phase5-power.sh --toggle sdcard
	expectRc 2
	expect "nothing loaded" sh -c "! grep -q kld '$STUB_STATE/calls'"
}

case_p5_toggle_needs_owner() {
	p5Base
	runTool phase5-power.sh --toggle uart0
	expectRc 2
	expectOut 'RPISOC_OWNER_PRESENT=1'
	expectResult $p5Name "pass=0 total=0"
	expect "kenv untouched" sh -c "! grep -q '^kenv' '$STUB_STATE/calls'"
}

case_p5_toggle_pass_no_prior_kenv() {
	p5Toggle
	runTool phase5-power.sh --toggle uart0
	expectRc 0
	expectResult $p5Name "pass=15 total=15"
	expectOut 'domain=uart0 original=1 outcome=switched'
	expectCall 'kenv hw.rpipower.allow_control=1'
	expectCall 'kenv -u hw.rpipower.allow_control'
	expect "kenv value gone" test ! -f "$STUB_STATE/kenv/hw.rpipower.allow_control"
	expect "enable written off then on" sh -c \
	    "grep -n 'uart0.enable=' '$STUB_STATE/calls' | sed -n '1p' | grep -q 'enable=0' && grep 'uart0.enable=' '$STUB_STATE/calls' | tail -1 | grep -q 'enable=1'"
	expectClean
}

case_p5_toggle_restores_prior_kenv() {
	p5Toggle
	mkdir -p "$STUB_STATE/kenv"
	echo 0 >"$STUB_STATE/kenv/hw.rpipower.allow_control"
	runTool phase5-power.sh --toggle uart0
	expectRc 0
	expect "prior value back" grep -qx 0 "$STUB_STATE/kenv/hw.rpipower.allow_control"
	expect "no unset" sh -c "! grep -q 'kenv -u' '$STUB_STATE/calls'"
}

case_p5_toggle_kenv_fails() {
	p5Toggle
	setFlag kenvfail
	runTool phase5-power.sh --toggle uart0
	expectRc 1
	expectOut 'FAIL kenv hw.rpipower.allow_control=1'
	expect "no load" sh -c "! grep -q kldload '$STUB_STATE/calls'"
}

case_p5_toggle_unknown_domain() {
	p5Toggle
	runTool phase5-power.sh --toggle spi
	expectRc 1
	expectOut 'FAIL domain spi exists'
	expectClean
}

case_p5_toggle_control_not_on() {
	p5Toggle
	setOid hw.rpipower.allow_control 0
	runTool phase5-power.sh --toggle uart0
	expectRc 1
	expectOut 'FAIL hw.rpipower.allow_control is 1'
}

case_p5_toggle_state_unreadable() {
	p5Toggle
	rm -f "$STUB_STATE/val/$p5Dom.uart0.state"
	setSeq $p5Dom.uart0.state 1 1 FAIL
	runTool phase5-power.sh --toggle uart0
	expectRc 1
	expectOut 'FAIL state of uart0 readable'
}

case_p5_toggle_write_refused_and_readback() {
	p5Toggle
	markFail setfail $p5Dom.uart0.enable
	runTool phase5-power.sh --toggle uart0
	expectRc 1
	expectOut 'FAIL uart0 switched to 0'
	expectOut 'FAIL state reads 0 after the switch'
	expectOut 'outcome=failed'
	expectNoOut 'switched back'
	expectClean
}

case_p5_toggle_refused_by_firmware() {
	p5Toggle
	printf '%s\n' "$p5Eio" >"$STUB_STATE/setfail/$p5Dom.uart0.enable"
	runTool phase5-power.sh --toggle uart0
	expectRc 3
	expectResult $p5Name "pass=12 total=12"
	expectOut 'PASS firmware refused uart0=0 (EIO), state stays 1'
	expectOut 'outcome=refused'
	expectNoOut '^FAIL'
	expect "no back-switch" sh -c \
	    "[ \$(grep -c 'uart0.enable=' '$STUB_STATE/calls') -eq 1 ]"
	expectClean
}

case_p5_toggle_eio_but_state_moved() {
	p5Toggle
	printf '%s\n' "$p5Eio" >"$STUB_STATE/setfail/$p5Dom.uart0.enable"
	rm -f "$STUB_STATE/val/$p5Dom.uart0.state"
	# baseline, fields, original, then the read after the refused write
	setSeq $p5Dom.uart0.state 1 1 1 0
	runTool phase5-power.sh --toggle uart0
	expectRc 1
	expectOut 'FAIL uart0 switched to 0'
	expectOut 'outcome=failed'
}

case_p5_toggle_switch_not_taken() {
	p5Toggle
	markFail noset $p5Dom.uart0.enable
	runTool phase5-power.sh --toggle uart0
	expectRc 1
	expectOut 'PASS uart0 switched to 0'
	expectOut 'FAIL state reads 0 after the switch'
	expectOut 'PASS state reads 1 after switching back'
	expectOut 'outcome=switched'
}

case_p5_toggle_off_domain_on_and_back() {
	p5Toggle
	p5AddDom id9 0
	echo 0 >"$STUB_STATE/power.orig/id9"
	runTool phase5-power.sh --toggle id9
	expectRc 0
	expectResult $p5Name "pass=15 total=15"
	expectOut 'PASS id9 switched to 1'
	expectOut 'PASS id9 switched back to 0'
	expectOut 'domain=id9 original=0 outcome=switched'
}

case_p5_toggle_default_zero2w() {
	p5Toggle
	p5AddDom id9 0
	echo 0 >"$STUB_STATE/power.orig/id9"
	runTool phase5-power.sh --toggle
	expectRc 0
	expectResult $p5Name "pass=16 total=16"
	expectOut 'profile: Raspberry Pi Zero 2 W'
	expectOut 'PASS toggle domain for this board (id9)'
	expectOut 'domain=id9 original=0 outcome=switched'
}

case_p5_toggle_default_pi4() {
	p5Toggle
	setOid dev.rpipower.0.board "Raspberry Pi 4 Model B"
	p5AddDom id9 0
	echo 0 >"$STUB_STATE/power.orig/id9"
	runTool phase5-power.sh --toggle
	expectRc 0
	expectOut 'PASS toggle domain for this board (id9)'
	expectOut 'domain=id9 original=0 outcome=switched'
}

case_p5_toggle_default_pi3_refused() {
	p5Toggle
	setOid dev.rpipower.0.board "Raspberry Pi 3 Model B"
	p5AddDom i2c0 0
	printf '%s\n' "$p5Eio" >"$STUB_STATE/setfail/$p5Dom.i2c0.enable"
	runTool phase5-power.sh --toggle
	expectRc 3
	expectResult $p5Name "pass=13 total=13"
	expectOut 'PASS toggle domain for this board (i2c0)'
	expectOut 'domain=i2c0 original=0 outcome=refused'
}

case_p5_toggle_default_unknown_board() {
	p5Toggle
	dropOid dev.rpipower.0.board
	runTool phase5-power.sh --toggle
	expectRc 1
	expectOut 'FAIL toggle domain for this board (none)'
	expect "nothing written" sh -c "! grep -q 'enable=' '$STUB_STATE/calls'"
	expectClean
}

case_p5_toggle_not_restored() {
	p5Toggle
	setFlag power.norestore
	rm -f "$STUB_STATE/val/$p5Dom.uart0.state"
	# baseline, fields, original, after the switch, after the back-switch,
	# after the reload: the reload finds the domain still on
	setSeq $p5Dom.uart0.state 0 0 0 1 0 1
	runTool phase5-power.sh --toggle uart0
	expectRc 1
	expectOut 'FAIL state of uart0 equals the one before (0)'
}

case_p5_toggle_unload_and_reload_fail() {
	p5Toggle
	markFail kfail unload.rpipower
	runTool phase5-power.sh --toggle uart0
	expectRc 1
	expectOut 'FAIL rpipower unloads'
	newCase
	p5Toggle
	failNthLoad rpipower 2
	runTool phase5-power.sh --toggle uart0
	expectRc 1
	expectOut 'FAIL rpipower loads again'
}
