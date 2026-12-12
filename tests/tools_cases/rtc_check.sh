#!/bin/sh
# Cases of tools/rtc-check.sh.  Sourced by test_tools.sh.

rtName=rtc-check

# rtBase: efirtc attached, boot time before now, clock writes enabled, the
# power button set to NONE.
rtBase() {
	printf '%s\n' 'efirtc0: <EFI Realtime Clock> on nexus0' 'other line' \
	    >"$STUB_STATE/dmesg.out"
	printf '%s\n' 'efirtc0 pnpinfo' 'acpi_button0 pnpinfo' \
	    >"$STUB_STATE/devinfo.out"
	setOid kern.boottime '{ sec = 500, usec = 0 } Thu Jan  1 00:08:20 1970'
	setOid machdep.disable_rtc_set 0
	setOid hw.acpi.power_button_state NONE
	echo 1000 >"$STUB_STATE/clock"
	export RPISOC_OWNER_PRESENT=1
	export RPISOC_BOOT_LOG="$STUB_STATE/dmesg.boot"
}

case_rt_survey_pass() {
	rtBase
	runTool rtc-check.sh
	expectRc 0
	expectResult $rtName "pass=6 total=6"
	expectOut 'STEP efirtc PASS efirtc present in dmesg'
	expectOut 'STEP tod PASS no time-of-day warning'
	expectOut 'STEP dev-rtc PASS 1 rtc lines in devinfo'
	expectOut 'STEP dev-button PASS 1 button lines in devinfo'
	expectOut 'STEP clock PASS now=1000 boottime=500'
	expectOut 'machdep.disable_rtc_set=0'
	expect "no clock set, no kld" sh -c "! grep -q 'date -u [0-9]\\|^kld' '$STUB_STATE/calls'"
}

case_rt_plain_boottime_number() {
	rtBase
	setOid kern.boottime 500
	runTool rtc-check.sh
	expectOut 'STEP clock PASS now=1000 boottime=500'
}

case_rt_no_efirtc() {
	rtBase
	echo 'nothing here' >"$STUB_STATE/dmesg.out"
	runTool rtc-check.sh
	expectRc 1
	expectOut 'STEP efirtc FAIL no efirtc line in dmesg'
}

case_rt_efirtc_only_in_boot_log() {
	rtBase
	echo 'nothing here' >"$STUB_STATE/dmesg.out"
	echo 'efirtc0: registered as a time-of-day clock, resolution 1.000000s' \
	    >"$STUB_STATE/dmesg.boot"
	runTool rtc-check.sh
	expectRc 0
	expectOut 'STEP efirtc PASS'
	expectOut 'STEP tod PASS'
}

case_rt_time_of_day_warning() {
	rtBase
	echo 'Warning: no time-of-day clock registered, system time will not be set accurately' >>"$STUB_STATE/dmesg.out"
	runTool rtc-check.sh
	expectRc 1
	expectOut 'STEP tod FAIL'
}

case_rt_clock_before_boottime() {
	rtBase
	setOid kern.boottime 5000
	runTool rtc-check.sh
	expectRc 1
	expectOut 'STEP clock FAIL now=1000 boottime=5000'
	dropOid kern.boottime
	runTool rtc-check.sh
	expectOut 'STEP clock FAIL now=100[0-9] boottime=na'
}

case_rt_dry_run() {
	runTool rtc-check.sh -n -b
	expectRc 0
	expectOut '^DRY dmesg | grep -i efirtc'
	expectOut 'refuse unless NONE or RPISOC_BUTTON_OK=1'
	expectOut '^RESULT rtc-check pass=0 total=0 dryRun=1'
	runTool rtc-check.sh -n -w /x/saved
	expectOut 'date -u +%s > /x/saved'
	RPISOC_OFF_MIN=5 runTool rtc-check.sh -n -c /x/saved
	expectOut 'RPISOC_OFF_MIN\*60 within 120 s'
	expect "no stub called" sh -c "[ ! -s '$STUB_STATE/calls' ]"
}

case_rt_usage_and_root() {
	runTool rtc-check.sh --bogus
	expectRc 2
	expectOut 'usage: rtc-check.sh'
	runTool rtc-check.sh extra
	expectRc 2
	runTool rtc-check.sh -w a -c b
	expectRc 2
	runTool rtc-check.sh -b -w a
	expectRc 2
	runTool rtc-check.sh -b -c a
	expectRc 2
	RPISOC_RTC_TOL=x runTool rtc-check.sh
	expectRc 2
	runTool rtc-check.sh -c /x
	expectRc 2
	expectOut 'RPISOC_OFF_MIN must be a positive integer'
	rtBase
	STUB_UID=4 runTool rtc-check.sh
	expectRc 2
	expectOut 'must run as root'
}

