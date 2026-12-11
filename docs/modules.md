# Modules

Marks as in [background.md](background.md): **[M]** measured on a board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it. The first five modules build and have been loaded (`rpigio` is described in its own section): the Pi 5 ran `rpitemp`, `rpifreq`, `rpiwdog` and `rpirng` (phases 0 to 3), the Zero 2 W and the Pi 4 ran `rpitemp` and `rpipower` (phases 4 and 5).

## Layout

| Path | What it is |
| --- | --- |
| `driver/common/rpisoc_board.[ch]` | board profiles: how a board is recognised, where its blocks are, the temperature conversion; kernel-independent, host-tested |
| `driver/common/rpisoc_detect.[ch]` | kernel side: finds the running board (SMBIOS product first, then the device tree root) and maps a block by physical address |
| `driver/rpitemp/` | SoC temperature sensor, all three boards |
| `driver/rpifreq/` | CPU frequency, Pi 5 |
| `driver/rpiwdog/` | watchdog, Pi 5 |
| `driver/rpirng/` | hardware RNG, Pi 5 |
| `driver/rpipower/` | power domains, Pi 4 and Zero 2 W |
| `driver/rpigio/` | GIO bank 0 as gpio(4): WL_ON and BT_ON, Pi 5 |
| `driver/rpiauxspi/` | auxiliary SPI1 and SPI2 as spibus(4), Pi 4, Zero 2 W and Pi 3 B |
| `man/` | a section 4 manual page per module |
| `tools/` | on-board test scripts, one per phase of the [plan](plan.md); `vcprop`, a read-only firmware property probe |
| `tests/` | host tests of every kernel-independent file and of the `tools/` scripts |

Each module compiles the two common files into itself. Kernel-independent code sits in its own files (`*_conv`, `*_hw`, `*_prop`, `*_levels`, `*_mbox_hw`, `*_dom`) that build on any host; the kernel files only glue them to newbus, sysctl, cpufreq(4), watchdog(9), random(4) and the firmware driver.

## Board profiles

| Board | Recognised by | Blocks reached | Temperature register | Coefficients (slope, offset) |
| --- | --- | --- | --- | --- |
| Pi 5 | SMBIOS product `Raspberry Pi 5 Model B` | by physical address | `0x107d542000` + `0x200`, valid bit 16 **[M]** | −550, 450000 **[M]** |
| Pi 4 | device tree root `raspberrypi,4-model-b` | through the device tree | AVS monitor + `0x200` **[M]**, bits 16 and 10 both set in every sample; which is the valid flag is open **[U]** | −487, 410040 **[M]** |
| Zero 2 W | device tree root `raspberrypi,model-zero-2-w` | through the device tree | thermal block + `0x04` **[M]**, valid bit 10 **[M]** | −538, 412000 **[M]** |
| Pi 3 B | device tree root `raspberrypi,3-model-b` | through the device tree | thermal block + `0x04`, valid bit 10 in 1000 of 1000 samples, bit 16 never **[M]** | −538, 412000 from the device tree **[M]** |

Temperature in milli-degrees: `offset + slope × (raw & 0x3ff)`. Where the numbers come from:

- Pi 5: the fan module reads this register on this board and converts it with these coefficients **[M]** (its `driver/rp1fan_reg.h` **[R]**).
- Pi 4: the board's own device tree has `/thermal-zones/cpu-thermal` `coefficients` = `fffffe19 000641b8`, that is −487, 410040, and a `brcm,bcm2711-thermal` node under `avs-monitor@7d5d2000` **[M]** (`ofwdump`).
- Zero 2 W: the board's device tree has `/thermal-zones/cpu-thermal` `coefficients` = `fffffde6 00064960`, that is −538, 412000, and `thermal@7e212000` with `compatible` `brcm,bcm2837-thermal` and `reg` of 8 bytes **[M]** (`ofwdump`). `rpitemp` attached to that node on `simplebus` after `kldload` (the bus probed the new driver again). Reading the node's register at `+0x04` gave raw values 1672 to 1717, all with bit 10 set; with the coefficients above they differ from the firmware's `dev.cpu.0.temperature` by −1.5 to +1.3 °C over 1380 samples (mean +0.1 °C) and both rise together under load (correlation 0.996 over 280 samples, 41 to 63 °C) **[M]**. No FreeBSD source or vendor document in reach names the register layout, so the offset and valid bit rest on this match **[M]**, not on a document.
- Pi 4 sensor, measured **[M]**: `rpitemp` attaches on `simple_mfd` after `kldload` and reads the AVS monitor register `0x200` through its syscon; coefficients −487, 410040 come from the device tree. Raw 0x106e2 to 0x106e9, codes 723 to 747, bits 16 and 10 set in all 2123 samples. Against the firmware's `dev.cpu.0.temperature`: −1.9 to +2.0 °C, mean +0.03 to +0.07 °C over 1000 samples, 20 of 20 load and unload cycles; under load correlation 0.983 over 1123 samples at 46 to 58 °C. Two back-to-back firmware reads differ by up to 2.5 °C and two `rpitemp` reads by up to 2.4 °C, so the spread is the sensor's own. The profile accepts either bit; the same-board read-to-read spread on the Pi 5 is 3.85 °C over 7 codes.
- [U] Which of bits 16 and 10 is the valid flag on the Pi 4. Both were set in 900 further samples, at idle and under load, and in the first read after each of 15 loads **[M]**, never one alone, so the profile keeps both in `validMask`. Check: a sample taken before the firmware starts the sensor, which a module loaded after boot cannot reach; a boot-time read (loader or an early-loaded module) could.
- `rpitemp` reads the coefficients from the board's device tree itself, so the profile values are only a fallback.
- Pi 3 B **[M]**: `rpitemp` attaches with the device tree's coefficients; against the firmware's `dev.cpu.0.temperature` −1.6 to +1.7 °C, mean +0.06 °C over 1000 samples, 20 of 20 load and unload cycles, hence a default tolerance of 2.0 °C in `phase4-temp-vs-fw.sh`. `rpipower` attaches with 9 domains (`sdcard` and `usb` on), 20 of 20 cycles unchanged; the firmware refuses a switch of `i2c0` (`EIO`). `vcprop`: ids 0 to 10 known (0 and 3 on), 11 to 20 absent, firmware revision `0x6414467a`, the Zero 2 W's; `vcprop unknown` exits 3. `rpiwdog` and `rpirng` refuse with ENXIO, the tree's `bcmwd` and `bcmrng` being attached; `rpifreq` loads without attaching, the tree's `bcm2835_cpufreq` covers the board. Raw `SET_POWER_STATE` with read-back switched `id9` on (request 3) and off (request 0), 4 of 4 cycles with `powerd` stopped, the mailbox and the network answering after each, so the profile offers it (`0x3ff`, 10 domains); through the module `phase5-power.sh --toggle` (default `id9`) ends `outcome=switched`, 16 of 16, 3 of 3 runs, and the read-only run 7 of 7. `id10` exists but its switch-off was not tried, since it stalls the Pi 4 mailbox, so it stays out.
- Each profile also carries `powerIdMask`, the firmware device ids `rpipower` asks about: `0x7ff` (ids 0 to 10) on the Zero 2 W, `0x3ff` (ids 0 to 9) on the Pi 4, `0x3ff` (ids 0 to 9) on the Pi 3 B, 0 on the Pi 5, where `rpipower` does not attach.

