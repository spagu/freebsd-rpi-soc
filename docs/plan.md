# Plan

Goal: the SoC functions listed in [background.md](background.md) available through FreeBSD's own interfaces (`cpufreq(4)`, `watchdog(4)`, `random(4)`, temperature sysctls), from loadable modules on stock GENERIC.

State: all five modules written and host-tested; four built against 15.1 arm64 GENERIC, `rpipower` not yet built as a module ([modules.md](modules.md)). Phase 4 is done on the Zero 2 W; the Pi 4 half, phases 0 to 3 on the Pi 5 and phase 5 are open. Every phase has its test script in `tools/`. Of phase 6, the install target and the manual pages are written. Tree patches for `bcmwd` and `bcmrng` are in [patches/](../patches/README.md), checked against FreeBSD main as well.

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

Module names: `rpitemp`, `rpifreq`, `rpiwdog`, `rpirng`, `rpipower`, with shared profiles in `driver/common`.

## Order of work

| Phase | Result |
| --- | --- |
| 0. Reconnaissance | documents only: Pi 5 ACPI tables read (CPU performance objects, any mailbox, watchdog or RNG device), the firmware sources read for the facts marked **[U]**, the `/dev/vcio` question answered |
| 1. Temperature on the Pi 5 | a system sysctl with the SoC temperature, compared with the fan module's reading over 1000 samples, 20 load and unload cycles |
| 2. CPU frequency on the Pi 5 | `dev.cpu.0.freq` and its levels, `powerd(8)` changing them under load, temperature and a benchmark at each level |
| 3. Watchdog and RNG on the Pi 5 | `watchdogd(8)` resets a deliberately hung board; the RNG feeds `random(4)` and passes its own health counters |
| 4. Temperature sensor on the Pi 4 and Zero 2 W | the sensor's value beside the firmware's, 1000 samples |
| 5. Power domains | `rpipower`: every domain readable, states unchanged over 20 load and unload cycles; one safe domain switched off and on with the owner present |
| 6. Release 0.1.0 | install target, manual pages, test table |

## Working assumptions

| Assumption | Why it matters | Settled in |
| --- | --- | --- |
| The temperature register read by the fan module is safe to read from a second module | phase 1 runs beside the fan | 1 |
| The Pi 5 offers a way to change the CPU frequency that a module can reach under ACPI | without it phase 2 has nothing to build on | 0 |
| The Pi 5's watchdog and RNG are the blocks the existing drivers know | it decides between an attachment and a driver | 0: the firmware's own device tree on the boot partition; `rpiwdog` and `rpirng` follow the tree drivers' layouts until then |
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
- `rpifreq` uses the tree's firmware driver when one is attached; its own mailbox client is off unless `hw.rpifreq.mailbox=1`, until phase 0 confirms the mailbox address and the bus address of its buffer.
- Register facts in the code come from the FreeBSD tree (`bcm2835_wdog.c`, `bcm2835_rng.c`, `bcm2835_mbox.c`, `bcm2835_firmware.h`). Pi 5 block addresses other than the temperature sensor's are [U] until phase 0 reads them from the firmware's device tree.
- Power domains: the module is written now, on the owner's decision, although nothing in FreeBSD consumes power domains yet. It offers them through sysctl, with switching off by default.
