#!/bin/sh
# Phase 0, Pi 5: reconnaissance.  READ ONLY: nothing is loaded or changed;
# the only writes go to the output directory.
#
#   phase0-recon.sh BOOT_DIR OUT_DIR
#
# BOOT_DIR: the boot partition directory with the firmware's *.dtb files.
# OUT_DIR:  gets one <name>.dts per DTB, phase0-report.txt, acpi-perf.txt,
#           devinfo-firmware.txt and vcio.txt.
#
# Collected:
#   - per DTB (dtc -I dtb -O dts): path, compatible, reg and dma-ranges of
#     the nodes whose name or compatible matches power management, watchdog,
#     rng, mailbox or firmware (RPISOC_DT_PATTERN overrides the pattern);
#   - acpidump -dt, grepped for the CPU performance objects
#     (_CPC, _PSS, _PCT, _PPC, _PSD);
#   - devinfo, grepped for "firmware";
#   - ls -l of RPISOC_VCIO (/dev/vcio).
# Pass: the directory has DTBs, dtc converts every one and some node
# matches, acpidump and devinfo run.  No _CPC or no /dev/vcio is an answer,
# not a failure; the counts are in RESULT (cpc=, pss=, nodes=, vcio=).
#
# Needs root (acpidump).

# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"
toolInit phase0-recon

bootDir=${1:-}
outDir=${2:-}
vcio=${RPISOC_VCIO:-/dev/vcio}
pattern='power|(^|[^a-z])pm([^a-z]|$)|watchdog|wdt|rng|mailbox|mbox|firmware'
[ -z "${RPISOC_DT_PATTERN:-}" ] || pattern=$RPISOC_DT_PATTERN

[ -n "$bootDir" ] && [ -n "$outDir" ] ||
    toolDie 2 "usage: phase0-recon.sh BOOT_DIR OUT_DIR"
[ -d "$bootDir" ] || toolDie 2 "$bootDir is not a directory"
[ "$bootDir" != "$outDir" ] || toolDie 2 "OUT_DIR must differ from BOOT_DIR"
requireRoot
mkdir -p "$outDir" || toolDie 2 "cannot create $outDir"
report=$outDir/phase0-report.txt
: >"$report"

# nodeFacts: dts on stdin -> one line per matching node.
nodeFacts() {
	awk -v pat="$pattern" '
	function flush(   text) {
		text = tolower(name[d] " " prop["compatible", d])
		if (text ~ pat)
			printf "node=%s compatible=%s reg=%s dma-ranges=%s\n", path(),
			    prop["compatible", d], prop["reg", d], prop["dma-ranges", d]
	}
	function path(   i, p) {
		p = ""
		for (i = 1; i <= d; i++) p = p ((name[i] == "/") ? "" : "/" name[i])
		return (p == "") ? "/" : p
	}
	function clean(v) {
		sub(/^[^=]*=[ \t]*/, "", v)
		gsub(/[ \t]+/, " ", v)
		return v
	}
	cur != "" {
		line = $0
		prop[cur, d] = prop[cur, d] " " clean("=" line)
		if (line ~ /;[ \t]*$/) { sub(/;[ \t]*$/, "", prop[cur, d]); cur = "" }
		next
	}
	/\{[ \t]*$/ {
		d++; n = $0
		sub(/[ \t]*\{[ \t]*$/, "", n); sub(/^[ \t]*/, "", n)
		name[d] = n
		prop["compatible", d] = prop["reg", d] = prop["dma-ranges", d] = ""
		next
	}
	/^[ \t]*\};/ { if (d > 0) { flush(); d-- } next }
	/^[ \t]*(compatible|reg|dma-ranges)[ \t]*=/ {
		k = $0; sub(/^[ \t]*/, "", k); sub(/[ \t]*=.*/, "", k)
		prop[k, d] = clean($0)
		if ($0 ~ /;[ \t]*$/) sub(/;[ \t]*$/, "", prop[k, d])
		else cur = k
	}'
}

dtbCount=0
dtbFail=0
nodeCount=0
for dtb in "$bootDir"/*.dtb; do
	[ -f "$dtb" ] || continue
	dtbCount=$((dtbCount + 1))
	base=$(basename "$dtb" .dtb)
	if dtc -I dtb -O dts "$dtb" >"$outDir/$base.dts" 2>"$outDir/$base.err"; then
		facts=$(nodeFacts <"$outDir/$base.dts")
		{
			printf '== %s\n' "$base"
			[ -z "$facts" ] || printf '%s\n' "$facts"
		} >>"$report"
		[ -z "$facts" ] ||
		    nodeCount=$((nodeCount + $(printf '%s\n' "$facts" | wc -l)))
	else
		dtbFail=$((dtbFail + 1))
		logFail "dtc failed on $dtb"
	fi
done
check "boot directory has DTBs ($dtbCount)" test "$dtbCount" -gt 0
check "dtc converted every DTB (failed: $dtbFail)" test "$dtbFail" -eq 0
check "matching device tree nodes found ($nodeCount)" test "$nodeCount" -gt 0

if acpidump -dt >"$outDir/acpidump.txt" 2>"$outDir/acpidump.err"; then
	checkPass "acpidump -dt"
else
	checkFail "acpidump -dt failed"
fi
grep -n -E '_CPC|_PSS|_PCT|_PPC|_PSD' "$outDir/acpidump.txt" \
    >"$outDir/acpi-perf.txt" 2>/dev/null
cpc=$(grep -c '_CPC' "$outDir/acpi-perf.txt")
pss=$(grep -c '_PSS' "$outDir/acpi-perf.txt")

if devinfo >"$outDir/devinfo.txt" 2>&1; then
	checkPass "devinfo"
else
	checkFail "devinfo failed"
fi
grep -i firmware "$outDir/devinfo.txt" >"$outDir/devinfo-firmware.txt" 2>/dev/null
fwDevices=$(wc -l <"$outDir/devinfo-firmware.txt" | tr -d ' ')

if ls -l "$vcio" >"$outDir/vcio.txt" 2>&1; then
	vcioState=present
else
	vcioState=absent
fi
{
	printf '== acpi performance objects: _CPC %s, _PSS %s\n' "$cpc" "$pss"
	printf '== devinfo firmware lines: %s\n' "$fwDevices"
	printf '== %s: %s\n' "$vcio" "$vcioState"
} >>"$report"
logInfo "report: $report"

addExtra "dtbs=$dtbCount nodes=$nodeCount cpc=$cpc pss=$pss"
addExtra "firmwareDevices=$fwDevices vcio=$vcioState"
toolFinish