case_rt_write_pass() {
	rtBase
	runTool rtc-check.sh -w "$work/saved"
	expectRc 0
	expectResult $rtName "pass=8 total=8"
	expectOut 'STEP write PASS saved 1000 to'
	expectOut 'STEP write-error PASS no CLOCK_SETTIME error after 5 s'
	expectOut 'RPISOC_OFF_MIN=<minutes> rtc-check.sh -c'
	expectCall 'sleep 5'
	expectCall 'date -u 10'
	expect "file holds the time" grep -qx 'savedEpoch=1000' "$work/saved"
}

case_rt_write_needs_owner() {
	rtBase
	RPISOC_OWNER_PRESENT=0 runTool rtc-check.sh -w "$work/saved2"
	expectRc 2
	expectOut 'RPISOC_OWNER_PRESENT=1'
	expect "no file" sh -c "[ ! -e '$work/saved2' ]"
}

case_rt_write_refused_when_disabled() {
	rtBase
	setOid machdep.disable_rtc_set 1
	runTool rtc-check.sh -w "$work/saved3"
	expectRc 3
	expectOut "STEP write PASS stopped: machdep.disable_rtc_set is '1'"
	expectOut 'outcome=stopped'
	expect "no file, clock untouched" sh -c "[ ! -e '$work/saved3' ] && ! grep -q 'date -u [0-9]' '$STUB_STATE/calls'"
}

case_rt_write_file_unwritable() {
	rtBase
	runTool rtc-check.sh -w /nonexistent-dir/saved
	expectRc 2
	expectOut 'cannot write'
}

case_rt_write_settime_error() {
	rtBase
	echo 'efirtc0: CLOCK_SETTIME error 3' >"$STUB_STATE/dmesg.after"
	runTool rtc-check.sh -w "$work/saved4"
	expectRc 1
	expectOut 'STEP write-error FAIL the RTC write failed'
}

case_rt_compare_pass_and_boundary() {
	rtBase
	echo savedEpoch=100 >"$work/cmp"
	setOid kern.boottime '{ sec = 460, usec = 0 }'
	RPISOC_OFF_MIN=5 runTool rtc-check.sh -c "$work/cmp"
	expectRc 0
	expectOut 'STEP drift PASS saved=100 offMin=5 boottime=460 expected=400 driftS=60.0000 tolS=120'
	setOid kern.boottime '{ sec = 520, usec = 0 }'
	RPISOC_OFF_MIN=5 runTool rtc-check.sh -c "$work/cmp"
	expectOut 'STEP drift PASS .*driftS=120.0000'
}

case_rt_compare_drift_too_big() {
	rtBase
	echo savedEpoch=100 >"$work/cmp"
	setOid kern.boottime '{ sec = 521, usec = 0 }'
	RPISOC_OFF_MIN=5 runTool rtc-check.sh -c "$work/cmp"
	expectRc 1
	expectOut 'STEP drift FAIL .*driftS=121.0000'
}

case_rt_compare_rtc_lost() {
	rtBase
	echo savedEpoch=900 >"$work/cmp"
	setOid kern.boottime '{ sec = 500, usec = 0 }'
	RPISOC_OFF_MIN=5 runTool rtc-check.sh -c "$work/cmp"
	expectRc 1
	expectOut 'STEP drift FAIL boottime before the saved time: the RTC did not keep the time'
}

case_rt_compare_bad_file() {
	rtBase
	echo junk >"$work/cmp"
	RPISOC_OFF_MIN=5 runTool rtc-check.sh -c "$work/cmp"
	expectRc 2
	expectOut 'no savedEpoch'
	RPISOC_OFF_MIN=5 runTool rtc-check.sh -c /nonexistent
	expectRc 2
}

case_rt_button_pass() {
	rtBase
	echo 'acpi_button0: power button pressed' >"$STUB_STATE/dmesg.after"
	RPISOC_BUTTON_SECS=3 runTool rtc-check.sh -b
	expectRc 0
	expectResult $rtName "pass=7 total=7"
	expectOut 'new: acpi_button0: power button pressed'
	expectOut 'STEP button PASS'
	expectOut 'powerButtonState=NONE'
	expectCall 'sleep 3'
}

case_rt_button_no_event() {
	rtBase
	runTool rtc-check.sh -b
	expectRc 1
	expectOut 'STEP button FAIL no button line in dmesg'
}

case_rt_button_refused_state() {
	rtBase
	setOid hw.acpi.power_button_state S5
	runTool rtc-check.sh -b
	expectRc 2
	expectOut "power_button_state is 'S5' and a press may shut the board down"
	expectNoOut 'press the power button once now'
	dropOid hw.acpi.power_button_state
	runTool rtc-check.sh -b
	expectRc 2
	expectOut "is 'unreadable'"
}

case_rt_button_override_and_owner() {
	rtBase
	setOid hw.acpi.power_button_state S5
	echo 'button event' >"$STUB_STATE/dmesg.after"
	RPISOC_BUTTON_OK=1 runTool rtc-check.sh -b
	expectRc 0
	expectOut 'powerButtonState=S5'
	RPISOC_OWNER_PRESENT=0 runTool rtc-check.sh -b
	expectRc 2
	expectOut 'RPISOC_OWNER_PRESENT=1'
}
