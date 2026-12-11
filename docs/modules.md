# Modules

Marks as in [background.md](background.md): **[M]** measured on a board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it. All five modules build and have been loaded: the Pi 5 ran `rpitemp`, `rpifreq`, `rpiwdog` and `rpirng` (phases 0 to 3), the Zero 2 W and the Pi 4 ran `rpitemp` and `rpipower` (phases 4 and 5).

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
| `driver/rpigio/` | GIO bank 0 as gpio(4) (WL_ON, BT_ON), Pi 5 |
| `man/` | a section 4 manual page per module |
| `tools/` | on-board test scripts, one per phase of the [plan](plan.md); `vcprop`, a read-only firmware property probe |
| `tests/` | host tests of every kernel-independent file and of the `tools/` scripts |

Each module compiles the two common files into itself. Kernel-independent code sits in its own files (`*_conv`, `*_hw`, `*_prop`, `*_levels`, `*_mbox_hw`, `*_dom`, `*_rule`) that build on any host; the kernel files only glue them to newbus, sysctl, cpufreq(4), watchdog(9), random(4) and the firmware driver.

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
| GIO bank 0 (first 0x20 of 0x40) | `0x107d508500` **[M]** | `rpigio` |

From the same device tree **[M]**:

- PM node `/soc/watchdog@7d200000`, compatible `brcm,bcm2712-pm` only, `reg` of `0x308` bytes at `0x107d200000`.
- RNG node `rng@7d208000`, compatible `brcm,bcm2711-rng200`, `reg` of `0x28` bytes at `0x107d208000`.
- GIO node `gpio@7d508500`, compatible `brcm,brcmstb-gpio`, `reg` size `0x40`, bank widths 32 and 4, `brcm,gpio-direct`.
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

## rpigio

Owns bank 0 of the Pi 5's GIO block and offers it as gpio(4), so that other projects drive `WL_ON` (pin 28) and, where the hardware allows, `BT_ON` (pin 29) through `gpiobus` and `/dev/gpiocN` instead of each mapping the bank (a read-modify-write of one data word, so two mappers exclude each other). Written and host-tested; loaded on a Pi 5, read-only run only; no store has been tried yet **[U]**.

