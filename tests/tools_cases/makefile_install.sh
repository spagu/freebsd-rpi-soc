# Cases for the top-level Makefile install and uninstall targets.  The
# driver Makefiles are stubs (bsd.kmod.mk needs FreeBSD): the stub install
# fails like install(1) when KMODDIR is missing, and a kldxref stub writes
# linker.hints listing the .ko files in the directory.

mkRepo() {
	repo=$work/repo
	rm -rf "$repo" "$work/stage"
	mkdir -p "$repo/man" "$repo/driver"
	cp "$here/../Makefile" "$repo/Makefile"
	for m in rpitemp rpifreq rpiwdog rpirng rpipower rpigio rpiclk rpibscs rpiauxspi rpipmic; do
		: >"$repo/man/$m.4"
		mkdir -p "$repo/driver/$m"
		printf 'install:\n\t: >"$(DESTDIR)$(KMODDIR)/%s.ko"\n' "$m" \
		    >"$repo/driver/$m/Makefile"
	done
	stub kldxref <<'EOF2'
echo "kldxref $*" >>"$S/calls"
ls "$1"/*.ko 2>/dev/null >"$1/linker.hints"
exit 0
EOF2
	stage=$work/stage
	kmod=$stage/boot/modules
}

runMake() { # target [make args]
	(cd "$repo" && PATH="$work/bin:$PATH" make "$@" DESTDIR="$stage" \
	    KMODDIR=/boot/modules MANDIR=/man4 >"$work/out" 2>&1)
	rc=$?
}

case_mk_install_creates_kmoddir() {
	mkRepo
	runMake install
	expectRc 0
	expect "ten modules installed" test "$(ls "$kmod" | grep -c '\.ko$')" -eq 10
	expect "man pages installed" test -f "$stage/man4/rpipower.4"
	expect "rpiclk installed" test -f "$kmod/rpiclk.ko" -a -f "$stage/man4/rpiclk.4"
}

case_mk_uninstall_keeps_hints_for_others() {
	mkRepo
	runMake install
	: >"$kmod/rp1fan.ko"
	runMake uninstall KLDXREF="$work/bin/kldxref"
	expectRc 0
	expect "our modules removed" test -z "$(ls "$kmod" | grep '^rpi.*\.ko$')"
	expect "other module kept" test -f "$kmod/rp1fan.ko"
	expect "hints rewritten for the rest" grep -q rp1fan.ko "$kmod/linker.hints"
	expect "hints no longer name ours" test -z "$(grep rpitemp "$kmod/linker.hints")"
	expectCall "kldxref $kmod"
}

case_mk_uninstall_removes_hints_when_empty() {
	mkRepo
	runMake install
	echo stale >"$kmod/linker.hints"
	runMake uninstall KLDXREF="$work/bin/kldxref"
	expectRc 0
	expect "hints removed with the last module" test ! -e "$kmod/linker.hints"
}

case_mk_uninstall_without_kldxref() {
	mkRepo
	runMake install
	: >"$kmod/rp1fan.ko"
	echo stale >"$kmod/linker.hints"
	runMake uninstall KLDXREF=/nonexistent/kldxref
	expectRc 0
	expect "hints left alone" test -f "$kmod/linker.hints"
	expect "kldxref not run" test -z "$(grep kldxref "$STUB_STATE/calls")"
}
