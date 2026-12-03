# Modules

Marks as in [background.md](background.md): **[M]** measured on a board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it. The kernel-side files have not been compiled yet and no module has been loaded on any board, so every statement about runtime behaviour below is **[U]** until phase 1 to 4 of the [plan](plan.md) measure it.

## Layout

| Path | What it is |
| --- | --- |
| `driver/common/rpisoc_board.[ch]` | board profiles: how a board is recognised, where its blocks are, the temperature conversion; kernel-independent, host-tested |
| `driver/common/rpisoc_detect.[ch]` | kernel side: finds the running board (SMBIOS product first, then the device tree root) and maps a block by physical address |
| `driver/rpitemp/` | SoC temperature sensor, all three boards |
| `driver/rpifreq/` | CPU frequency, Pi 5 |
| `driver/rpiwdog/` | watchdog, Pi 5 |
| `driver/rpirng/` | hardware RNG, Pi 5 |
| `tests/` | host tests of every kernel-independent file |

Each module compiles the two common files into itself. Kernel-independent code sits in its own files (`*_conv`, `*_hw`, `*_prop`, `*_levels`, `*_mbox_hw`) that build on any host; the kernel files only glue them to newbus, sysctl, cpufreq(4), watchdog(9) and random(4).

## Board profiles

| Board | Recognised by | Blocks reached | Temperature register | Coefficients (slope, offset) |
| --- | --- | --- | --- | --- |
| Pi 5 | SMBIOS product `Raspberry Pi 5 Model B` | by physical address | `0x107d542000` + `0x200`, valid bit 16 | −550, 450000 |
| Pi 4 | device tree root `raspberrypi,4-model-b` | through the device tree | AVS monitor + `0x200`, valid bits 16 or 10 | −487, 410040 |
| Zero 2 W | device tree root `raspberrypi,model-zero-2-w` | through the device tree | thermal block + `0x04`, valid bit 10 | −538, 412000 |

Temperature in milli-degrees: `offset + slope × (raw & 0x3ff)`. Sources **[R]**: the Raspberry Pi Linux device trees `bcm2712-ds.dtsi`, `bcm2711.dtsi`, `bcm2837.dtsi` (thermal-zones `coefficients`) and drivers `bcm2711_thermal.c`, `bcm2835_thermal.c` (valid and data masks).

Pi 5 block addresses **[R]** (`bcm2712-ds.dtsi`, `bcm2712.dtsi`; the `soc` bus maps `0` to `0x10_0000_0000`):

| Block | Node | Physical address |
| --- | --- | --- |
| power management (watchdog) | `watchdog@7d200000`, `brcm,bcm2712-pm` | `0x107d200000` |
| RNG | `rng@7d208000`, `brcm,bcm2711-rng200` | `0x107d208000` |
| AVS monitor (temperature) | `avs-monitor@7d542000` | `0x107d542000` |
| VideoCore mailbox | `mailbox@7c013880` | `0x107c013880` |

## rpitemp

Publishes the SoC temperature.

- Pi 5: at load, maps the AVS block and reads the register on each query. It only reads; the fan module `rp1fan` reads the same register once a second, and neither one writes it.
- Pi 4: a newbus driver on `simple_mfd` for the `brcm,bcm2711-thermal` node. It reads the parent AVS monitor through its syscon.
- Zero 2 W: a newbus driver on `simplebus` for `brcm,bcm2837-thermal`, with the node's own register.
- Coefficients: the board's own `/thermal-zones/cpu-thermal` `coefficients` when present, otherwise the profile.
- The control register is never written: the firmware started the sensor.

| Sysctl | Meaning |
| --- | --- |
| `hw.rpitemp.temperature` | SoC temperature, `IK` (`sysctl` prints °C). An invalid reading, or one outside −40…150 °C, is counted and answers `EIO` |
| `hw.rpitemp.raw` | last raw register value |
| `hw.rpitemp.invalid` | count of invalid or implausible readings |
| `hw.rpitemp.board`, `slope`, `offset` | profile name and the coefficients in use |
| `dev.cpu.0.temperature` | the same value, added only when no other driver publishes it (the Pi 5); removed at unload |

[U] Whether loading the module after boot re-probes the already attached `simple_mfd` and `simplebus` children. Check: `devinfo -v | grep rpitemp` after `kldload`.

## rpifreq

Registers a cpufreq(4) driver on `cpu0` of the Pi 5, so `dev.cpu.0.freq`, `dev.cpu.0.freq_levels` and `powerd(8)` work.