Pi 5 block addresses **[M]**, read with `dtc -I dtb` from the device tree the Pi 5's firmware leaves on the boot partition. The `soc` bus maps `0x7c000000` to `0x10_7c000000`, and each node's `reg` plus that offset gives the profile's address. The FreeBSD tree, the UEFI firmware sources (`Bcm2712.h`, `Dsdt.asl`) and the ACPI tables describe none of them.

| Block | Physical address | Module |
| --- | --- | --- |
| power management (watchdog) | `0x107d200000` **[M]** | `rpiwdog` |
| RNG200 | `0x107d208000` **[M]** | `rpirng` |
| AVS monitor (temperature) | `0x107d542000` **[M]** | `rpitemp` |
| VideoCore mailbox | `0x107c013880` **[M]** | `rpifreq` (own client only) |

From the same device tree **[M]**:

- PM node `/soc/watchdog@7d200000`, compatible `brcm,bcm2712-pm` only, `reg` of `0x308` bytes at `0x107d200000`.
- RNG node `rng@7d208000`, compatible `brcm,bcm2711-rng200`, `reg` of `0x28` bytes at `0x107d208000`.
- Mailbox node `mailbox@7c013880`, compatible `brcm,bcm2835-mbox`, at `0x107c013880`.
- `soc` `dma-ranges`: bus `0xc0000000` is CPU address 0, 1 GiB long. The firmware node has an empty `dma-ranges`.
- `cpu-thermal` coefficients −550 and 450000, equal to the profile.
- ACPI has no `_CPC` and no `_PSS` **[M]**, and `devinfo` shows no firmware or mailbox device **[M]**.

`/dev/vcio` is created when `bcm2835_vcio` loads, whatever the hardware **[R]** (`bcm2835_vcio.c`, `DEV_MODULE`). Without an attached mailbox device its ioctl returns `ENXIO` **[R]** (`bcm2835_mbox_property`). Its presence therefore says nothing about the firmware interface.

## rpitemp

Publishes the SoC temperature.

