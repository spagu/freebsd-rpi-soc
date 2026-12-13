#!/bin/sh
# Cases of tools/wlon-cycle.sh.  Sourced by test_tools.sh.

# The commands the script uses that the harness does not stub yet.  The
# network is "up" while $S/net.up exists: a store of 0 to pin 28 (gpioctl
# stub) removes it, `ifconfig wlan0 create` brings it back when pin 28 is 1,
# after $S/net.skip creates that did not take.
stub ping <<'EOF2'
echo "ping $*" >>"$S/calls"
[ -f "$S/net.up" ]
EOF2

stub route <<'EOF2'
echo "route $*" >>"$S/calls"
printf '   route to: default\n    gateway: 192.0.2.1\n'
EOF2

stub ifconfig <<'EOF2'
echo "ifconfig $*" >>"$S/calls"
case "$*" in
"wlan0 create "*)
	skip=$(cat "$S/net.skip" 2>/dev/null || echo 0)
	if [ "$skip" -gt 0 ]; then
		echo $((skip - 1)) >"$S/net.skip"
	elif [ "$(cat "$S/gio.pin28" 2>/dev/null)" = 1 ]; then
		touch "$S/net.up"
	fi
	echo "ifconfig: create noise" >&2
	;;
"wlan0 destroy") rm -f "$S/net.up" ;;
"wlan0")
	[ ! -f "$S/net.up" ] || printf '\tstatus: associated\n'
	;;
esac
exit 0
EOF2

stub daemon <<'EOF2'
echo "daemon $*" >>"$S/calls"
[ ! -f "$S/daemon.fail" ]
EOF2

stub reboot <<'EOF2'
echo "reboot" >>"$S/calls"
EOF2

stub sync <<'EOF2'
echo "sync" >>"$S/calls"
EOF2

stub uname <<'EOF2'
echo 15.1-RELEASE
EOF2

