# Changelog

All notable changes to this project will be documented in this file.

## [Unreleased]

### Added
- `driver/common`: board profiles for the Pi 5 (recognised by SMBIOS), Pi 4 and Zero 2 W (recognised by device tree root), plus mapping of SoC blocks by physical address.
- `rpitemp`: SoC temperature as `hw.rpitemp.temperature` on all three boards. On the Pi 5 it also gives `dev.cpu.0.temperature`. Coefficients come from the board's device tree when present.
- `rpifreq`: cpufreq(4) driver for the Pi 5 through the VideoCore firmware. It uses the tree's firmware driver, or its own mailbox client when `hw.rpifreq.mailbox=1`. Levels step by `hw.rpifreq.step_mhz`.
- `rpiwdog`: watchdog(9) for the Pi 5 power-management block, 1 ms to 15.99 s.
- `rpirng`: the Pi 5's RNG200 as a random(4) pure source, with `bcmrng`'s register use and restart after a stall.
- Register facts come from the FreeBSD tree only. Pi 5 addresses other than the temperature sensor's are marked unverified until read from the firmware's device tree.
- Host tests for every kernel-independent file (`make test`, `make coverage`, threshold 98% per file; all at 100%).
- Not yet done: compiling the kernel-side files on FreeBSD and loading any module on a board.
- [docs/modules.md](docs/modules.md): modules, sysctls, Pi 5 block addresses and their sources.
- Repository created.
- [docs/background.md](docs/background.md): which SoC functions FreeBSD 15.1 GENERIC attaches on a Pi 4, a Zero 2 W and a Pi 5, which it does not, and what the kernel sources say about why.
- [docs/plan.md](docs/plan.md): parts, order of work, constraints, working assumptions.