- Facts: the firmware's device tree has `/soc/gpio@7d508500`, `brcm,brcmstb-gpio`, `reg` size `0x40`, bank widths 32 and 4, and line names 20 `PWR_GPIO` (the `gpio-keys` power button), 28 `WL_ON`, 29 `BT_ON` **[M: dtc on the board, as for the other Pi 5 blocks]**. Bank 0 is the first 0x20 bytes, `0x107d508500` under ACPI. The profile's `gio` field holds base, bank size and the two word offsets. ACPI declares nothing at that address, and 15.1 GENERIC attaches no driver to it **[M]**.
- Attachment **[R]**: `identify` adds a child of `nexus0` and sets its memory range with `bus_set_resource()` (`arm64/arm64/nexus.c`: `nexus_add_child`, and `nexus_alloc_resource` takes the default range from that list for a direct child). `attach` takes it with `bus_alloc_resource_any(RF_ACTIVE)`, keeps it until detach (a second owner of the range fails), then `gpiobus_add_bus()` and `bus_attach_children()`. The driver and child are named `gpio` (the module is `rpigio`): `gpiobus` registers only under the `gpio` devclass (`EARLY_DRIVER_MODULE(gpiobus, gpio, ...)`, `dev/gpio/gpiobus.c`) and `gpioc` under `gpiobus`, so any other name gets neither **[R]**; with the name `rpigio` the first board run added `gpiobus0` that never attached and no `/dev/gpioc*` appeared **[M]**. The module depends on `gpiobus`. On any board whose profile has no `gio` base, `identify` adds nothing and `probe` answers `ENXIO`.
- Measured on the Pi 5 **[M]** (Wi-Fi associated through `cywfm` with `hw.cywfm.pi5_wl_on=0`, `rp1fan` running): the module builds with `-Werror` (`gpiobusvar.h` needs `opt_platform.h` in `SRCS`), `nm -u` lists kernel symbols only; it loads, reserves `0x107d508500` to `0x107d50851f`, and 20 of 20 unload and load cycles leave Wi-Fi and `rp1fan` unchanged. At attach `data` was `0x90108002` and `dir` `0xefffffff`. With the driver named `gpio` and the layout rule below, a second run: the device attaches as `gpio0` in state `attached`, `gpiobus0` and `gpioc0` (pins 0-31) under it, `/dev/gpioc0`; `gpioctl -l` lists `PWR_GPIO<IN>` 1, `WL_ON<OUT>` 1, `BT_ON<IN>` 0 and `gioN<IN>` for the rest; `gpioctl -c 29 OUT` is refused (`EINVAL`); 20 of 20 unload and load cycles end `attached`, Wi-Fi associated and `rp1fan` unchanged after.
- Pins, from the direction word read at attach: 28 (`WL_ON`) and 29 (`BT_ON`) are settable only if the word shows them as outputs; a pin of the two that was an input has the input capability only and reads as an input, and a set or toggle answers `EIO` without a write and without latching the failure state. 20 `PWR_GPIO` is input only (the power button's level can be read, nothing drives it); other pins have no capability. `gpio_pin_getname` gives `WL_ON`, `BT_ON`, `PWR_GPIO`, otherwise `gioN`, so `gpioctl -l` shows them. Pin count 32. The direction word is never written, and setting flags succeeds only for a pin's own capability and writes nothing.
- **BT_ON is an input on the Pi 5 at boot under UEFI [M]**: with the assumed layout `dir` bit 29 was set (input) and `data` bit 29 read 0. `rpigio` does not write the direction word, so it cannot drive `BT_ON` unless something else made it an output first. A consumer that needs `BT_ON` (the Bluetooth power control in freebsd-rpi-bt) has to check the pin's flags and handle `EIO`; changing the direction would be a separate decision, not made here.
- Checked store: read, store, read back under a spin mutex. A store that did not take, or one after which another output bit differs, logs both words, sets `dev.gpio.N.state` to `failed: before .. after ..` and fails this and every later store with `EIO`. Input bits are excluded. The decision is `rpigioWriteOk()` (`rpigio_rule.c`). On the Pi 5 **[M]**: `gpioctl -f /dev/gpioc0 28 1` with `WL_ON` already 1 (a store of the same level) returned 0, 10 of 10, read back 1, the state stayed `attached` and Wi-Fi stayed associated with traffic flowing; `gpioctl 29 1` and `gpioctl -t 29` on `BT_ON` (an input) returned `EIO` and left the state `attached`. A store that changes a level has not run **[U]**: the board's only network is Wi-Fi, which `WL_ON` low would cut. Check: with a console or Ethernet, `gpioctl -f /dev/gpioc0 28 0`, Wi-Fi must drop, then `28 1` and reload `cywfm`.
- Layout, partly supported: data word at `+0x04`, direction word at `+0x08`, 1 = input, no set or clear registers. Not in any source the project may use. The board's reading fits it: `dir` `0xefffffff` makes `WL_ON` the only output and `data` bit 28 read 1 while Wi-Fi was powered, bit 20 (`PWR_GPIO`, an input) read 1, and bit 30, an input, moved on its own between cycles **[M]**. That the data word is where a store lands is still **[U]**. Before any write, `rpigioLayoutOk()` requires the direction word to show pin 20 as input and pin 28 as output (`BT_ON` may be either). If it does not, the device attaches read-only: stores fail with `EIO`, dmesg says so, and the state sysctl reads `read-only, layout not as expected: ...`. Check for the store path: with the owner present, `gpioctl -f /dev/gpiocN 28 1` while Wi-Fi is up, then read back; the state must stay `attached`.
- Over 60 s with the module loaded and no store, pins 20, 28 and 29 read 1, 1, 0 throughout (120 reads) **[M]**. Whether the VideoCore firmware writes this bank at other times is unknown **[U]**. Check: read `data` repeatedly (`gpioctl -f /dev/gpiocN 28`) over a boot and a Wi-Fi power cycle with no store from the module and watch bits 28 and 29.
- Unload: `gpiobus_detach_bus()`, mutex destroyed, memory range released, child deleted. The pins keep the level they had; nothing is switched at load or unload.
- The `/dev/gpiocN` unit is assigned by gpioc and depends on the other gpio controllers present: on the Pi 5 under UEFI no other gpio controller attaches, and it was `gpioc0` (under `gpio0`) **[M]**; where others attach it can differ **[U]**. To find it: find the `gpio` unit N with `sysctl dev.gpio | grep %desc` (description `Raspberry Pi 5 GIO bank 0`), then the `dev.gpioc.M` whose `%parent` is the gpiobus under it, and confirm with `gpioctl -f /dev/gpiocM -l`.
- The device is a `gpio` device, so software that treats any attached `gpio` device as a conflict sees it.

| Sysctl | Meaning |
| --- | --- |
| `dev.gpio.N.state` | `attached: data 0x.. dir 0x..` (words at attach), `read-only, layout not as expected: data .. dir ..`, or `failed: before .. after ..` |

Host tests: `tests/test_gio.c` (layout including the measured `dir`, word, write check, per-pin capabilities, names, state text), 100% of lines and branches of `rpigio_rule.c`.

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
- `make install` on all three boards: 5 `.ko`, `linker.hints` and 5 pages **[M]**. On the Zero 2 W and the Pi 4 `rpitemp` and `rpipower` load from `/boot/modules` and unload cleanly. On the Pi 5 each of the five loads and unloads once by name, 5 of 5; `rpipower` loads and attaches nothing there, by design.
- `nm -u` of each `.ko` lists only kernel symbols **[M]**. `rpifreq` and `rpipower` import `bcm2835_firmware_property`, which GENERIC exports **[M]**.
- The common files (`rpisoc_board.c`, `rpisoc_detect.c`) are compiled into each module, but their symbols stay local to it: the only global symbols two modules share are the linker set bounds (`__start_set_*`, `__stop_set_*`) that every module has **[M]**. Loading several `rpi*` modules together therefore has no symbol clash to fear; the kernel linker accepts `rpifreq` and `rpitemp` side by side on the Pi 5 **[M]**.
- Every module that compiles `rpisoc_detect.c` lists `ofw_bus_if.h` in its `SRCS`, because that file includes `dev/ofw/ofw_bus_subr.h`.
