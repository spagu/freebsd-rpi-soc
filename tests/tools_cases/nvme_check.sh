#!/bin/sh
# Cases of tools/nvme-check.sh.  Sourced by test_tools.sh.

nvName=nvme-check

# nvBase: pcib0 and nvme0 in dmesg, one NVMe controller with a link line, a
# namespace node in a scratch device directory, dd reporting 1.07 GB/s.
nvBase() {
	printf '%s\n' 'pcib0: <ACPI PCI-PCI bridge> on pci0' 'nvme0: <Generic NVMe Device>' \
	    >"$STUB_STATE/dmesg.out"
	printf '%s\n' 'nvme0@pci0:1:0:0:	class=0x010802 rev=0x00 vendor=0x1234' \
	    'xhci0@pci0:2:0:0:	class=0x0c0330 rev=0x01' >"$STUB_STATE/pciconf.l"
	printf '%s\n' 'nvme0@pci0:1:0:0:	class=0x010802 rev=0x00 vendor=0x1234' \
	    '    vendor     = Example' \
	    '    cap 10[70] = PCI-Express 2 endpoint max data 128(256) link x1(x4) speed 5.0(8.0) ASPM disabled' \
	    'xhci0@pci0:2:0:0:	class=0x0c0330 rev=0x01' \
	    '    cap 10[70] = PCI-Express 2 endpoint max data 128(128) link x1(x1) speed 2.5(2.5)' \
	    >"$STUB_STATE/pciconf.lvc"
	echo 'nvme0: Generic NVMe Device' >"$STUB_STATE/nvme.out"
	mkdir -p "$work/dev"
	: >"$work/dev/nvd0"
	echo '1073741824 bytes transferred in 1.000000 secs (1073741824 bytes/sec)' >"$STUB_STATE/dd.out"
	export RPISOC_OWNER_PRESENT=1
	export RPISOC_DEV_DIR="$work/dev"
}

case_nv_survey_pass() {
	nvBase
	runTool nvme-check.sh
	expectRc 0
	expectResult $nvName "pass=5 total=5"
	expectOut 'STEP pcib PASS 1 pcib lines'
	expectOut 'STEP nvme-dev PASS 1 NVMe controller'
	expectOut 'STEP devlist PASS'
	expectOut 'STEP link PASS link x1(x4) speed 5.0(8.0) ASPM disabled'
	expect "no dd in the read only run" sh -c "! grep -q '^dd ' '$STUB_STATE/calls'"
}

case_nv_empty_bus() {
	nvBase
	echo 'pcib0: <ACPI PCI-PCI bridge> on pci0' >"$STUB_STATE/dmesg.out"
	echo 'xhci0@pci0:2:0:0:	class=0x0c0330' >"$STUB_STATE/pciconf.l"
	: >"$STUB_STATE/pciconf.lvc"
	touch "$STUB_STATE/nvmefail"
	runTool nvme-check.sh
	expectRc 1
	expectOut 'STEP nvme-dev FAIL no NVMe controller: empty bus'
	expectOut 'STEP devlist FAIL'
	expectOut 'STEP link FAIL no PCI-Express link line'
}

case_nv_no_pcib() {
	nvBase
	: >"$STUB_STATE/dmesg.out"
	runTool nvme-check.sh
	expectRc 1
	expectOut 'STEP pcib FAIL no pcib line in dmesg'
}

case_nv_dry_run() {
	runTool nvme-check.sh -n -w nda0 -y
	expectRc 0
	expectOut '^DRY dd if=/dev/nda0 of=/dev/null bs=1m count=1024'
	expectOut '^RESULT nvme-check pass=0 total=0 dryRun=1'
	expect "no stub called" sh -c "[ ! -s '$STUB_STATE/calls' ]"
}

case_nv_usage_and_root() {
	runTool nvme-check.sh --bogus
	expectRc 2
	expectOut 'usage: nvme-check.sh'
	runTool nvme-check.sh extra
	expectRc 2
	runTool nvme-check.sh -w nvd0
	expectRc 2
	runTool nvme-check.sh -y
	expectRc 2
	runTool nvme-check.sh -w sda0 -y
	expectRc 2
	expectOut 'DEVICE: nvdN, ndaN or nvmeNnsM'
	RPISOC_NVME_MB=0 runTool nvme-check.sh
	expectRc 2
	RPISOC_NVME_MIN_MBS=x runTool nvme-check.sh
	expectRc 2
	nvBase
	STUB_UID=4 runTool nvme-check.sh
	expectRc 2
	expectOut 'must run as root'
}

case_nv_read_pass() {
	nvBase
	RPISOC_NVME_MB=64 runTool nvme-check.sh -w nvd0 -y
	expectRc 0
	expectResult $nvName "pass=6 total=6"
	expectOut 'STEP read PASS device=nvd0 mb=64 MBs=1073.7 minMBs=0'
	expectOut 'readMBs=1073.7'
	expectCall "dd if=$work/dev/nvd0 of=/dev/null bs=1m count=64"
}

case_nv_read_min_speed() {
	nvBase
	RPISOC_NVME_MIN_MBS=1073.7 runTool nvme-check.sh -w nvd0 -y
	expectRc 0
	RPISOC_NVME_MIN_MBS=1073.8 runTool nvme-check.sh -w nvd0 -y
	expectRc 1
	expectOut 'STEP read FAIL device=nvd0 mb=1024 MBs=1073.7 minMBs=1073.8'
}

case_nv_read_needs_owner_and_node() {
	nvBase
	RPISOC_OWNER_PRESENT=0 runTool nvme-check.sh -w nvd0 -y
	expectRc 2
	expectOut 'RPISOC_OWNER_PRESENT=1'
	runTool nvme-check.sh -w nda0 -y
	expectRc 2
	expectOut "no $work/dev/nda0"
	expect "dd not run" sh -c "! grep -q '^dd ' '$STUB_STATE/calls'"
}

case_nv_read_dd_fails_or_no_summary() {
	nvBase
	echo 1 >"$STUB_STATE/ddfail"
	runTool nvme-check.sh -w nvd0 -y
	expectRc 1
	expectOut 'STEP read FAIL dd failed on'
	rm -f "$STUB_STATE/ddfail"
	echo 'dd: odd output' >"$STUB_STATE/dd.out"
	runTool nvme-check.sh -w nvd0 -y
	expectRc 1
	expectOut 'STEP read FAIL no bytes/sec in the dd summary'
}