- Pi 5: at load, maps the AVS block and reads the register on each query. It only reads; the fan module `rp1fan` reads the same register once a second, and neither one writes it.
- Pi 4: a newbus driver on `simple_mfd` for the `brcm,bcm2711-thermal` node. It reads the parent AVS monitor through its syscon.
- Zero 2 W: a newbus driver on `simplebus` for `brcm,bcm2837-thermal`, with the node's own register.
- Coefficients: the board's own `/thermal-zones/cpu-thermal` `coefficients` when present, otherwise the profile.
- The control register is never written: the firmware started the sensor.
- Measured on the Pi 5 beside `rp1fan` **[M]**: 1000 sample pairs, mean difference +0.18 °C, largest 2.3 °C; 20 of 20 load and unload cycles; the fan kept running. Back-to-back reads at steady load spread over 7 raw codes (3.85 °C), which is why the phase 1 default tolerance is 4.0 °C.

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
  1. `firmware`: the tree's `bcm2835_firmware_property()`, if a `bcm2835_firmware` device is attached. On the Pi 5 booted through ACPI none is attached and no mailbox device exists **[M]**, so the route there is `mailbox`.
  2. `mailbox`: its own polling client on the VideoCore mailbox (registers and property channel 8 as in the tree's `bcm2835_mbox.c` **[R]**). It runs when no firmware device is attached and the board profile's `mboxClientOn` allows it, which only the Pi 5 profile does; the loader tunable `hw.rpifreq.mailbox` overrides the profile (0 off, 1 on), set with `kenv` before `kldload` or in `loader.conf`. A profile without a mailbox address or DMA window (Pi 4, Zero 2 W) never uses it, whatever the tunable (`rpisocMboxClientOn`, host-tested in `tests/test_board.c`). The buffer is allocated in the profile's `mboxDma` window (below 1 GiB) and the client passes the bus address `0xc0000000` plus the physical address **[M]**, from the `soc` `dma-ranges`; the tree's `bcm2835_vcbus.c` uses the same mapping for BCM2711 **[R]**. An earlier version passed the physical address and the exchange failed. Exchanges now succeed **[M]**.
- A rate is set with the two-word `SET_CLOCK_RATE` body (clock id, rate in Hz) that the tree's `bcm2835_firmware.h` defines and `bcm2835_cpufreq` sends **[R]**, on both routes.
- Levels run from the firmware's maximum ARM clock rate down to its minimum, in steps of `hw.rpifreq.step_mhz`, and the minimum is always included. Detach restores the rate found at attach.

| Sysctl / tunable | Meaning |
| --- | --- |
| `hw.rpifreq.step_mhz` | loader tunable, step between levels, default 100 |
| `hw.rpifreq.mailbox` | loader tunable for the own mailbox client: -1 (default) board profile decides, on for the Pi 5; 0 off; 1 on. After attach it reads 1 or 0, the state in use |
| `hw.rpifreq.route` | `firmware` or `mailbox`, empty when not attached |

Measured on the Pi 5 **[M]**:

- With no tunable set, the module attaches with route `mailbox` and `hw.rpifreq.mailbox` reads 1, 2 of 2 loads; with `hw.rpifreq.mailbox=0` attach returns `ENXIO` and says the client is off, 1 of 1; with `hw.rpifreq.mailbox=1` it attaches as by default, 1 of 1. Every load unloaded cleanly, and `rp1fan` kept reading the temperature with no invalid reading throughout.
- `force_turbo` in `config.txt` decides the level count; see below.
- The read-back is the firmware's reported value. That the real clock follows is backed only by a coarse benchmark: 8.0 M at 2400 MHz against 5.0 M at 1500 MHz, a ratio of about 1.6. [U] Check: a calibrated benchmark per level, or the clock read by another means.
- `rpifreq` and `rpitemp` load side by side.

### force_turbo on the Pi 5

| `config.txt` | Firmware min / max | Levels (step 100) | Clock found at attach | `powerd` |
| --- | --- | --- | --- | --- |
| `force_turbo=1` | 2400 / 2400 MHz **[M]** | 1: 2400 MHz **[M]** | 2400 MHz **[M]** | nothing to choose |
| no `force_turbo` | 1500 / 2400 MHz **[M]** | 10: 1500 to 2400 MHz **[M]** | 1500 MHz, system idle **[M]** | 1500 to 2400 MHz under load **[M]** |

- The vendor's `config.txt` documentation (overclocking section) gives the Pi 5 defaults `arm_freq` 2400 and `arm_freq_min` 1500, and says `force_turbo=1` "forces maximum frequencies even when the Arm cores are not busy" **[R]**. The measured min and max match those defaults.
- Without the module nothing in FreeBSD asks for a rate: there is no `dev.cpu.0.freq` and `powerd` has no driver **[M]**. The clock found at attach is the firmware's own choice: 2400 MHz with `force_turbo=1`, 1500 MHz idle without it **[M]**. [U] Whether the firmware raises the clock under load on its own without `force_turbo`. Check: remove `force_turbo`, run a CPU load without the module, load `rpifreq` during the load and read `dev.cpu.0.freq` before `powerd` or any set (attach reads the current rate without changing it).
- With `force_turbo=1`, setting the one level reads back 2400 MHz **[M]**.

## rpiwdog

Drives the Pi 5 power-management watchdog through watchdog(9), so `watchdogd(8)` works.

- Registers as in the tree's `bcm2835_wdog.c` **[R]**: `RSTC`, `RSTS` and `WDOG` at `0x1c`, `0x20`, `0x24` of the power-management block, password `0x5a` in bits 31:24, timer 20 bits in units of 1/65536 s. On the Pi 5 the BCM2835 offsets work **[M]**: `watchdogd -t 8` arms the timer at 8589 ms and it is disarmed when `watchdogd` stops, 11 of 11; stopping `watchdogd` while armed resets the board, 2 of 2, and it was back in about 1.5 minutes both times. `RSTC` reads idle at load **[M]**. The node's only compatible is `brcm,bcm2712-pm` **[M]**, and no vendor document for the BCM2712 PM block is in reach **[U]**. The countdown on the Pi 5 **[M]**: with `watchdogd -t 8` armed, `hw.rpiwdog.ticks_left` read every 0.25 s fell by 15 740 to 15 760 ticks per step, 11 steps, i.e. about 63 000 ticks/s against the 65 536 the layout assumes (the steps include the shell's sleep and `sysctl` overhead, so the rate is a lower bound) **[U]**. Check: read the register around a timed `sleep` with a C program, or compare with a Pi 4 PM block read (`rpiwdog` does not load there, so it needs another reader). After `watchdogd` stops, the register stays frozen at its last value **[M]** (equal 3 s apart). No Pi 4 reading yet **[U]**: a read-only `/dev/mem` mapping of the PM block from user space returned one constant word for every offset, not register data, and a read of another unchecked SoC address through `/dev/mem` took the Pi 4 down until it rebooted **[M]**. Check: read the countdown from the kernel side, through the mapping `bcmwd` already holds, not through `/dev/mem`.
- Timeouts from 1 ms to 15.99 s. `WD_TO_16SEC` and longer are refused, so run `watchdogd -t 8` or shorter. The same limit applies to `bcmwd` on the Pi 4.
- `PM_RSTS` (the firmware's boot-partition bits) is never written.
- Unload is refused with `EBUSY` while this module's own arm is active. Disarming it without notice would leave `watchdogd` believing the machine is protected. Load never arms, and unload does not touch a timer that something else started before the module was loaded.

| Sysctl | Meaning |
| --- | --- |
| `hw.rpiwdog.timeout_ms` | armed timeout, 0 when off |
| `hw.rpiwdog.armed_count` | number of times it has been armed |
| `hw.rpiwdog.ticks_left` | the timer register (20 bits, 1/65536 s per tick), read live under the module mutex; 0 when the registers are not mapped. Falls while armed; when disarmed it is whatever the hardware holds and says nothing about protection |

## rpirng

Registers the Pi 5's RNG200 as a pure random(4) source (`RANDOM_PURE_BROADCOM`). random(4) polls it, so the module needs no callout of its own.

- Registers and behaviour as in the tree's `bcm2835_rng.c`, configuration `bcm2838` (`brcm,bcm2711-rng200`) **[R]**. Control `0x00` with enable bit 0, word count `0x24` masked with `0xff`, data `0x20`.
- Start sets the enable bit and leaves the other control bits alone. Unload restores the control value saved at load.
- The counters start from zero at each load.
- Each read takes only what the FIFO holds at that moment and never waits. After 10 empty reads in a row the block is stopped and started again, as `bcmrng` does, and the restart is counted. `bcmrng` also gives up after a second stall round; this module does not, so a dead block keeps restarting every 10 reads.
- On the Pi 5 the node is `brcm,bcm2711-rng200` **[M]**. The module is listed as a random(4) source, bytes delivered grew from 0 to 320 with no resets and no empty reads, 10 of 10 checks; the source is gone after unload and `/dev/random` still reads **[M]**.

| Sysctl | Meaning |
| --- | --- |
| `hw.rpirng.bytes` | bytes delivered |
| `hw.rpirng.resets` | stops and restarts after a stall |
| `hw.rpirng.empty` | reads that found the FIFO empty |

## rpipower

Power domains of the Pi 4 and Zero 2 W, the device tree node `raspberrypi,bcm2835-power`. The 15.1 tree has no power domain framework (no provider or consumer interface under `sys/dev`, `sys/arm`, `sys/arm64`) and no driver names that node **[R]**, so the module stands alone and offers the domains through sysctl.

- Added on `simplebus` when the profile's `powerIdMask` is not 0 and the device tree has the node; it needs an attached `bcm2835_firmware` and talks to it through `bcm2835_firmware_property()`, as `rpifreq` does. No mailbox client of its own.
- Firmware property tags `GET_POWER_STATE` (`0x00020001`), `SET_POWER_STATE` (`0x00028001`) and `GET_TIMING` (`0x00020002`), by device id: 0 SD card, 1 UART0, 2 UART1, 3 USB HCD, 4 I2C0, 5 I2C1, 6 I2C2, 7 SPI, 8 CCP2TX **[R]** (vendor page "Mailbox property interface" of the Raspberry Pi firmware). The page lists ids 9 and 10 without a device name **[R]**; the module calls them `id9` and `id10` and offers them only where the profile's `powerIdMask` has them (both on the Zero 2 W, `id9` on the Pi 4). State bit 0 is on; in a reply bit 1 means the device does not exist, in a request it asks the firmware to wait for stable power. Ids the firmware reports as absent are left out at attach.
- A switch on sends state 1 with the wait bit (request 3); a switch off sends state 0 without it (request 0) **[R]** (`rpipower_fw.c`). On the Pi 4, request 0 is the one that switched `id9` off; request 2 (off with the wait bit) did not **[M]**.
- Every set is followed by a get; a state that did not change gives `EIO`. A tag the firmware does not answer gives `EIO` too: `bcm2835_mbox_err()` returns `EIO` when the tag's response bit (`0x80000000`) is not set, and `bcm2835_firmware_property()` then copies nothing back, before any parse step of the module **[R]** (`bcm2835_mbox.c`, `bcm2835_firmware.c`). The get carries a sentinel with reserved bits set, so `EPROTO` means the firmware set the response bit without writing the value buffer.
- Switching is off unless the loader tunable `hw.rpipower.allow_control=1` is set (`EPERM` otherwise). The SD card domain holds the root file system and is never switched off (`EBUSY`).
- Attach records each domain's state. Unload puts back every domain the module switched and leaves the others alone; if one cannot be put back, unload fails and the module stays loaded.

| Sysctl / tunable | Meaning |
| --- | --- |
| `hw.rpipower.allow_control` | loader tunable, 1 allows `enable` writes; default 0 |
| `dev.rpipower.0.board` | the board profile's name; `phase5-power.sh --toggle` picks its domain by it |
| `dev.rpipower.0.domain.<name>.id` | firmware device id |
| `dev.rpipower.0.domain.<name>.state` | 1 on, 0 off, as the firmware reports it |
| `dev.rpipower.0.domain.<name>.enable` | write 1 or 0 to switch the domain |
| `dev.rpipower.0.domain.<name>.settle_us` | the firmware's `GET_TIMING` for the id |

Domain names: `sdcard`, `uart0`, `uart1`, `usb`, `i2c0`, `i2c1`, `i2c2`, `spi`, `ccp2tx`, `id9` on the Zero 2 W, the Pi 4 and the Pi 3 B, and `id10` on the Zero 2 W.

Measured on the Zero 2 W **[M]**:

- The module builds, loads and attaches with 9 of 9 domains; 20 of 20 unload and load cycles leave every state unchanged.
- The firmware reports `sdcard` and `usb` on and the other seven off. `settle_us` is 4000 for `uart0` and 1 for the rest.
- The firmware also answers ids 9 and 10, which the vendor page does not name, and reports 11 and 12 absent. Both read off at boot, and a raw `SET_POWER_STATE` with the wait bit turned each on and back off, read back each time, with the network up after. The module offers them as `id9` and `id10` on this board. What they power is not known **[U]**; check: a block that stops answering, or a current change, while one is off.
- The device tree's power-domain index is not the firmware device id: the `usb` node has index 6, `dsi` 17 and 18, `v3d` 10, while the firmware's USB is id 3. The tree's `dt-bindings/power/raspberrypi-power.h` numbers a different firmware interface **[R]**. The module takes no index from the device tree, only the presence of the node.
- The reported state is the firmware's own record, not whether the block is in use: `i2c1` reads off while BSC1 (`iichb0`) works, and `uart0` and `uart1` read off.
- On this board the firmware ignores `SET_POWER_STATE` for ids 2 and 4 to 8, 6 of 6 tried: the state stays off and `enable=1` returns `EIO`. Ids 9 and 10 switch. Ids 0, 1 and 3 were not tried. Through the module with 11 domains, `phase5-power.sh --toggle` (default `id9`) ends `outcome=switched`, 16 of 16: `id9` read 1 after the switch and 0 after the switch back and after a reload. `--toggle i2c0` ends `outcome=refused`, exit 3, 12 of 12: `enable=1` returns `EIO` and the state stays 0. The read-only run passes 7 of 7.

Measured on the Pi 4 **[M]**:

- `rpipower` attaches on `bcm2835_firmware` with 9 of 9 domains (ids 0 to 8); states and settle times unchanged over 20 of 20 cycles. `sdcard` and `usb` read 1, the others 0 although `uart0` carries the working console. `settle_us` is 4000 for `uart0` and 1 for the rest.
- The firmware ignores `SET_POWER_STATE` for `i2c0` (`EIO`, state stays 0), as on the Zero 2 W. `phase5-power.sh --toggle` ran 13 of 15, read-only 7 of 7.
- The device tree's index is not the firmware id here either: `usb@7e980000` and `xhci@7e9c0000` name index 6, `vec` 7, `csi` 12 and 13, `dsi` 17 and 18, while the firmware's USB is id 3 and its id 6 is I2C2 (`ofwdump`).

- The Pi 4 firmware knows ids 9 and 10 (see [vcprop](#vcprop)). Raw `SET_POWER_STATE` with read-back: `id9` switched on with request 3 and off with request 0, 4 of 4 cycles over two boots, the mailbox answering after each, so the Pi 4 profile offers it (`0x3ff`). `id10` switched on, but switching it off stalled the mailbox until the next boot (`timeout waiting for message on chan 8`, every later call `EIO`), 2 of 2 boots, once with `powerd` stopped **[M]**; so `id10` stays out of the Pi 4 profile. Request 2 (off with the wait bit) left both on **[M]**.

- Through the module on a fresh boot with `powerd` stopped, 10 domains: `--toggle id9` ends `outcome=switched`, 15 of 15, and the read-only run 7 of 7. `--toggle` of `uart1`, `i2c1`, `i2c2`, `spi` and `ccp2tx` each end `outcome=refused`, 12 of 12 (`enable=1` returns `EIO`, the state stays 0), with the mailbox answering after each **[M]**. So the Pi 4 firmware switches only `id9` of the ids tried (2 and 4 to 9).

[U] Whether the Pi 4 firmware switches ids 0, 1 and 3 (SD card, the console UART, USB). Not tried, as switching them off cuts the board off.
- A tag the firmware does not know reaches the module as `EIO`: on the Zero 2 W `vcprop unknown` got `EIO` 3 of 3, and the kernel logged `mbox response error`, so the firmware fails the whole reply code, not only the tag's response bit **[M]**. Either way `bcm2835_mbox_err()` returns `EIO` **[R]**. The same on the Pi 4, exit 3 with `mbox response error`, the mailbox answering after it **[M]**. Not run on the Pi 5 **[U]**.

## vcprop

`tools/vcprop` sends one firmware property tag through `/dev/vcio` and prints the reply, without loading any module. Build it with `make vcprop`; run it as root.

```sh
vcprop -l                               # the tags it sends
vcprop get_power_state 3 0xffffffff     # tag by name or number, then up to two request words
vcprop unknown                          # tag 0x000f0001, no firmware documents it
```

- It sends only tags that read: firmware revision, `GET_POWER_STATE`, `GET_TIMING`, and the clock, voltage, temperature and turbo getters of the tree's `bcm2835_firmware.h` **[R]**. Any other tag, a `SET_` tag included, is refused before the device is opened.
- The message is the one-tag layout of `rpifreqPropBuild()`, with a two-word value buffer. Output: `tag=… code=… size=… len=… val=… …` and exit 0; exit 1 when the transfer fails or the reply's code or tag is not the request's; exit 2 on a usage error.
- `/dev/vcio` hands the message to `bcm2835_mbox_property()`, which returns `EIO` and copies nothing back when the reply code is not success or a tag has no response bit, and clears that bit in the reply it copies back **[R]** (`bcm2835_mbox.c`, `bcm2835_vcio.c`). So `len` prints without bit 31, and an ignored tag shows as `EIO`, not as an unchanged buffer.
- One exception, `vcprop unknown`: it sends tag `0x000f0001`, outside every range of the vendor's "Mailbox property interface" page **[R]**, with an empty request. The firmware ignores a tag it does not know, so this is not a SET. It settles whether the firmware sets the response bit for an unknown tag: exit 0 and a line when the reply comes back (bit set), exit 3 when `/dev/vcio` returns `EIO` (bit not set), the two paths of `bcm2835_mbox_err()` **[R]**. On the Zero 2 W it exits 3, 3 of 3, with `mbox response error` in the kernel log: the reply code itself is not success **[M]**.
- The layout code, argument checks, reply check and run flow are in `tools/vcprop_msg.c` with host tests (`tests/test_vcprop.c`); `tools/vcprop.c` adds only `main()` and the ioctl.
- The build is identical on the Pi 4 and the Zero 2 W (same SHA-256), with the system compiler and `-Werror` **[M]**.

`GET_POWER_STATE` for ids 0 to 20 on the Zero 2 W, each once with request word 1 set to `0xffffffff` and once to 0 **[M]**: 42 of 42 replies with code `0x80000000` and `len` 8, and no kernel message. Every reply overwrote word 1.

| Id | State word | Meaning |
| --- | --- | --- |
| 0 | 1 | on (`sdcard`) |
| 1, 2 | 0 | off |
| 3 | 1 | on (`usb`) |
| 4 to 10 | 0 | off |
| 11 to 20 | 2 | the firmware says the device does not exist |

The firmware therefore knows ids 0 to 10 and none of 11 to 20, which agrees with what `rpipower` found for ids 9 to 12. Firmware revision `0x6414467a` **[M]**.

The same on the Pi 4 after a boot in which the mailbox answered **[M]**: 42 of 42 replies with code `0x80000000` and `len` 8, and the same table: ids 0 and 3 on, 1, 2 and 4 to 10 off, 11 to 20 absent. Firmware revision `0x603793c0` **[M]**.

The Pi 4 mailbox stops answering at times (`mbox0: timeout waiting for message on chan 8` and `response channel mismatch` on every call, `bcm2835_cpufreq` failing as well, every `vcprop` call `EIO`) until the next boot **[M]**. It happened once right after another project's VideoCore message test started, and twice right after a switch of id 10 off, once with `powerd` stopped, so `powerd` is not needed for it. Reads alone did not stall it **[M]**: with no switch since the boot, `vcprop` reads (`get_clock_rate`, `get_temperature`, `get_power_state 9`) gave 0 errors and no call over 2 s in three runs: 24 933 reads back to back with `powerd` running, 26 184 reads while `dev.cpu.0.freq` was set between 600 and 1500 MHz every 0.5 s (448 sets, each read back equal, `powerd` stopped), and 612 reads at one per second with `powerd` moving the clock between 600 and 1500 MHz under on and off load. So `/dev/vcio` reads next to `bcm2835_cpufreq`'s own mailbox use are not enough; the stalls seen so far followed a switch of id 10 off or the other project's test. [U] Whether another `SET` stalls it. Check: raw switches of other ids with the mailbox read after each.

## rpigio

Owns bank 0 of the Pi 5's BCM2712 GIO block and offers it as gpio(4), so other modules and `gpioctl(8)` drive WL_ON (pin 28) and BT_ON (pin 29) through `/dev/gpiocN` instead of each mapping the bank.

- Bank: DTB node `/soc/gpio@7d508500`, `brcm,brcmstb-gpio`, `reg` size `0x40`, bank widths 32 and 4, line names 20 `PWR_GPIO`, 28 `WL_ON`, 29 `BT_ON` **[M]** (`dtc -I dtb`). Bank 0 is the first `0x20` bytes, `0x107d508500` under ACPI; the board profile carries it. ACPI declares nothing there **[M]**.
- Attachment: `identify` adds a child of `nexus0` and sets the memory range with `bus_set_resource` **[R]** (`sys/arm64/arm64/nexus.c`: a direct child gets the range on a default allocation); then `gpiobus_add_bus` and `bus_attach_children`, as `pl061.c` does **[R]**. The module refuses on any board whose profile has no GIO bank. Attach holds the range until detach, so a second owner (the `hw.cywfm.pi5_wl_on` stage of `cywfm`) fails to map it, and this module fails attach with a message if the range is taken first.
- Layout, not public **[U]**: data word at `+0x04`, direction word at `+0x08`, 1 = input, no set or clear registers. Check: the direction word read at attach shows pin 20 as an input and pin 28 as an output (pin 29 either); if it does not, the device attaches read-only. At boot the word reads `0xefffffff`: only bit 28 clear, so BT_ON is an input there **[M]**. Whether the VideoCore firmware also writes the bank is unknown **[U]**; the read-back check would show it.
- Pins: 28 is a settable output, 29 reports input and output, 20 reports input, the rest report no capabilities. The one direction write is bit 29 (BT_ON), from input to output: in use mode on the first `GPIO_PIN_SETFLAGS` OUTPUT or the first store while it is still an input, the data bit is set to 0 first (radio off), then bit 29 is cleared and the word read back; it must differ from the old one in that bit only, and the pin must read 0, or the fault is latched like a failed store (`EIO`). An output is never put back to an input, no other direction bit is written, and pin 20 is never touched. Detach leaves BT_ON as it is. Names reach `gpioctl -l` through `gpio_pin_getname`.
- Stores: read, store, read back under a spin mutex. If the pin does not read back as written or another output changed (inputs excluded), both words are logged once and every later store fails with `EIO` until reload.
- Modes: `hw.rpigio.write=0` (default) is check mode: layout read and logged, nothing written, stores fail with `EIO`. `hw.rpigio.write=1` is use mode. Detach leaves the pins as they are.
- `/dev/gpiocN`: the unit number depends on the gpio controllers attached before; read it from `gpioctl -l -f`.

| Sysctl | Meaning |
| --- | --- |
| `hw.rpigio.write` | loader tunable, read only: 1 allows stores to pins 28 and 29 |
| `dev.gpio.N.state` (N: the controller's unit) | attached, check mode, read-only or failed, with the words read |

Measured on the Pi 5 **[M]**: the module builds with `-Werror` and no warning and attaches (`gpiobus0`, `gpioc0` with pins 0 to 31).

- Check mode: the direction word reads `0xefffffff`, so only bit 28 is clear: pin 20 (power button) and pin 29 (BT_ON) are inputs and pin 28 (WL_ON, data bit set, Wi-Fi powered) an output. `gpioctl -l` lists `20 PWR_GPIO<IN>`, `28 WL_ON<OUT>`, `29 BT_ON<IN>`. Bit 30, an input, changed between loads on its own.
- Use mode: `gpioctl -c 29 OUT` switched BT_ON, direction word `0xefffffff` to `0xcfffffff` (only bit 29 changed), data bit 29 stayed 0. The word stays `0xcfffffff` across unload and reload, as the module does not put it back. 10 of 10 cycles of `29 0`, read 0, `29 1`, read 1; one toggle each way; the level was left at 0 (radio off). `-c 29 IN` and `-c 20 OUT` fail with `EINVAL`, a store to pin 5 with `EINVAL`. 20 of 20 load and unload cycles in use mode with `/dev/gpioc0` present each time. The network stayed up; no store reached pin 28.
- A store to pin 29 in check mode fails with `EIO` **[M]**.
- [U] Whether the BT_ON line actually reaches the Bluetooth radio (only the register read-back was observed, not the radio), whether the firmware ever writes this bank, and the meaning of the other direction bits.
- Not run: any store to `WL_ON`, since Wi-Fi is the board's only link.
## rpiauxspi

The auxiliary SPI masters SPI1 and SPI2 of the BCM2835 family as spibus(4) controllers (issue #3). Pi 4, Zero 2 W and Pi 3 B; the Pi 5 profile has no aux SPI (`auxSpiClockId` 0) and the module does not attach there. Compiled against the 15.1 kernel headers (gcc syntax check with `-Wall`, no warning); not run on a board **[U]**.

Sources: the BCM2835 ARM Peripherals datasheet, chapter 2 **[R]** (registers, clock, pins in table 6-31); the FreeBSD tree **[R]** (`bcm2835_spi.c` for the spibus methods and the `"spi"` devclass, `uart_dev_mu.c` for the mini UART, `simplebus.c` for resources, `bcm2835_gpio.c` for the pin function sysctl, `bcm2835_firmware.h` for the clock id); the Pi 4's device tree dump **[R]**. No Linux source is used.

- Device tree **[R]** (Pi 4 dump): `/soc/aux@7e215000` (`brcm,bcm2835-aux`, `reg` 8 bytes: AUX_IRQ and AUX_ENABLES), `serial@7e215040` (mini UART, `reg` 0x40, disabled), `spi@7e215080` and `spi@7e2150c0` (`brcm,bcm2835-aux-spi`, `reg` 0x40 each, `#address-cells` 1, status `disabled`, one interrupt shared with the others). The Zero 2 W and the Pi 3 B are assumed to have the same nodes **[U]**; check: `ofwdump -ap` on each. No driver in the tree matches `brcm,bcm2835-aux-spi` or `brcm,bcm2835-aux` **[R]** (grep over `sys/`), so nothing competes for the nodes.
- Attachment: a driver on `simplebus` named `"spi"` (as `bcm2835_spi`) matching the compatible string. simplebus creates a device for a disabled node and its resource list holds the bus addresses that `simplebus_alloc_resource` maps through `ranges` **[R]**, so the module needs no board address. It does not require status `okay`: loading the module is the opt-in, because the default tree disables both nodes and the module cannot edit `config.txt`. `ofw_spibus` then adds the children of the node.
- Sharing with the mini UART **[R]**: `AUX_ENABLES` bit 0 is the mini UART, 1 SPI1, 2 SPI2. `uart_dev_mu.c` never writes `AUX_ENABLES`; it maps `serial@7e215040`, 0x40 bytes. The module maps its own 0x40-byte window (rid 0, from the node) and, as rid 1, the four bytes at aux base + 4, allocated `RF_SHAREABLE` and addressed from the node's bus address, so it does not conflict with a UART driver that maps its own window, or with a future driver of `aux@7e215000`. `AUX_IRQ` is never read or written. Attach: read, set only its own bit, write back, under a lock shared by both controllers; the bit's earlier state is kept. Detach: the controller is put in reset state (FIFOs cleared, block disabled), then the bit is cleared only if the module was the one that set it. A write from the mini UART's driver or from the firmware between the read and the write is possible; the window is a few instructions and the UART driver does not write the word **[R]**.
- Registers **[R]** (datasheet 2.1.1 and 2.3.4): CNTL0 `+0x00` (speed 31:20, CS pattern 19:17, variable width 14, enable 11, in rising 10, clear FIFOs 9, out rising 8, invert clock 7, MS bit out first 6), CNTL1 `+0x04` (shift in MS bit first bit 1), STAT `+0x08` (TX level 31:24, RX level 23:12, busy 6), PEEK `+0x0c`, IO `+0x20`, TXHOLD `+0x30`. The datasheet's register map lists IO at `0x90` and PEEK at `0x94`; its register descriptions give `0xa0..0xac`, `0xb0..0xbc` and `0x8c`. The module follows the descriptions **[U]**; the loop-back settles it. The STAT description lists bit count 5:0 and TX full, TX empty, RX empty at bits 4:2, which overlap, so only TX level, RX level and busy are used **[U]**.
- Transfer **[R]** (2.3.1, 2.3.3, variable width): each byte is one beat of 8 bits in variable-width mode, the FIFO word being `8 << 24 | byte << 16` (length in 28:24, data 23:0, first bit out is bit 23 with MS first). Writes to TXHOLD keep chip select asserted afterwards, writes to IO release it, so every byte but the last goes to TXHOLD, and the last also with `SPI_FLAG_KEEP_CS`. Up to four bytes (the FIFO depth) are loaded, then as many read back. The receive word holds the beat in its low byte **[R]** (the keep-input example in the datasheet). That the transmit data is read from bits 23:16 for a beat of 8, and not from bits 7:0, is read from the datasheet's "first bit is bit 23" only **[U]**; the loop-back shows it at once (all zero reads).
- Modes **[R]**: independent clock-in edge, clock-out edge and idle level, so modes 0 to 3 all exist. Mapping: idle level = CPOL, data changes on the rising edge when CPOL xor CPHA is 1 (out rising), else sampled on it (in rising). That the edges refer to the clock after inversion is not stated **[U]**; if they refer to the clock before it, modes 2 and 3 swap their edges.
- Chip select **[R]**: native lines CE0..CE2, active low only; `SPIBUS_CS_HIGH` returns `EINVAL`. The pattern in CNTL0 19:17 is written with only the selected line low; that bit 17 is CE0 is not stated **[U]**; check with a scope or a device on CE1.
- Clock **[R]**: `system clock / (2 * (speed + 1))`, speed 0 to 4095. The module takes the largest rate not above the device's: `speed = ceil(sys / (2 * want)) - 1`; above `sys / 2` it gives `sys / 2`; a rate below the slowest returns `ERANGE`. The system clock is the firmware's CORE clock, id 4 in the Pi 3, Pi 4 and Zero 2 W profiles (`auxSpiClockId`), read with `GET_CLOCK_RATE` through `bcm2835_firmware_property` **[R]** (same call as `rpipower`), at each transfer that may sleep; `SPI_FLAG_NO_SLEEP` uses the last rate. That CORE is the datasheet's system clock **[U]**; check: SPI clock on a scope against the computed rate. `hw.rpiauxspi.coreHz` overrides it. Whether the firmware changes CORE with load on the Pi 4 is not known **[U]**.
- Pins **[R]** (table 6-31, alt4): SPI1 GPIO 16 CE2, 17 CE1, 18 CE0, 19 MISO, 20 MOSI, 21 SCLK; SPI2 GPIO 40 MISO, 41 MOSI, 42 SCLK, 43 CE0, 44 CE1, 45 CE2. The board's device tree has pin groups `spi1_gpio16` and `spi2_gpio40` with `brcm,function` 3, which is alt4 **[R]**. The module never writes a pin function. Attach reads `dev.gpio.0.pin.P.function` for SCLK, MOSI and MISO through `kernel_sysctlbyname` and fails with a message and the command to set it unless it reads `alt4` **[R]** (`bcm_gpio_func_proc`); the chip select pin is read at the first transfer to it and the transfer fails with `EIO` otherwise. Reading the sysctl from attach is not run on a board **[U]**.
- Locking: one `sx` lock per controller serialises transfers (the firmware call may sleep); polled waits are bounded by `rpiauxspiTimeoutUs()`, and a timeout resets the controller and returns `EIO`.
- Not done: interrupt-driven transfers (the interrupt is shared with the mini UART, and the module does not claim it), DMA (the controller has none), post-input mode, DOUT hold time, extra chip select high time, active-high chip select, shift lengths other than 8.

| Sysctl | Meaning |
| --- | --- |
| `hw.rpiauxspi.coreHz` | loader tunable and run-time sysctl: system clock rate in Hz; 0 asks the firmware |

Files: `rpiauxspi_hw.[ch]` and `rpiauxspi_reg.h` (kernel-independent: location, enable rules, divider, control words, buffer split, pins; host tests in `tests/test_auxspi.c`, 100% of lines and branches), `rpiauxspi.c` (newbus, enable bit), `rpiauxspi_xfer.c` (transfer), `rpiauxspi_fw.c` (clock, tunable), `rpiauxspi_pin.c` (pin check).

On-board check **[U]**, in this order, on one board at a time, never touching the mini UART or Bluetooth:

1. `ofwdump -ap` for `brcm,bcm2835-aux-spi` and the register windows; `sysctl dev.gpio.0.pin.19.function dev.gpio.0.pin.20.function dev.gpio.0.pin.21.function`; the mini UART's state (`devinfo`, the Bluetooth link) and `AUX_ENABLES` before.
2. Wire MOSI (GPIO 20) to MISO (GPIO 19) with nothing else on SPI1; set the three pins to alt4 and the chip select pins as needed (`sysctl dev.gpio.0.pin.18.function=alt4`).
3. `kldload ./driver/rpiauxspi/rpiauxspi.ko`; expect `spi1: SPI1, system clock ... Hz` and `spibus`. Read `AUX_ENABLES` again: only bit 1 may differ from before; the Bluetooth link must be unaffected.
4. `spigen` on CE0 (a `spigen` device node, or `kldload spigen` and `devctl`), `spi(8)` or a small `SPIIOC_TRANSFER` program: 1, 4, 5 and 64 bytes with a pattern; each must read back as sent (the 5 and 64 byte cases cross the FIFO depth). All zero reads would mean the data position of the transmit word is wrong, a shifted pattern a wrong STAT or edge.
5. Modes 0 to 3 in loop-back, then, with a scope or a known device, SCLK against the computed rate (tests the clock id), idle level and edges per mode, and which CE pin falls for each chip select.
6. 20 load and unload cycles: `AUX_ENABLES` back to its start value each time, the mini UART untouched; unload with the bit already set before load leaves it set.

## Why rpiwdog and rpirng carry their own register code

The tree already has drivers for both kinds of block: `bcmwd` (`bcm2835_wdog.c`) and `bcmrng` (`bcm2835_rng.c`). Both are linked into GENERIC **[R]** (`sys/conf/files.arm64`). They attach only from a device tree, and their functions are static, so on the ACPI-booted Pi 5 nothing attaches **[M]**. A loadable module cannot reuse that code without a change in the tree. The tree change that would let these modules become attachments is in the backlog: export the register code behind a small interface and add an attachment that does not need a device tree.

## Build and test

```sh
make test        # host tests of the C code and of the tools/ scripts, any machine with a C compiler and a POSIX sh
make coverage    # fails below 98% lines or branches per file
make kcheck      # _KERNEL branches against a FreeBSD sys/ tree: SYSDIR=/usr/src/sys by default; clang for arm64, gcc as fallback
make modules     # FreeBSD 15.1 with kernel sources in /usr/src/sys
make install     # .ko to $(DESTDIR)/boot/modules, pages to $(DESTDIR)/usr/share/man/man4; `make uninstall` removes them and reruns `kldxref` for the modules that remain (the hints file is deleted only when no `.ko` is left)
make man-lint    # mandoc -T lint -W warning on man/*.4
make shellcheck  # shellcheck -x -s sh on tools/*.sh; fails on findings
make vcprop      # tools/vcprop, the /dev/vcio probe; any C compiler, runs on the Pi 4 and Zero 2 W
```

On a board: `kldload ./driver/rpitemp/rpitemp.ko`, then `sysctl hw.rpitemp`. Unloading reverses every step of loading. `make install` and `make uninstall` are covered on the host with stub module Makefiles (`tests/tools_cases/makefile_install.sh`); through the real bsd.kmod.mk on the Zero 2 W [M]: install into an absent `DESTDIR` creates `KMODDIR` and writes 5 `.ko`, `linker.hints` and 5 pages; uninstall from there leaves no file; uninstall beside another module (a copy of `cywfm.ko`) leaves that module and a `linker.hints` that `kldxref -d` shows naming it alone. The board's `kldxref` deletes `linker.hints` itself in a directory with no `.ko` [M], so the Makefile's own `rm -f` only covers a `kldxref` that does not.

### On-board test scripts

POSIX `sh` and `awk` in `tools/`, run as root on the board. Each prints a last line `RESULT <name> pass=<k> total=<n> ...` and exits non-zero on any failure; an exit trap unloads what the script loaded and puts back what it changed. Settings come from `RPISOC_*` environment variables, listed in each script's header. Host tests with stub commands: `tests/test_tools.sh` (`make -C tests test-tools`).

| Script | Board | What it checks |
| --- | --- | --- |
| `phase0-recon.sh BOOT_DIR OUT_DIR` | Pi 5 | read only: PM, RNG, mailbox and firmware nodes of the boot-partition device trees, `_CPC`/`_PSS` in ACPI, firmware device, `/dev/vcio` |
| `phase1-temp-vs-fan.sh` | Pi 5 | `rpitemp` beside `rp1fan`: 1000 samples within `RPISOC_TOLERANCE` (default 4.0 °C) of the fan module's reading, 20 load and unload cycles, fan running before and after |
| `phase2-freq.sh [--powerd]` | Pi 5 | `rpifreq` with `rpitemp` beside it: every level set and read back, temperature and a benchmark per level, optionally `powerd` under load |
| `phase3-rng.sh` | Pi 5 | `rpirng` among the random(4) sources, its counters growing while `/dev/random` is read |
| `phase3-wdog.sh [--hang]` | Pi 5 | `rpiwdog` armed by `watchdogd -t 8` and disarmed when it stops; `--hang` resets the board and runs only with `RPISOC_OWNER_PRESENT=1` |
| `phase4-temp-vs-fw.sh` | Pi 4, Zero 2 W | `hw.rpitemp` against the firmware's `dev.cpu.0.temperature`, 1000 samples, 20 cycles; on the Pi 4 which valid bit is set |
| `phase5-power.sh [--toggle [DOMAIN]]` | Pi 4, Zero 2 W, Pi 3 B | `rpipower` domains readable and unchanged over 20 load and unload cycles; `--toggle` switches one domain to the opposite state and back (never `sdcard`) with `RPISOC_OWNER_PRESENT=1`. Without DOMAIN it follows `dev.rpipower.0.board`: `id9` on every board it runs on. `RESULT` ends `outcome=switched`, `refused` (the firmware ignored the switch: `EIO` and the state unchanged; exit 3, no FAILs) or `failed` |

Each script has host tests with stub commands. On boards: phases 0 to 3 ran on the Pi 5, phase 4 and phase 5 on the Zero 2 W and the Pi 4 **[M]**. Phase 4 and phase 5 also ran on the Pi 4 **[M]**. `phase4-temp-vs-fw.sh` takes its default tolerance from `hw.rpitemp.board`: 3.0 °C on the Pi 4, 1.5 °C elsewhere; `RPISOC_TOLERANCE` overrides it and `RESULT` prints `tolerance=`.

### What the build has shown

- All five modules build with the kernel's `-Werror` flags on 15.1-RELEASE-p7 arm64 GENERIC, with only the system's `/usr/src/sys`, on the Pi 4, the Zero 2 W and the Pi 5 **[M]**. The SHA-256 of all five `.ko` is identical on the three boards for one commit **[M]**, and builds that differ only in comments give the same bytes **[M]**.
- `make install` on all three boards: 5 `.ko`, `linker.hints` and 5 pages **[M]**. On the Zero 2 W and the Pi 4 `rpitemp` and `rpipower` load from `/boot/modules` and unload cleanly. On the Pi 5 each of the five loads and unloads once by name, 5 of 5; `rpipower` loads and attaches nothing there, by design. With `rpigio` added, `make install` on the Pi 5 gives 6 `.ko` and 6 pages, and each of the six loads and unloads once by name, 6 of 6: `rpitemp` 49.1 °C from the profile's coefficients, `rpifreq` on its own mailbox client by default (`hw.rpifreq.mailbox=1`, 1 level at 2400 MHz with `force_turbo`), `rpiwdog` idle (`ticks_left` 0), `rpirng` registers its source, `rpigio` `attached`; Wi-Fi stays associated and `rp1fan` keeps its sensor (`sensor_ok` 1, speed 0 below its 50 °C trip) **[M]**.
- `nm -u` of each `.ko` lists only kernel symbols **[M]**. `rpifreq` and `rpipower` import `bcm2835_firmware_property`, which GENERIC exports **[M]**.
- The common files (`rpisoc_board.c`, `rpisoc_detect.c`) are compiled into each module, but their symbols stay local to it: the only global symbols two modules share are the linker set bounds (`__start_set_*`, `__stop_set_*`) that every module has **[M]**. Loading several `rpi*` modules together therefore has no symbol clash to fear; the kernel linker accepts `rpifreq` and `rpitemp` side by side on the Pi 5 **[M]**.
- Every module that compiles `rpisoc_detect.c` lists `ofw_bus_if.h` in its `SRCS`, because that file includes `dev/ofw/ofw_bus_subr.h`.
