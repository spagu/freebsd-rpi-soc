# Changelog

All notable changes to this project will be documented in this file.

## [Unreleased]

### Added
- `make kcheck`: compiles the kernel-independent files with `-D_KERNEL -nostdinc -ffreestanding` against a FreeBSD `sys/` tree (`SYSDIR=`, default `/usr/src/sys`), so a missing include in a `_KERNEL` branch fails without a board. Uses clang for arm64 when present, else gcc.
- `driver/common`: board profiles for the Pi 5 (recognised by SMBIOS), Pi 4 and Zero 2 W (recognised by device tree root), plus mapping of SoC blocks by physical address.
- `rpitemp`: SoC temperature as `hw.rpitemp.temperature` on all three boards. On the Pi 5 it also gives `dev.cpu.0.temperature`. Coefficients come from the board's device tree when present.
- `rpifreq`: cpufreq(4) driver for the Pi 5 through the VideoCore firmware. It uses the tree's firmware driver, or its own mailbox client when `hw.rpifreq.mailbox=1`. Levels step by `hw.rpifreq.step_mhz`.
- `rpiwdog`: watchdog(9) for the Pi 5 power-management block, 1 ms to 15.99 s.
- `rpirng`: the Pi 5's RNG200 as a random(4) pure source, with `bcmrng`'s register use and restart after a stall.
- Register facts come from the FreeBSD tree only. Pi 5 addresses other than the temperature sensor's are marked unverified until read from the firmware's device tree.
- Host tests for every kernel-independent file (`make test`, `make coverage`, threshold 98% per file; all at 100%).
- All four modules build against 15.1-RELEASE-p7 arm64 GENERIC; `nm -u` finds no symbol missing from the kernel, and the common files stay local to each module. Not yet done: loading any module on a board.
- `rpitemp` on the Zero 2 W: attaches to `brcm,bcm2837-thermal` on `simplebus` after `kldload`; register `+0x04`, valid bit 10 and the device tree coefficients measured against the firmware's reading (1380 samples, within 1.5 °C); 20 of 20 load and unload cycles.
- [patches/](patches/README.md): FreeBSD tree patches that put the `bcmwd` and `bcmrng` register code behind small interfaces, with an attachment that needs no device tree (0001, 0002), plus an unverified `brcm,bcm2712-pm` match kept apart (0003, not to be sent). Applied and built on 15.1, not run yet.

### Fixed
- Kernel build: `NULL`, `UINT32_MAX` and `BUS_SPACE_MAXADDR_32BIT` were undeclared in `rpitemp_conv.c`, `rpifreq_levels.c`, `rpifreq_mbox_hw.c` and `rpifreq_mbox.c`; `rpifreq`, `rpiwdog` and `rpirng` did not generate `ofw_bus_if.h`.
- [docs/modules.md](docs/modules.md): modules, sysctls, Pi 5 block addresses and their sources.
- Repository created.
- [docs/background.md](docs/background.md): which SoC functions FreeBSD 15.1 GENERIC attaches on a Pi 4, a Zero 2 W and a Pi 5, which it does not, and what the kernel sources say about why.
- [docs/plan.md](docs/plan.md): parts, order of work, constraints, working assumptions.
