#!/bin/sh
# Cases of tools/phase0-recon.sh.  Sourced by test_tools.sh.

p0Boot=$work/boot
p0Out=$work/recon

p0Dts() {
	cat >"$STUB_STATE/dtc.out" <<'EOT'
/dts-v1/;

/ {
	compatible = "raspberrypi,5-model-b", "brcm,bcm2712";

	soc@107c000000 {
		compatible = "simple-bus";
		dma-ranges = <0x00 0x00 0x00 0x40000000>;

		watchdog@7d200000 {
			compatible = "brcm,bcm2835-pm";
			reg = <0x7d200000 0x600>,
			      <0x7d300000 0x100>;
		};

		rng@7d208000 {
			compatible = "brcm,bcm2711-rng200";
			reg = <0x7d208000 0x28>;
			status = "okay";
		};

		firmware {
			compatible = "raspberrypi,bcm2835-firmware", "simple-mfd";
			dma-ranges = <0xc0000000 0x00 0x00 0x40000000>;
		};

		uart@7e201000 {
			compatible = "arm,pl011";
		};
	};
};
EOT
}

p0Base() {
	rm -rf "$p0Boot" "$p0Out"
	mkdir -p "$p0Boot"
	: >"$p0Boot/bcm2712-rpi-5-b.dtb"
	: >"$p0Boot/bcm2712d0-rpi-5-b.dtb"
	p0Dts
	printf 'Scope(_SB) {\n  Method (_CPC, 0) {}\n  Method (_PSS, 0) {}\n}\n' >"$STUB_STATE/acpidump.out"
	printf 'nexus0\n  firmware0\n    mbox0\n' >"$STUB_STATE/devinfo.out"
	vcio=$work/vcio
	: >"$vcio"
	export RPISOC_VCIO=$vcio
}

case_p0_pass() {
	p0Base
	runTool phase0-recon.sh "$p0Boot" "$p0Out"
	expectRc 0
	expectResult phase0-recon "pass=6 total=6"
	expectOut 'dtbs=2 nodes=6 cpc=1 pss=1 firmwareDevices=1 vcio=present'
	expect "report names the rng node" grep -q 'node=/soc@107c000000/rng@7d208000 compatible="brcm,bcm2711-rng200" reg=<0x7d208000 0x28>' "$p0Out/phase0-report.txt"
	expect "report joins a multi-line reg" grep -q '0x7d300000 0x100' "$p0Out/phase0-report.txt"
	expect "report has firmware dma-ranges" grep -q 'dma-ranges=<0xc0000000 0x00 0x00 0x40000000>' "$p0Out/phase0-report.txt"
	expect "uart not reported" sh -c "! grep -q pl011 '$p0Out/phase0-report.txt'"
	expect "dts kept" test -s "$p0Out/bcm2712-rpi-5-b.dts"
	expect "acpi-perf written" grep -q _CPC "$p0Out/acpi-perf.txt"
	expect "vcio listed" test -s "$p0Out/vcio.txt"
}

case_p0_usage() {
	runTool phase0-recon.sh
	expectRc 2
	expectOut 'usage: phase0-recon.sh'
	runTool phase0-recon.sh /nonexistent-boot "$work/o"
	expectRc 2
	expectOut 'not a directory'
	p0Base
	runTool phase0-recon.sh "$p0Boot" "$p0Boot"
	expectRc 2
	expectOut 'must differ'
}

case_p0_notroot() {
	p0Base
	STUB_UID=1000 runTool phase0-recon.sh "$p0Boot" "$p0Out"
	expectRc 2
	expectOut 'must run as root'
	expectOut 'aborted=1'
}

case_p0_outdir_uncreatable() {
	p0Base
	: >"$work/afile"
	runTool phase0-recon.sh "$p0Boot" "$work/afile/sub"
	expectRc 2
	expectOut 'cannot create'
}

case_p0_nodtb() {
	p0Base
	rm -f "$p0Boot"/*.dtb
	runTool phase0-recon.sh "$p0Boot" "$p0Out"
	expectRc 1
	expectOut 'boot directory has DTBs (0)'
	expectOut 'dtbs=0 nodes=0'
}

case_p0_dtc_fail() {
	p0Base
	printf 'bcm2712-rpi-5-b.dtb\n' >"$STUB_STATE/dtcfail"
	runTool phase0-recon.sh "$p0Boot" "$p0Out"
	expectRc 1
	expectOut 'dtc failed on'
	expectOut 'failed: 1'
	expectOut 'dtbs=2 nodes=3'
}

case_p0_no_matching_nodes() {
	p0Base
	printf '/dts-v1/;\n/ {\n\tcompatible = "x,y";\n\tchosen {\n\t};\n};\n' >"$STUB_STATE/dtc.out"
	runTool phase0-recon.sh "$p0Boot" "$p0Out"
	expectRc 1
	expectOut 'matching device tree nodes found (0)'
}

case_p0_pattern_override() {
	p0Base
	RPISOC_DT_PATTERN='pl011' runTool phase0-recon.sh "$p0Boot" "$p0Out"
	expectRc 0
	expectOut 'nodes=2 '
}

case_p0_acpi_devinfo_fail_and_absent() {
	p0Base
	setFlag acpifail
	setFlag devinfofail
	export RPISOC_VCIO=$work/no-such-vcio
	runTool phase0-recon.sh "$p0Boot" "$p0Out"
	expectRc 1
	expectOut 'acpidump -dt failed'
	expectOut 'devinfo failed'
	expectOut 'cpc=0 pss=0 firmwareDevices=0 vcio=absent'
	expectResult phase0-recon "pass=4 total=6"
}

case_p0_no_writes_outside_out() {
	p0Base
	runTool phase0-recon.sh "$p0Boot" "$p0Out"
	expect "boot dir untouched" test "$(ls "$p0Boot" | wc -l)" -eq 2
	expect "no kernel module calls" sh -c "! grep -q 'kld' '$STUB_STATE/calls'"
}
