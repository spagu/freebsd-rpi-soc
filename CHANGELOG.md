# Changelog

All notable changes to this project will be documented in this file.

## [Unreleased]

### Added
- `rpipower`: power domains of the Pi 4 and Zero 2 W (`raspberrypi,bcm2835-power`) through the firmware's `GET_POWER_STATE`, `SET_POWER_STATE` and `GET_TIMING` tags, as `dev.rpipower.0.domain.<name>.{id,state,enable,settle_us}`. Switching needs the loader tunable `hw.rpipower.allow_control=1`; the SD card domain is never switched off; unload puts back the domains the module switched. Board profiles gain `powerIdMask`. Host tests at 100%; not yet built as a module or loaded.
- `tools/`: on-board test scripts for phases 0 to 5 (`phase0-recon.sh`, `phase1-temp-vs-fan.sh`, `phase2-freq.sh`, `phase3-rng.sh`, `phase3-wdog.sh`, `phase4-temp-vs-fw.sh`, `phase5-power.sh`), POSIX `sh` and `awk`, each ending in a `RESULT` line and undoing what it did on exit. Host tests with stub commands in `tests/test_tools.sh`, part of `make test`.
- Manual pages `man/rpitemp.4`, `rpifreq.4`, `rpiwdog.4`, `rpirng.4`, `rpipower.4`; `make man-lint`.
- `make shellcheck` (`shellcheck -x -s sh tools/*.sh`, `.shellcheckrc` sets the source path); `tools/` is clean, with `disable` directives and a reason where a finding is intended (word splitting in `readNumber`, variables shared between `lib.sh` and the phase scripts, functions passed by name).
- `make install` and `make uninstall`: modules to `/boot/modules`, pages to `/usr/share/man/man4`, `DESTDIR` honoured. Each module Makefile sets `KMODDIR?= /boot/modules`. Not yet run on FreeBSD.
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
- `make install DESTDIR=...` creates `$(DESTDIR)$(KMODDIR)` first; it failed with `No such file or directory` on a staging tree. Measured on all three boards.
- `make uninstall` no longer leaves a stale `linker.hints`: it reruns `kldxref` (override with `KLDXREF=`) on the directory while other `.ko` files remain, and deletes the file only when none is left. Without `kldxref` on `PATH` (a Linux host) it skips quietly. Host tests in `tests/tools_cases/makefile_install.sh`; the real `bsd.kmod.mk` install is checked on a board only.

### Changed
- `rpiwdog` unload no longer disarms a timer it did not arm; it is refused only while its own arm is active.
- `rpirng` counters start from zero at each load instead of carrying over from an earlier load.
- `rpiwdog` and `rpitemp` answer `MOD_SHUTDOWN` with 0 instead of `EOPNOTSUPP`.
- Patch 0002: two lines over 80 columns wrapped. Patches 0001 and 0002 apply to FreeBSD main without offset or fuzz.

### Fixed
- `rpifreq` sent `SET_CLOCK_RATE` with three words; it now sends the two-word body of the tree's `bcm2835_firmware.h`, on both routes.
- `rpirng`: the FIFO word count no longer wraps for a byte count near `UINT_MAX`.
- `rpiwdog`: a local variable shadowed the kernel's global `ticks`.
- Kernel build: `NULL`, `UINT32_MAX` and `BUS_SPACE_MAXADDR_32BIT` were undeclared in `rpitemp_conv.c`, `rpifreq_levels.c`, `rpifreq_mbox_hw.c` and `rpifreq_mbox.c`; `rpifreq`, `rpiwdog` and `rpirng` did not generate `ofw_bus_if.h`.
- [docs/modules.md](docs/modules.md): modules, sysctls, Pi 5 block addresses and their sources.
- Repository created.
- [docs/background.md](docs/background.md): which SoC functions FreeBSD 15.1 GENERIC attaches on a Pi 4, a Zero 2 W and a Pi 5, which it does not, and what the kernel sources say about why.
- [docs/plan.md](docs/plan.md): parts, order of work, constraints, working assumptions.
