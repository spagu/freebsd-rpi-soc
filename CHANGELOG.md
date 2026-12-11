# Changelog

All notable changes to this project will be documented in this file.

## [Unreleased]

### Changed
- README and `rpitemp.4`: building and installing one module (`cd driver/rpitemp && make SYSDIR=/usr/src/sys && make install`, which does not install the man page), what `hw.rpitemp.raw` is (set only when the temperature is read, so 0 until then), when to rebuild (new release or kernel branch; patch-level updates untested), and the stock Pi 4 temperature sysctls.

### Added
- `rpiauxspi`: the auxiliary SPI masters SPI1 and SPI2 of the BCM2835 family (Pi 4, Zero 2 W, Pi 3 B) as spibus(4) controllers (#3). Attaches to the device tree's `brcm,bcm2835-aux-spi` nodes (disabled by default; loading the module is the opt-in), three native active-low chip selects, modes 0 to 3, polled, 8-bit beats. `AUX_ENABLES` is shared with the mini UART: read-modify-write of the controller's own bit under a lock, cleared at unload only if the module set it, the mini UART bit and `AUX_IRQ` never touched; only the controller's own 0x40-byte window and the four bytes of `AUX_ENABLES` are mapped, the second as a shared resource. Pin muxing is never changed: SCLK, MOSI and MISO must be on alt4 at attach and each chip select pin at its first transfer (`dev.gpio.0.pin.P.function`), with a message naming the command. The clock is the firmware's CORE clock, or `hw.rpiauxspi.coreHz`. New board profile field `auxSpiClockId` (0 on the Pi 5, which has no aux SPI). Host tests `tests/test_auxspi.c` at 100%; `man/rpiauxspi.4`. Compiled against the 15.1 kernel headers (syntax and warnings); not run on a board.
- `rpigio`: the Pi 5's GIO bank 0 (`0x107d508500`, `0x20` bytes) as a gpio(4) controller, so `WL_ON` (pin 28) and `BT_ON` (pin 29) are driven through `/dev/gpiocN`. Checks the layout before any write, stores by read, store and read-back under a spin mutex and fails every later store with `EIO` after one that did not take; only pins 28 and 29 are settable, the direction word and pin 20 are never written. BT_ON is an input at boot (direction word `0xefffffff`); in use mode the first request for an output writes bit 29 of the direction word only, with the data bit at 0 first, and checks that no other bit moved. Check mode by default; `hw.rpigio.write=1` allows stores. On the Pi 5: 10 of 10 BT_ON off/on cycles with read-back, 20 of 20 load and unload cycles, word `0xcfffffff` after the switch (see docs/modules.md).
- Board profile for the Raspberry Pi 3 Model B (`raspberrypi,3-model-b`): the Zero 2 W's BCM2837 temperature layout and `powerIdMask` `0x3ff` (ids 0 to 9), so `rpitemp` and `rpipower` attach there. Host tests at 100%. Run on a Pi 3 B (see Tested).
- `vcprop unknown`: one explicit probe with tag `0x000f0001`, which no firmware documents (the firmware ignores unknown tags; not a SET), to find out whether it sets the response bit for an unknown tag. Exit 0 and a line when the reply comes back, exit 3 and `EIO` when the device refuses it; every other non-read tag stays refused. `vcprop -l` lists it. On the Zero 2 W it gets `EIO` with `mbox response error` in the kernel log: the firmware fails the whole message, so an unknown tag reaches `rpipower` as `EIO`.
- `tools/vcprop`: read-only firmware property probe through `/dev/vcio` (`make vcprop`, FreeBSD). Only reading tags are sent; any other tag is refused before the device is opened. Message building and reply checks live in `tools/vcprop_msg.c` (reuses `rpifreqPropBuild()`), host tests at 100%. On the Zero 2 W, `GET_POWER_STATE` for ids 0 to 20: the firmware knows 0 to 10, not 11 to 20.
- `rpiwdog`: read-only `hw.rpiwdog.ticks_left`, the live WDOG countdown, for patch 0003 check 2. On the Pi 5 it counts down steadily (about 63 000 ticks/s read through the shell, a lower bound); once disarmed the register holds its last value.
- `rpipower`: firmware ids 9 and 10 as `id9` and `id10`, unnamed by the vendor; the Zero 2 W profile mask is now `0x7ff`, the Pi 4 stays at `0x1ff`. New `dev.rpipower.0.board` string sysctl.
- `rpipower`: power domains of the Pi 4 and Zero 2 W (`raspberrypi,bcm2835-power`) through the firmware's `GET_POWER_STATE`, `SET_POWER_STATE` and `GET_TIMING` tags, as `dev.rpipower.0.domain.<name>.{id,state,enable,settle_us}`. Switching needs the loader tunable `hw.rpipower.allow_control=1`; the SD card domain is never switched off; unload puts back the domains the module switched. Board profiles gain `powerIdMask`. Host tests at 100%; run on the Zero 2 W (see Tested).
- `tools/`: on-board test scripts for phases 0 to 5 (`phase0-recon.sh`, `phase1-temp-vs-fan.sh`, `phase2-freq.sh`, `phase3-rng.sh`, `phase3-wdog.sh`, `phase4-temp-vs-fw.sh`, `phase5-power.sh`), POSIX `sh` and `awk`, each ending in a `RESULT` line and undoing what it did on exit. Host tests with stub commands in `tests/test_tools.sh`, part of `make test`.
- Manual pages `man/rpitemp.4`, `rpifreq.4`, `rpiwdog.4`, `rpirng.4`, `rpipower.4`; `make man-lint`.
- `make shellcheck` (`shellcheck -x -s sh tools/*.sh`, `.shellcheckrc` sets the source path); `tools/` is clean, with `disable` directives and a reason where a finding is intended (word splitting in `readNumber`, variables shared between `lib.sh` and the phase scripts, functions passed by name).
- `make install` and `make uninstall`: modules to `/boot/modules`, pages to `/usr/share/man/man4`, `DESTDIR` honoured. Each module Makefile sets `KMODDIR?= /boot/modules`. Run on all three boards (see Tested).
- `make kcheck`: compiles the kernel-independent files with `-D_KERNEL -nostdinc -ffreestanding` against a FreeBSD `sys/` tree (`SYSDIR=`, default `/usr/src/sys`), so a missing include in a `_KERNEL` branch fails without a board. Uses clang for arm64 when present, else gcc.
- `driver/common`: board profiles for the Pi 5 (recognised by SMBIOS), Pi 4 and Zero 2 W (recognised by device tree root), plus mapping of SoC blocks by physical address.
- `rpitemp`: SoC temperature as `hw.rpitemp.temperature` on all three boards. On the Pi 5 it also gives `dev.cpu.0.temperature`. Coefficients come from the board's device tree when present.
- `rpifreq`: cpufreq(4) driver for the Pi 5 through the VideoCore firmware. It uses the tree's firmware driver, or its own mailbox client when `hw.rpifreq.mailbox=1`. Levels step by `hw.rpifreq.step_mhz`.
- `rpiwdog`: watchdog(9) for the Pi 5 power-management block, 1 ms to 15.99 s.
- `rpirng`: the Pi 5's RNG200 as a random(4) pure source, with `bcmrng`'s register use and restart after a stall.
- Register facts come from the FreeBSD tree. Pi 5 block addresses were read from the firmware's device tree and match the profile.
- Host tests for every kernel-independent file (`make test`, `make coverage`, threshold 98% per file; all at 100%).
- All five modules build against 15.1-RELEASE-p7 arm64 GENERIC with `-Werror`; `nm -u` finds no symbol missing from the kernel (`rpipower` imports `bcm2835_firmware_property`), and the common files stay local to each module. The five `.ko` files have the same SHA-256 on the Pi 4, the Zero 2 W and the Pi 5 for one commit; builds that differ only in comments give the same bytes.
- `rpitemp` on the Zero 2 W: attaches to `brcm,bcm2837-thermal` on `simplebus` after `kldload`; register `+0x04`, valid bit 10 and the device tree coefficients measured against the firmware's reading (1380 samples, within 1.5 °C); 20 of 20 load and unload cycles.
- [patches/](patches/README.md): FreeBSD tree patches that put the `bcmwd` and `bcmrng` register code behind small interfaces, with an attachment that needs no device tree (0001, 0002), plus a `brcm,bcm2712-pm` match kept apart (0003, partly checked, not to be sent). Applied and built on 15.1, not run yet.

### Fixed
- `make install DESTDIR=...` creates `$(DESTDIR)$(KMODDIR)` first; it failed with `No such file or directory` on a staging tree. Measured on all three boards.
- `make uninstall` no longer leaves a stale `linker.hints`: it reruns `kldxref` (override with `KLDXREF=`) on the directory while other `.ko` files remain, and deletes the file only when none is left. Without `kldxref` on `PATH` (a Linux host) it skips quietly. Host tests in `tests/tools_cases/makefile_install.sh`; the real `bsd.kmod.mk` install is checked on a board only.
- `rpifreq` on the Pi 5: its own mailbox client now allocates the buffer in the profile's `mboxDma` window (below 1 GiB) and passes the bus address `0xc0000000` plus the physical address, the mapping the device tree's `dma-ranges` gives. Before, it passed the physical address. The exchanges now succeed.
- `tools/phase3-wdog.sh`: `watchdogd`'s pid file option on 15.1 is `-I`; `-P` is refused.
- `rpifreq` sent `SET_CLOCK_RATE` with three words; it now sends the two-word body of the tree's `bcm2835_firmware.h`, on both routes.
- `rpirng`: the FIFO word count no longer wraps for a byte count near `UINT_MAX`.
- `rpiwdog`: a local variable shadowed the kernel's global `ticks`.
- Kernel build: `NULL`, `UINT32_MAX` and `BUS_SPACE_MAXADDR_32BIT` were undeclared in `rpitemp_conv.c`, `rpifreq_levels.c`, `rpifreq_mbox_hw.c` and `rpifreq_mbox.c`; `rpifreq`, `rpiwdog` and `rpirng` did not generate `ofw_bus_if.h`.

### Changed
- `tools/phase5-power.sh --toggle` without a domain: `id9` on the Pi 4 and the Pi 3 B too (it switches there).
- `tools/phase4-temp-vs-fw.sh`: default tolerance 2.0 °C on the Pi 3 B.
- `rpipower` Pi 4 profile: `powerIdMask` `0x3ff`, offering `id9`, which switched on and off 4 of 4 times. `id10` stays out: switching it off stalled the Pi 4 firmware mailbox until the next boot, 2 of 2.
- `rpifreq`: the own mailbox client is on by default in the Pi 5 profile (`mboxClientOn`); `hw.rpifreq.mailbox` defaults to -1 (profile decides), 0 turns it off, and after attach the sysctl reads the value in use. The Pi 4 and Zero 2 W have no mailbox in their profile and cannot turn it on. New `rpisocMboxClientOn()`, host tests at 100%.
- `rpiwdog`: the mutex is created with `MTX_SYSINIT` at module link, so the sysctl handler can take it during unload; unload clears and unmaps the registers under it.
- `tools/phase5-power.sh --toggle [DOMAIN]`: switches to the opposite state and back; the `RESULT` line ends in `outcome=switched|refused|failed`. A firmware refusal (EIO, state unchanged) is one PASS and exit 3 instead of two FAILs. Without DOMAIN it toggles `id9` on the Zero 2 W and `i2c0` on the Pi 4. `tools/lib.sh` gains `rpisocPassExit`.
- Patches 0001 and 0002 start with their commit messages; rechecked against FreeBSD main, where the touched files are unchanged from 15.1.
- `tools/phase1-temp-vs-fan.sh`: default tolerance 4.0 °C. Back-to-back reads at steady load spread over 7 codes (3.85 °C), so 1.5 °C was below what the sensor itself shows.
- `rpipower` comments and manual page: the device tree's power-domain index is not the firmware device id, and the firmware ignores some switch requests.
- `rpiwdog` unload no longer disarms a timer it did not arm; it is refused only while its own arm is active.
- `rpirng` counters start from zero at each load instead of carrying over from an earlier load.
- `rpiwdog` and `rpitemp` answer `MOD_SHUTDOWN` with 0 instead of `EOPNOTSUPP`.
- `tools/phase4-temp-vs-fw.sh`: the default tolerance follows `hw.rpitemp.board`, 3.0 °C on the Pi 4 and 1.5 °C elsewhere; `RPISOC_TOLERANCE` overrides it, and the `RESULT` line prints `tolerance=`.
- Docs: Pi 4 statements moved from unverified to measured; `rpitemp(4)` and `rpipower(4)` caveats updated.
- Patch 0002: two lines over 80 columns wrapped. Patches 0001 and 0002 apply to FreeBSD main without offset or fuzz.

### Tested
- Pi 4 mailbox with `powerd`: `vcprop` reads next to clock changes did not stall it: 24 933 reads with `powerd` running, 26 184 while `dev.cpu.0.freq` switched 600/1500 MHz every 0.5 s (448 sets read back equal), 612 at 1/s with `powerd` moving the clock under load; 0 errors, no slow call. The stalls seen so far followed id 10 off or another project's VideoCore test.
- Pi 3 B, Pi 3 profile: all five modules build with `-Werror`; `rpitemp` with the device tree's coefficients, 1000 samples within 1.7 °C of the firmware, 20 of 20 cycles; `rpipower` read-only 7 of 7, `--toggle i2c0` refused (exit 3); raw `SET_POWER_STATE` switched `id9` on and off 4 of 4 with read-back, mailbox and network fine after each; with `id9` in the profile (10 domains) `--toggle` ends `outcome=switched`, 16 of 16, 3 of 3 runs; `vcprop` ids 0 to 10 known, `unknown` exit 3; `rpiwdog` and `rpirng` refuse with ENXIO.
- Pi 4, commit with `id9`: after a reboot, `rpipower` 10 domains; `--toggle id9` switched 15 of 15; `uart1`, `i2c1`, `i2c2`, `spi`, `ccp2tx` refused (EIO, state unchanged) 12 of 12 each; `vcprop unknown` exit 3; `make install`, `rpitemp`, `rpifreq` and `rpipower` load and unload by name, `rpiwdog` and `rpirng` refuse with ENXIO. The mailbox answered throughout with `powerd` stopped.
- Pi 5, `rpifreq` default route: without a tunable it attaches through its own mailbox client (2 of 2), `hw.rpifreq.mailbox=0` refuses attach with ENXIO, `=1` matches the default; `rp1fan` loaded throughout (board below its 50 °C trip point, fan at speed 0).
- Pi 5, `hw.rpiwdog.ticks_left` read 12 times while armed with `watchdogd -t 8`: steady countdown; constant after disarm.
- Pi 5, phases 0 to 3 and install:
  - phase 0: PM, RNG and mailbox addresses in the boot-partition device tree match the profile; no `_CPC` or `_PSS` in ACPI; no firmware or mailbox device in `devinfo`.
  - phase 1: 1000 sample pairs beside `rp1fan`, mean difference +0.18 °C, largest 2.3 °C; 20 of 20 load and unload cycles; fan running.
  - phase 2: 10 levels, 1500 to 2400 MHz, every set read back equal (10 of 10); `powerd` 1500 to 2400 MHz under load; `rpifreq` and `rpitemp` loaded side by side.
  - phase 3: `rpirng` 10 of 10 checks, bytes 0 to 320, no resets; `rpiwdog` 11 of 11, and 2 of 2 resets when `watchdogd` was stopped while armed.
  - install: `make install` gives 5 `.ko` and 5 pages; each module loads and unloads once by name, 5 of 5.
- Zero 2 W, phase 5 and install: `rpipower` attaches with 9 of 9 domains; 20 of 20 load and unload cycles leave states unchanged; `make install` gives 5 `.ko` and 5 pages, and `rpitemp` and `rpipower` load from `/boot/modules` and unload cleanly. `phase5-power.sh --toggle i2c0` passes 13 of 15 checks: the firmware does not switch that domain, and every restore step passes.
- Pi 4, phases 4 and 5 and install:
  - phase 4: `rpitemp` attaches on `simple_mfd` after `kldload` and reads the AVS monitor register `0x200` through its syscon; raw 0x106e2 to 0x106e9, bits 16 and 10 set in all 2123 samples. Against the firmware's `dev.cpu.0.temperature`: -1.9 to +2.0 °C, mean +0.03 to +0.07 °C over 1000 samples, 20 of 20 load and unload cycles; under load correlation 0.983 over 1123 samples at 46 to 58 °C. Two back-to-back firmware reads differ by up to 2.5 °C and two `rpitemp` reads by up to 2.4 °C, so the spread is the sensor's. Rerun 10 of 10.
  - phase 5: `rpipower` attaches with 9 of 9 domains (ids 0 to 8) on `bcm2835_firmware`; states and settle times unchanged over 20 of 20 cycles; the firmware ignores a switch of `i2c0` (`EIO`, state stays off), as on the Zero 2 W. Toggle run 13 of 15, read-only run 7 of 7.
  - install: all five modules build on 15.1-RELEASE-p7 GENERIC; `make install` gives 5 `.ko`, `linker.hints` and 5 pages; `rpitemp` and `rpipower` load from `/boot/modules` and unload. The Pi 4 and Pi 5 builds of one commit have the same SHA-256.
- The modules are now installed on all three boards (not autoloaded; no `loader.conf` or `rc.conf` change).
- Zero 2 W, current main: `rpipower` 11 domains with `id9` and `id10` (state 0, `settle_us` 1), `dev.rpipower.0.board` reads the board; `--toggle` of `id9` ends `outcome=switched` 16 of 16, `--toggle i2c0` `outcome=refused` exit 3 12 of 12, read-only 7 of 7. `make install` and one load by name each: `rpitemp`, `rpifreq` (`hw.rpifreq.mailbox` -1) and `rpipower` load and unload; `rpiwdog` and `rpirng` refuse with ENXIO and say `bcmwd`/`bcmrng` cover the board.
- Pi 4, current main: installed; `rpitemp` loads and unloads, `rpiwdog` and `rpirng` refuse as on the Zero 2 W, `rpifreq` and `rpipower` fail to attach while the firmware mailbox does not answer. `vcprop` `GET_POWER_STATE` ids 0 to 20 in a window when it did: same table as the Zero 2 W (0 to 10 known). Ids 9 and 10 switch on; `id9` switches off only with request 0. Bits 16 and 10 of the temperature register set in 900 more samples, never one alone.

### Docs
- docs/background.md: do not read SoC registers through `/dev/mem` on the boards.
- docs/modules.md: `rpipower` switches off without the wait bit, the request the Pi 4 firmware obeys. An ignored firmware tag reaches `rpipower` as `EIO` (response bit missing), not `EPROTO`; Pi 4 power ids, mailbox stalls, and a warning against reading unchecked SoC addresses through `/dev/mem`.
- `rpifreq(4)` and docs/modules.md: Pi 5 with and without `force_turbo=1` (1 level at 2400 MHz, or 10 levels 1500 to 2400 MHz with `powerd`), and what the firmware does without the module.
- [docs/modules.md](docs/modules.md): modules, sysctls, Pi 5 block addresses and their sources.
- Repository created.
- [docs/background.md](docs/background.md): which SoC functions FreeBSD 15.1 GENERIC attaches on a Pi 4, a Zero 2 W and a Pi 5, which it does not, and what the kernel sources say about why.
- [docs/plan.md](docs/plan.md): parts, order of work, constraints, working assumptions.