- Added only when the profile has a mailbox address, and only when no other cpufreq driver (`bcm2835_cpufreq`, `cpufreq_dt`, `acpi_perf`) is already a child of `cpu0`.
- Route to the firmware, chosen at attach and logged:
  1. `firmware`: the tree's `bcm2835_firmware_property()`, if a `bcm2835_firmware` device is attached. Whether one is attached on the Pi 5 is **[U]**: `/dev/vcio` exists there **[M]**. Check: `devinfo | grep firmware`.
  2. `mailbox`: its own polling client on the VideoCore mailbox (property channel 8). The message buffer sits below 4 GiB, and its bus address is the physical address (the firmware node's `dma-ranges` is empty **[R]**).
- Levels run from the firmware's maximum ARM clock rate down to its minimum, in steps of `hw.rpifreq.step_mhz`, and the minimum is always included. Detach restores the rate found at attach.

| Sysctl / tunable | Meaning |
| --- | --- |
| `hw.rpifreq.step_mhz` | loader tunable, step between levels, default 100 |
| `hw.rpifreq.route` | `firmware` or `mailbox`, empty when not attached |

[U] The firmware accepts a set of the ARM clock from this client while it manages DVFS itself. Check: `sysctl dev.cpu.0.freq` before and after a set, and with `powerd` under load.

## rpiwdog

Drives the Pi 5 power-management watchdog through watchdog(9), so `watchdogd(8)` works.

- Registers: `PM_RSTC` `0x1c`, `PM_WDOG` `0x24`, password `0x5a000000`. The timer is 20 bits in units of 1/65536 s **[R]** (Linux `bcm2835_wdt.c`). The Linux `bcm2835-pm` driver treats `brcm,bcm2712-pm` with the same watchdog layout **[R]**.
- Timeouts from 1 ms to 15.99 s. `WD_TO_16SEC` and longer are refused, so run `watchdogd -t 8` or shorter. The same limit applies to `bcmwd` on the Pi 4.
- `PM_RSTS` (the firmware's boot-partition bits) is never written.
- Unload is refused with `EBUSY` while the watchdog is armed. Disarming it without notice would leave `watchdogd` believing the machine is protected.

| Sysctl | Meaning |
| --- | --- |
| `hw.rpiwdog.timeout_ms` | armed timeout, 0 when off |
| `hw.rpiwdog.armed_count` | number of times it has been armed |

## rpirng

Registers the Pi 5's RNG200 as a pure random(4) source (`RANDOM_PURE_BROADCOM`). random(4) polls it, so the module needs no callout of its own.

- Init follows the Linux `iproc-rng200.c` bcm2711 path **[R]**: bit-count threshold, FIFO threshold, clock divider and all 13 enable bits. A block that is already enabled is left as it is.
- Each read takes only what the FIFO holds at that moment and never waits. Until the generator has produced more than 16 bits after enable, a read returns nothing.
- On a lockout or NIST-failure status, the block is reset, its previous enable bits are restored, and the event is counted. Whether the bcm2711 variant reports errors in these bits is **[U]**: the Linux bcm2711 path does not check them.
- Unload deregisters the source and restores the control value saved at load.

| Sysctl | Meaning |
| --- | --- |
| `hw.rpirng.bytes` | bytes delivered |
| `hw.rpirng.resets` | resets after an error status |
| `hw.rpirng.empty` | reads that found the FIFO empty or the generator still warming up |

## Why rpiwdog and rpirng carry their own register code

The tree already has drivers for both blocks: `bcmwd` (`bcm2835_wdog.c`) and `bcmrng` (`bcm2835_rng.c`, which matches `brcm,bcm2711-rng200`). Both are linked into GENERIC **[R]** (`sys/conf/files.arm64`). They attach only from a device tree, and their functions are static, so on the ACPI-booted Pi 5 nothing attaches **[M]**. A loadable module cannot reuse that code without a change in the tree. The tree change that would let these modules become attachments is in the backlog: export the register code behind a small interface, add `brcm,bcm2712-pm` to `bcmwd`, and add an attachment that does not need a device tree.

## Build and test

```sh
make test        # host tests, any machine with a C compiler
make coverage    # fails below 98% lines or branches per file
make modules     # FreeBSD 15.1 with kernel sources in /usr/src/sys
```

On a board: `kldload ./driver/rpitemp/rpitemp.ko`, then `sysctl hw.rpitemp`. Unloading reverses every step of loading.
