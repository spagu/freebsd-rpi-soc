# Plan

Goal: the SoC functions listed in [background.md](background.md) available through FreeBSD's own interfaces (`cpufreq(4)`, `watchdog(4)`, `random(4)`, temperature sysctls), from loadable modules on stock GENERIC.

State: five modules written, host-tested, built on all three boards and loaded on the board each applies to ([modules.md](modules.md)). Phases 0 to 3 are done on the Pi 5, phase 4 on the Pi 4 and Zero 2 W, phase 5 on the Pi 4 (read-only and one toggle) and the Zero 2 W. Every phase has its test script in `tools/`. Of phase 6, the install target and the manual pages are written and `make install` has run on all three boards. Tree patches for `bcmwd` and `bcmrng` are in [patches/](../patches/README.md), checked against FreeBSD main as well.

## Constraints set by the project owner

- **No kernel rebuild.** Loadable modules for stock GENERIC.
- **Native FreeBSD code**, BSD-2-Clause, `style(9)`, no LinuxKPI; identifiers camelCase with the module's prefix.
- **Linux is left out.** Neither its code nor its sources are used, not even as a reference. Facts about the hardware come from the manufacturers' documents, the board's firmware (its sources and the tables it hands to the system), the FreeBSD tree and measurement on the board.
- **Existing FreeBSD drivers are reused, not duplicated.** Where the tree has the driver and only the attachment is missing, the work is the attachment; if that needs a change in the tree, it is kept as a patch for FreeBSD.
- **One capability per step**, built and run on a board, judged by what the board shows, with a count and a denominator.
- **Board differences go through profiles**, not `#ifdef`.
- **Unverified statements carry [U]** and the check that would settle them.
- **Kernel-independent code is split out and tested on the host**, at least 98% line coverage per file.

## Parts

| Part | Boards | What it is |
| --- | --- | --- |
| temperature sensor | Pi 5 first, then Pi 4 and Zero 2 W | new driver; publishes the SoC temperature as a system sysctl |
| CPU frequency | Pi 5 | depends on phase 0: ACPI's own mechanism, or the firmware mailbox |
| watchdog | Pi 5 | attachment of the existing driver, if the block is the same |
| hardware RNG | Pi 5 | attachment of the existing driver, if the block is the same |
| power domains | Pi 4, Zero 2 W | new driver, standing alone: the tree has no power domain framework |
| aux SPI1 and SPI2 | Pi 4, Zero 2 W, Pi 3 B | new driver: spibus(4) for the auxiliary SPIs, sharing `AUX_ENABLES` with the mini UART (issue #3); written, host-tested and compiled, not yet run on a board ([modules.md](modules.md)) |
| GIO bank 0 (WL_ON, BT_ON) | Pi 5 | new driver: the bank as gpio(4), one owner for the consumers that each mapped it (issue #1); run on the Pi 5: BT_ON switched to output and cycled, 20 of 20 load cycles ([modules.md](modules.md)) |

Module names: `rpitemp`, `rpifreq`, `rpiwdog`, `rpirng`, `rpipower`, `rpigio`, `rpiauxspi`, with shared profiles in `driver/common`.

## Order of work

| Phase | Result |
| --- | --- |
| 0. Reconnaissance (done on the Pi 5) | documents only: Pi 5 ACPI tables read (CPU performance objects, any mailbox, watchdog or RNG device), the firmware sources read for the facts marked **[U]**, the `/dev/vcio` question answered |
| 1. Temperature on the Pi 5 (done) | a system sysctl with the SoC temperature, compared with the fan module's reading over 1000 samples, 20 load and unload cycles |
| 2. CPU frequency on the Pi 5 (done) | `dev.cpu.0.freq` and its levels, `powerd(8)` changing them under load, temperature and a benchmark at each level |
| 3. Watchdog and RNG on the Pi 5 (done) | `watchdogd(8)` resets a deliberately hung board; the RNG feeds `random(4)` and passes its own health counters |
| 4. Temperature sensor on the Pi 4 and Zero 2 W (done on both) | the sensor's value beside the firmware's, 1000 samples |
| 5. Power domains (done on both; Pi 4: read-only and one toggle) | `rpipower`: every domain readable, states unchanged over 20 load and unload cycles; one safe domain switched off and on with the owner present. Zero 2 W: 11 domains with firmware ids 9 and 10 (`id9`, `id10`), `--toggle` of `id9` ends `outcome=switched`, of `i2c0` `outcome=refused` (exit 3). Pi 4: the firmware knows ids 9 and 10 too; `id9` switches and is offered, switching id 10 off stalls the firmware mailbox, so it is left out |
| 6. Release 0.1.0 | install target, manual pages, test table |

## Working assumptions

| Assumption | Why it matters | Settled in |
| --- | --- | --- |
| The temperature register read by the fan module is safe to read from a second module | phase 1 runs beside the fan | 1 |
| The Pi 5 offers a way to change the CPU frequency that a module can reach under ACPI | without it phase 2 has nothing to build on | 0 |
| The Pi 5's watchdog and RNG are the blocks the existing drivers know | it decides between an attachment and a driver | 0: the firmware's own device tree on the boot partition shows both blocks at the profile's addresses, `brcm,bcm2711-rng200` for the RNG and `brcm,bcm2712-pm` for the PM block; both modules ran on the Pi 5 with the tree drivers' layouts |
| A module can attach an existing device-tree driver's code to a device it creates itself | otherwise each attachment is a patch for the tree | 0, 3 |

## Related repositories

- The fan module reads the same temperature register and keeps its own copy of the conversion. Once phase 1 exists, the fan module should read the system sensor instead; that is a change in its repository.
- The RP1 chip of the Pi 5 (Ethernet, GPIO, I2C, SPI, PWM) is a separate repository.

## Out of scope

- Sound, GPU, camera, video decoding.
- Anything behind the RP1 chip.

## Decisions

- A repository of its own, apart from the RP1 drivers: different chip, and the Pi 4 and Zero 2 W have no RP1.
- `rpiwdog` and `rpirng` carry their own register code. The tree's `bcmwd` and `bcmrng` know the blocks, but they attach only from a device tree and keep their code static, so reusing them needs a tree change; that change is a later patch, after which these modules can become attachments.
- `rpifreq` uses the tree's firmware driver when one is attached; on the ACPI-booted Pi 5 no firmware device attaches, so its own mailbox client is on by default in the Pi 5 profile only; `hw.rpifreq.mailbox=0` turns it off. Phase 0 confirmed the mailbox address and the bus mapping (`0xc0000000` plus the physical address).
- Register facts in the code come from the FreeBSD tree (`bcm2835_wdog.c`, `bcm2835_rng.c`, `bcm2835_mbox.c`, `bcm2835_firmware.h`). Pi 5 block addresses were read from the firmware's device tree in phase 0 and match.
- Power domains: the module is written now, on the owner's decision, although nothing in FreeBSD consumes power domains yet. It offers them through sysctl, with switching off by default.