# wcBase: a Pi 5 whose network is up, rpigio not loaded, rpigio's controller
# gpioc0 with pin 28 named WL_ON at level 1, the scratch directory for
# the logs and the device nodes.
wcBase() {
	rm -rf "$STUB_STATE/builtin" "$STUB_STATE/kfail" "$STUB_STATE/loaded" \
	    "$STUB_STATE/val" "$STUB_STATE/kenv"
	rm -f "$STUB_STATE"/gio.* "$STUB_STATE"/net.* "$STUB_STATE/daemon.fail"
	mkdir -p "$STUB_STATE/kfail" "$STUB_STATE/loaded" "$STUB_STATE/val"
	: >"$STUB_STATE/calls"
	mkdir -p "$STUB_STATE/kenv"
	echo "Raspberry Pi 5 Model B" >"$STUB_STATE/kenv/smbios.system.product"
	: >"$STUB_STATE/net.up"
	printf 'pin 20:\t1\tPWR_GPIO<IN>\npin 28:\t1\tWL_ON<OUT>\npin 29:\t0\tBT_ON<IN>\n' >"$STUB_STATE/gio.list"
	echo 1 >"$STUB_STATE/gio.pin28"
	setOid dev.gpio.0.state 'attached: data 0x90108002 dir 0xefffffff'
	setOid 'dev.gpio.0.%desc' 'Raspberry Pi 5 GIO bank 0'
	mkdir -p "$work/gdev" "$work/wlon"
	: >"$work/gdev/gpioc0"
	rm -f "$work/wlon"/*
	export RPISOC_DEV_DIR="$work/gdev"
	export RPISOC_WLON_DIR="$work/wlon"
	export RPISOC_WLON_WAIT=6
}

# wcRun [ARG...]: wlon-cycle.sh in the run mode with the gateway given.
wcRun() { runTool wlon-cycle.sh -r -g 192.0.2.1 "$@"; }

case_wc_dry_run() {
	runTool wlon-cycle.sh -n
	expectRc 0
	expectOut 'plan: daemon -f dead-man (-m): restart after 480 s'
	expectOut 'plan: gpioctl -f <gpioc> 28 0; sleep 15'
	expectOut 'plan: logs in /root/wlon-cycle'
	expect "nothing was run" sh -c "! grep -q '^kld\\|^gpioctl\\|^daemon\\|^reboot\\|^kenv\\|^ifconfig' '$STUB_STATE/calls'"
}

case_wc_usage_and_root() {
	runTool wlon-cycle.sh extra
	expectRc 2
	expectOut 'usage: wlon-cycle.sh'
	runTool wlon-cycle.sh -x
	expectRc 2
	RPISOC_WLON_LOW=0 runTool wlon-cycle.sh -n
	expectRc 2
	expectOut 'seconds must be positive integers'
	RPISOC_WLON_DEADMAN=x runTool wlon-cycle.sh -n
	expectRc 2
	STUB_UID=1000 runTool wlon-cycle.sh
	expectRc 2
	expectOut 'must run as root'
}

case_wc_launch_starts_both_jobs() {
	wcBase
	echo old >"$work/wlon/run.log"
	echo old >"$work/wlon/deadman.log"
	: >"$work/wlon/net-ok"
	runTool wlon-cycle.sh
	expectRc 0
	expectOut 'started; follow'
	expectCall "daemon -f -p $work/wlon/deadman.pid -o $work/wlon/deadman.log sh .*wlon-cycle.sh -m -g 192.0.2.1"
	expectCall "daemon -f -p $work/wlon/run.pid -o $work/wlon/run.log sh .*wlon-cycle.sh -r -g 192.0.2.1"
	expect "old logs and net-ok removed" sh -c "! [ -e '$work/wlon/run.log' ] && ! [ -e '$work/wlon/deadman.log' ] && ! [ -e '$work/wlon/net-ok' ]"
	expectCall 'ping -c 1 -t 2 192.0.2.1'
	expect "nothing else started" sh -c "! grep -q '^kld\\|^gpioctl\\|^reboot' '$STUB_STATE/calls'"
}

case_wc_launch_refused() {
	wcBase
	echo "Raspberry Pi 4 Model B" >"$STUB_STATE/kenv/smbios.system.product"
	runTool wlon-cycle.sh
	expectRc 3
	expectOut 'only on the Raspberry Pi 5 Model B'
	wcBase
	markLoadedBuiltin
	runTool wlon-cycle.sh
	expectRc 3
	expectOut 'rpigio is loaded'
	wcBase
	rm -f "$STUB_STATE/net.up"
	runTool wlon-cycle.sh
	expectRc 3
	expectOut 'default gateway does not answer'
	wcBase
	echo $$ >"$work/wlon/deadman.pid"
	runTool wlon-cycle.sh
	expectRc 3
	expectOut 'a deadman job of an earlier start is still running'
	wcBase
	echo $$ >"$work/wlon/run.pid"
	runTool wlon-cycle.sh
	expectRc 3
	expectOut 'a run job of an earlier start is still running'
	expect "no daemon started" sh -c "! grep -q '^daemon' '$STUB_STATE/calls'"
}

case_wc_launch_stale_pid_file_and_daemon_failure() {
	wcBase
	echo 999999 >"$work/wlon/run.pid"
	runTool wlon-cycle.sh
	expectRc 0
	wcBase
	setFlag daemon.fail
	runTool wlon-cycle.sh
	expectRc 2
	expect "no second daemon after the first failed" sh -c "[ \"\$(grep -c '^daemon' '$STUB_STATE/calls')\" = 1 ]"
	wcBase
	rm -rf "$work/wlon"
	: >"$work/wlon"
	runTool wlon-cycle.sh
	expectRc 2
	rm -f "$work/wlon"
	wcBase
	printf '%s\n' 'echo "daemon $*" >>"$S/calls"' '[ "$(grep -c "^daemon" "$S/calls")" -lt 2 ]' >"$work/daemon2"
	cp "$work/bin/daemon" "$work/bin/daemon.orig"
	{ printf '#!/bin/sh\nS=$STUB_STATE\n'; cat "$work/daemon2"; } >"$work/bin/daemon"
	runTool wlon-cycle.sh
	expectRc 2
	cp "$work/bin/daemon.orig" "$work/bin/daemon"
}

case_wc_deadman() {
	wcBase
	: >"$work/wlon/net-ok"
	runTool wlon-cycle.sh -m -g 192.0.2.1
	expectRc 0
	expectOut 'net-ok found, cancelled'
	expect "no restart" sh -c "! grep -q '^reboot' '$STUB_STATE/calls'"
	wcBase
	RPISOC_WLON_DEADMAN=10 runTool wlon-cycle.sh -m -g 192.0.2.1
	expectRc 0
	expectOut 'gateway answers, no restart'
	expect "no restart when the gateway answers" sh -c "! grep -q '^reboot' '$STUB_STATE/calls'"
	wcBase
	rm -f "$STUB_STATE/net.up"
	RPISOC_WLON_DEADMAN=10 runTool wlon-cycle.sh -m -g 192.0.2.1
	expectRc 1
	expectOut 'network still down after 10 s, restarting the board'
	expectCall '^reboot'
	expectCall '^sync'
}

case_wc_run_pass() {
	wcBase
	wcRun
	expectRc 0
	expectOut 'rpigio is dev.gpio.0, '"$work"'/gdev/gpioc0'
	expectOut "STATE 1 before: pin28=- rpigio='-' wlan0='associated' gateway=up"
	expectOut "STATE 2 rpigio-loaded: pin28=1 rpigio='attached: data 0x90108002 dir 0xefffffff'"
	expectOut "STATE 3 low-0s: pin28=0 .* wlan0='none' gateway=down"
	expectOut "STATE 5 high: pin28=1 .* gateway=down"
	expectOut "STATE 6 after-recovery: pin28=1 .* wlan0='associated' gateway=up"
	expectOut "STATE 7 end: pin28=- rpigio='-'"
	expectOut 'network is back, net-ok written'
	expectOut '    pin 28:'
	expectCall 'kenv hw.rpigio.write=1'
	expectCall 'kldload rpigio'
	expectCall 'gpioctl -f '"$work"'/gdev/gpioc0 28 0'
	expectCall 'gpioctl -f '"$work"'/gdev/gpioc0 28 1'
	expectCall 'sleep 15'
	expectCall 'service wpa_supplicant stop wlan0'
	expectCall 'service dhclient stop wlan0'
	expectCall 'ifconfig wlan0 destroy'
	expectCall 'ifconfig wlan0 create wlandev cywfm0 country GB'
	expectCall 'service netif start wlan0'
	expectCall 'kenv -u hw.rpigio.write'
	expect "net-ok exists" test -f "$work/wlon/net-ok"
	expect "order: pin low, pin high, recovery, rpigio unload" sh -c \
	    "grep -n -e 'gpioctl -f .* 28 0' -e 'gpioctl -f .* 28 1' -e 'ifconfig wlan0 create' -e 'kldunload rpigio' '$STUB_STATE/calls' | cut -d: -f1 | sort -c -n"
	expect "rpigio unloaded, cywfm loaded again" sh -c "[ ! -e '$STUB_STATE/loaded/rpigio' ] && [ -e '$STUB_STATE/loaded/cywfm' ]"
}

case_wc_run_country_and_module_overrides() {
	wcBase
	RPISOC_WLON_COUNTRY=DE RPISOC_WLON_RPIGIO=/tmp/rpigio.ko wcRun
	expectRc 0
	expectCall 'kldload /tmp/rpigio.ko'
	expectCall 'ifconfig wlan0 create wlandev cywfm0 country DE'
}

case_wc_run_second_recovery() {
	wcBase
	echo 1 >"$STUB_STATE/net.skip"
	wcRun
	expectRc 0
	expectOut 'gateway not back after 6 s, second recovery'
	expectOut 'STATE 6 first-recovery-failed'
	expectOut 'STATE 7 after-recovery: .* gateway=up'
	expect "net-ok exists" test -f "$work/wlon/net-ok"
}

case_wc_run_network_stays_down() {
	wcBase
	echo 5 >"$STUB_STATE/net.skip"
	wcRun
	expectRc 1
	expectOut 'second recovery'
	expectOut 'STATE 8 end: pin28=- rpigio=.-.'
	expectNoOut 'net-ok written'
	expect "no net-ok: the dead-man will restart" sh -c "! [ -e '$work/wlon/net-ok' ]"
	expectCall 'kldunload rpigio'
}

case_wc_run_refusals() {
	wcBase
	markLoadedBuiltin
	wcRun
	expectRc 3
	expectOut 'rpigio is loaded; hw.rpigio.write cannot change'
	expect "pin untouched" sh -c "! grep -q '^gpioctl\\|^kenv' '$STUB_STATE/calls'"
	wcBase
	failNthLoad rpigio ""
	wcRun
	expectRc 1
	expectOut 'kldload rpigio failed'
	expectCall 'kenv -u hw.rpigio.write'
	wcBase
	printf 'pin 20:\t1\tPWR_GPIO<IN>\npin 28:\t1\tpin28<OUT>\n' >"$STUB_STATE/gio.list"
	wcRun
	expectRc 3
	expectOut 'no gpioc unit names pin 28 WL_ON'
	expectCall 'kldunload rpigio'
	expect "pin never stored" sh -c "! grep -q 'gpioctl -f .* 28 [01]$' '$STUB_STATE/calls'"
	wcBase
	rm -f "$STUB_STATE/val/dev.gpio.0.%desc"
	wcRun
	expectRc 3
	expectOut 'no gpioc unit names pin 28 WL_ON'
	wcBase
	echo 0 >"$STUB_STATE/gio.pin28"
	wcRun
	expectRc 3
	expectOut 'pin 28 does not read 1 before the change'
	expectCall 'kldunload rpigio'
	expect "no store" sh -c "! grep -q 'gpioctl -f .* 28 [01]$' '$STUB_STATE/calls'"
	wcBase
	setFlag gio.readfail
	wcRun
	expectRc 3
	expectOut 'pin 28 does not read 1'
}

case_wc_run_unreadable_state() {
	wcBase
	markFail fail dev.gpio.0.state
	wcRun
	expectRc 0
	expectOut "STATE 2 rpigio-loaded: pin28=1 rpigio='unreadable'"
}

case_wc_run_skips_other_nodes() {
	wcBase
	: >"$work/gdev/gpioc9"
	rm -f "$work/gdev/gpioc0"
	printf 'pin 28:\t1\tother\n' >"$STUB_STATE/gio.list"
	wcRun
	expectRc 3
	rm -rf "$work/gdev/gpioc*"
	wcBase
	rmdir "$work/gdev" 2>/dev/null
	RPISOC_DEV_DIR="$work/nosuch" wcRun
	expectRc 3
}
