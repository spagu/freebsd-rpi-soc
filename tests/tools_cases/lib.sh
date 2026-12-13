#!/bin/sh
# Cases of tools/lib.sh called directly from small scripts that source a
# copy of it.  Sourced by test_tools.sh.

# runAdhoc: the script on stdin sources lib.sh from a fake tree that has
# driver/rpitemp/rpitemp.ko, and runs with the stubs first in PATH.
runAdhoc() {
	fake=$work/fake
	mkdir -p "$fake/tools" "$fake/driver/rpitemp"
	cp "$tools/lib.sh" "$tools/lib-stats.sh" "$tools/lib-operator.sh" "$tools/lib-jumper.sh" "$fake/tools/"
	: >"$fake/driver/rpitemp/rpitemp.ko"
	mkdir -p "$fake/tools/softwire"
	: >"$fake/tools/softwire/softwire.ko"
	{ printf '. "$(dirname "$0")/lib.sh"\ntoolInit adhoc\n'; cat; } >"$fake/tools/adhoc.sh"
	PATH="$work/bin:$PATH" sh "$fake/tools/adhoc.sh" >"$work/out" 2>&1
	rc=$?
}

case_lib_modulePath() {
	mkdir -p "$work/mods"
	: >"$work/mods/foo.ko"
	runAdhoc <<EOT
modulePath rpitemp
modulePath softwire
RPISOC_MODDIR="$work/mods" modulePath foo
RPISOC_MODDIR="$work/mods" modulePath bar
RPISOC_MODDIR="$work/mods" modulePath rpitemp
toolFinish
EOT
	expectOut "/fake/driver/rpitemp/rpitemp.ko"
	expectOut "/fake/tools/softwire/softwire.ko"
	expectOut "$work/mods/foo.ko"
	expectOut '^bar$'
}

case_lib_load_unload() {
	runAdhoc <<'EOT'
loadModule rpitemp && echo LOADED
loadModule rpitemp || echo ALREADY
moduleLoaded rpitemp && echo ISLOADED
unloadModule rpitemp && echo UNLOADED
unloadModule rpitemp || echo UNLOADFAIL
toolFinish
EOT
	expectOut '^LOADED$'
	expectOut 'rpitemp is already loaded'
	expectOut '^ALREADY$'
	expectOut '^UNLOADED$'
	expectOut '^UNLOADFAIL$'
	expectRc 0
}

case_lib_load_fails() {
	markFail kfail load.rpitemp
	runAdhoc <<'EOT'
loadModule rpitemp || echo LOADFAIL
toolFinish
EOT
	expectOut '^LOADFAIL$'
	expectResult adhoc "pass=1 total=1"
}

case_lib_cycle_ok_without_hook() {
	runAdhoc <<'EOT'
loadModule rpitemp
cycleModule rpitemp 2 0 && echo CYCLED
echo "fail=$rpisocCycleFail"
toolFinish
EOT
	expectOut '^CYCLED$'
	expectOut '^fail=0$'
}

case_lib_cycle_failures() {
	failNthLoad rpitemp 2
	runAdhoc <<'EOT'
loadModule rpitemp
cycleModule rpitemp 2 0 || echo "LOADFAIL fail=$rpisocCycleFail"
hookNo() { return 1; }
toolFinish
EOT
	expectOut '^LOADFAIL fail=1$'
}

case_lib_cycle_unload_and_hook_failures() {
	markLoaded rpitemp
	runAdhoc <<'EOT'
rpisocLoaded="rpitemp"
hookNo() { return 1; }
cycleModule rpitemp 2 0 hookNo || echo "HOOKFAIL fail=$rpisocCycleFail"
toolFinish
EOT
	expectOut '^HOOKFAIL fail=1$'
	expectOut 'cycle 1 of 2: hookNo'
	newCase
	markFail kfail unload.rpitemp
	markLoaded rpitemp
	runAdhoc <<'EOT'
rpisocLoaded="rpitemp"
cycleModule rpitemp 2 0 || echo "UNLOADFAIL fail=$rpisocCycleFail"
toolFinish
EOT
	expectOut '^UNLOADFAIL fail=1$'
}

case_lib_numbers() {
	runAdhoc <<'EOT'
for v in 5 1.5 -3 1. abc ""; do isNumber "$v" && echo "num[$v]" || echo "not[$v]"; done
numLe 1 2 && echo le-yes; numLe 3 2 || echo le-no; numLe na 2 || echo le-na
numGt 3 2 && echo gt-yes; numGt 2 3 || echo gt-no
numEq 2.0 2 && echo eq-yes; numEq 2 3 || echo eq-no
toolFinish
EOT
	expectOut '^num\[5\]$'
	expectOut '^num\[1.5\]$'
	expectOut '^num\[-3\]$'
	expectOut '^not\[1.\]$'
	expectOut '^not\[abc\]$'
	expectOut '^not\[\]$'
	for w in le-yes le-no le-na gt-yes gt-no eq-yes eq-no; do expectOut "^$w$"; done
}

case_lib_need() {
	runAdhoc <<'EOT'
needUint X 5
needNumber Y 1.5
echo OKAY
needUint X ""
EOT
	expectOut '^OKAY$'
	expectRc 2
	expectOut 'X must be a positive integer'
	runAdhoc <<'EOT'
needUint X 0
EOT
	expectRc 2
	runAdhoc <<'EOT'
needUint X 12a
EOT
	expectRc 2
	runAdhoc <<'EOT'
needNumber Y abc
EOT
	expectRc 2
}

case_lib_cleanup_hook_failure() {
	runAdhoc <<'EOT'
bad() { return 1; }
good() { echo GOODHOOK; }
onCleanup good
onCleanup bad
toolFinish
EOT
	expectRc 1
	expectOut 'FAIL everything restored'
	expectOut '^GOODHOOK$'
}

case_lib_hook_order_and_modules() {
	runAdhoc <<'EOT'
h1() { echo HOOK1; }
h2() { echo HOOK2; }
onCleanup h1
onCleanup h2
loadModule rpitemp
loadModule rpifreq
toolFinish
EOT
	expectOut 'unloaded rpifreq'
	expect "newest hook first" sh -c "grep -n '^HOOK' '$work/out' | head -1 | grep -q HOOK2"
	expect "newest module first" sh -c "grep '^kldunload' '$STUB_STATE/calls' | head -1 | grep -q rpifreq"
	expectClean
}

case_lib_exit_paths() {
	runAdhoc <<'EOT'
exit 0
EOT
	expectRc 1
	expectOut 'RESULT adhoc pass=0 total=0 aborted=1'
	runAdhoc <<'EOT'
exit 3
EOT
	expectRc 3
}

case_lib_signals() {
	runAdhoc <<'EOT'
kill -INT $$
EOT
	expectRc 130
	runAdhoc <<'EOT'
kill -HUP $$
EOT
	expectRc 129
}

case_lib_check_and_mustpass() {
	runAdhoc <<'EOT'
check "first" true
check "second" false || echo CONTINUED
addExtra a=1
addExtra b=2
mustPass "third" false
echo NOTREACHED
EOT
	expectRc 1
	expectOut '^CONTINUED$'
	expectNoOut 'NOTREACHED'
	expectResult adhoc "pass=2 total=4"
	expectOut 'a=1 b=2'
}
