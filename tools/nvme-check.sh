#!/bin/sh
# Pi 5: an NVMe drive on a PCIe HAT at the FFC connector, issue #9.
#
#   nvme-check.sh [-n] [-w DEVICE -y]
#
# The caller takes the board lock first (board-lock acquire <board> ...);
# this script does not.  Needs root.  It loads no module (nvme(4) is in
# GENERIC) and never writes to a drive.
#
# No option: read only.  Reports the nvme and pcib lines of dmesg, the NVMe
# controllers on the bus (class 0x010802 in pciconf -l), nvmecontrol devlist,
# and the PCIe link width and speed of the controller from pciconf -lvc.
# The ACPI node \_SB_.PCI1 attaches as pcib0 with an empty bus when nothing
# is trained [R: issue #9]; "no NVMe controller" then means an empty bus, a
# HAT without power or a link that did not train [U].  The parsing of the
# link line ("link x<now>(x<max>) speed <now>(<max>)") follows pciconf(8)
# output and is [U] until seen on the board.
#
# -w DEVICE -y  (RPISOC_OWNER_PRESENT=1)  a read test of DEVICE (nvd0, nda0 or
#          nvme0ns1): dd if=/dev/DEVICE of=/dev/null bs=1m count=RPISOC_NVME_MB
#          (default 1024), speed taken from the dd summary line; a minimum
#          RPISOC_NVME_MIN_MBS (default 0: report only) fails slower reads.
#          -w without -y, or -y without -w, is refused (exit 2).  Reading
#          changes nothing on the drive.  There is no write test: it would
#          need a scratch drive and an explicit separate flag, which this
#          script does not have.
# -n       prints the commands and changes nothing (no root, no board).
#
# RPISOC_DEV_DIR (default /dev) is where DEVICE is looked for.
#
# Steps: pcib, nvme-dev, devlist, link (always); read (-w -y).
# Exit: 0 all passed; 1 a step failed; 2 usage or not allowed.

# shellcheck source=lib.sh
. "$(dirname "$0")/lib.sh"

dry=0
confirm=0
device=""
mb=${RPISOC_NVME_MB:-1024}
minMbs=${RPISOC_NVME_MIN_MBS:-0}
devDir=${RPISOC_DEV_DIR:-/dev}
usage="usage: nvme-check.sh [-n] [-w DEVICE -y]"

while getopts nyw: opt; do
	case "$opt" in
	n) dry=1 ;;
	y) confirm=1 ;;
	w) device=$OPTARG ;;
	*)
		printf '%s\n' "$usage" >&2
		exit 2
		;;
	esac
done
shift $((OPTIND - 1))
if [ $# -ne 0 ] || { [ -n "$device" ] && [ "$confirm" -eq 0 ]; } ||
    { [ -z "$device" ] && [ "$confirm" -eq 1 ]; }; then
	printf '%s\n' "$usage" >&2
	exit 2
fi
case "$device" in
'' | nvd[0-9] | nvd[0-9][0-9] | nda[0-9] | nda[0-9][0-9] | nvme[0-9]ns[0-9]) ;;
*)
	printf '%s\n' "$usage (DEVICE: nvdN, ndaN or nvmeNnsM)" >&2
	exit 2
	;;
esac
needUint RPISOC_NVME_MB "$mb"
needNumber RPISOC_NVME_MIN_MBS "$minMbs"

plan() {
	planLine "dmesg | grep -i -E 'nvme|pcib'"
	planLine "pciconf -lv   (class=0x010802 is an NVMe controller)"
	planLine "nvmecontrol devlist"
	planLine "pciconf -lvc   (link width and speed of the controller)"
	[ -z "$device" ] || planLine "dd if=/dev/$device of=/dev/null bs=1m count=$mb   (read only; min $minMbs MB/s)"
	planEnd nvme-check
}

[ "$dry" -eq 0 ] || plan
toolInit nvme-check
requireRoot

# ---- read only survey ------------------------------------------------------

dmesg 2>/dev/null | grep -i -E 'nvme|pcib' >"$rpisocTmp/dmesg"
while read -r line; do logInfo "dmesg: $line"; done <"$rpisocTmp/dmesg"
if grep -q -i pcib "$rpisocTmp/dmesg"; then
	stepDone pcib 0 "$(grep -c -i pcib "$rpisocTmp/dmesg") pcib lines in dmesg"
else
	stepDone pcib 1 "no pcib line in dmesg"
fi

pciconf -l 2>/dev/null | grep 'class=0x010802' >"$rpisocTmp/nvme"
count=$(wc -l <"$rpisocTmp/nvme" | tr -d ' ')
while read -r line; do logInfo "pciconf: $line"; done <"$rpisocTmp/nvme"
if [ "$count" -gt 0 ]; then
	stepDone nvme-dev 0 "$count NVMe controller(s) on the bus"
else
	stepDone nvme-dev 1 "no NVMe controller: empty bus, HAT without power or link not trained [U]"
fi

if nvmecontrol devlist >"$rpisocTmp/devlist" 2>&1; then
	while read -r line; do logInfo "devlist: $line"; done <"$rpisocTmp/devlist"
	stepDone devlist 0 "nvmecontrol devlist ran"
else
	stepDone devlist 1 "nvmecontrol devlist failed: no nvme(4) controller attached"
fi

# linkOf: the "link xN(xM) speed S(T)" text of the first NVMe controller in
# pciconf -lvc.
linkOf() {
	pciconf -lvc 2>/dev/null | awk '
		/^[^ \t]/ { inNvme = ($0 ~ /class=0x010802/) }
		inNvme && /link x/ {
			i = index($0, "link x")
			print substr($0, i)
			exit
		}'
}
linkText=$(linkOf)
if [ -n "$linkText" ]; then
	logInfo "link: $linkText"
	stepDone link 0 "$linkText"
else
	stepDone link 1 "no PCI-Express link line for an NVMe controller [U]"
fi

# ---- -w DEVICE -y: read test -------------------------------------------------

readTest() {
	[ "${RPISOC_OWNER_PRESENT:-0}" = 1 ] ||
		toolDie 2 "a drive is read for a while: set RPISOC_OWNER_PRESENT=1"
	[ -e "$devDir/$device" ] || toolDie 2 "no $devDir/$device"
	logInfo "reading $mb MB from $devDir/$device, nothing is written"
	if ! dd "if=$devDir/$device" of=/dev/null bs=1m "count=$mb" 2>"$rpisocTmp/dd"; then
		stepDone read 1 "dd failed on $devDir/$device"
		return 1
	fi
	bytesPerSec=$(sed -n 's/.*(\([0-9][0-9]*\) bytes\/sec).*/\1/p' "$rpisocTmp/dd" | tail -n 1)
	if [ -z "$bytesPerSec" ]; then
		stepDone read 1 "no bytes/sec in the dd summary"
		return 1
	fi
	mbs=$(awk -v b="$bytesPerSec" 'BEGIN { printf "%.1f\n", b / 1000000 }')
	addExtra "readMBs=$mbs"
	if numLe "$minMbs" "$mbs"; then
		stepDone read 0 "device=$device mb=$mb MBs=$mbs minMBs=$minMbs"
	else
		stepDone read 1 "device=$device mb=$mb MBs=$mbs minMBs=$minMbs"
	fi
}

[ -z "$device" ] || readTest
toolFinish
