# Modules

Marks as in [background.md](background.md): **[M]** measured on a board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it. The first five modules build and have been loaded (`rpigio` and `rpiclk` are described in their own sections; `rpiclk` has host tests only): the Pi 5 ran `rpitemp`, `rpifreq`, `rpiwdog` and `rpirng` (phases 0 to 3), the Zero 2 W and the Pi 4 ran `rpitemp` and `rpipower` (phases 4 and 5).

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
| `driver/rpiclk/` | general-purpose clocks GPCLK0-2, Pi 4, Zero 2 W and Pi 3 B |
| `driver/rpibscs/` | BSC/SPI slave as an I2C peripheral, `/dev/rpibscs0`, Pi 3 B, Zero 2 W, Pi 4 |
| `driver/rpiauxspi/` | auxiliary SPI1 and SPI2 as spibus(4), Pi 4, Zero 2 W and Pi 3 B |
| `driver/rpipmic/` | MxL7704 PMIC temperature and ADC codes over iicbus(4), read-only, Pi 4 |
| `man/` | a section 4 manual page per module |
| `tools/` | on-board test scripts, one per phase of the [plan](plan.md); `vcprop`, a read-only firmware property probe; `gpiocount` (edge frequency and duty on a jumper-wired input pin through gpioc(4)), `wdograte` (countdown rate from a `"ticks ns"` sysctl) and `wdogpeek/` (test-only module, not shipped) |
| `tests/` | host tests of every kernel-independent file and of the `tools/` scripts |

Each module compiles the two common files into itself. Kernel-independent code sits in its own files (`*_conv`, `*_hw`, `*_prop`, `*_levels`, `*_mbox_hw`, `*_dom`, `*_calc`) that build on any host; the kernel files only glue them to newbus, sysctl, cpufreq(4), watchdog(9), random(4) and the firmware driver.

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
- [U] Which of bits 16 and 10 is the valid flag on the Pi 4. Both were set in 900 further samples, at idle and under load, and in the first read after each of 15 loads **[M]**, never one alone, so the profile keeps both in `validMask`. Check: a sample taken before the firmware starts the sensor. A module loaded after boot cannot reach it; only an early load from `loader.conf` and a reboot could, and the project does not change `loader.conf`, so this stays open. It does not change the readings: the profile accepts either bit, so a reading with only one of them set still counts as valid, and an all-clear register is still refused.
- `rpitemp` reads the coefficients from the board's device tree itself, so the profile values are only a fallback.
- Pi 3 B **[M]**: `rpitemp` attaches with the device tree's coefficients; against the firmware's `dev.cpu.0.temperature` −1.6 to +1.7 °C, mean +0.06 °C over 1000 samples, 20 of 20 load and unload cycles, hence a default tolerance of 2.0 °C in `phase4-temp-vs-fw.sh`. `rpipower` attaches with 9 domains (`sdcard` and `usb` on), 20 of 20 cycles unchanged; the firmware refuses a switch of `i2c0` (`EIO`). `vcprop`: ids 0 to 10 known (0 and 3 on), 11 to 20 absent, firmware revision `0x6414467a`, the Zero 2 W's; `vcprop unknown` exits 3. `rpiwdog` and `rpirng` refuse with ENXIO, the tree's `bcmwd` and `bcmrng` being attached; `rpifreq` loads without attaching, the tree's `bcm2835_cpufreq` covers the board. Raw `SET_POWER_STATE` with read-back switched `id9` on (request 3) and off (request 0), 4 of 4 cycles with `powerd` stopped, the mailbox and the network answering after each, so the profile offers it (`0x3ff`, 10 domains); through the module `phase5-power.sh --toggle` (default `id9`) ends `outcome=switched`, 16 of 16, 3 of 3 runs, and the read-only run 7 of 7. `id10` exists but its switch-off was not tried, since it stalls the Pi 4 mailbox, so it stays out.
- Each profile also carries `powerIdMask`, the firmware device ids `rpipower` asks about: `0x7ff` (ids 0 to 10) on the Zero 2 W, `0x3ff` (ids 0 to 9) on the Pi 4, `0x3ff` (ids 0 to 9) on the Pi 3 B, 0 on the Pi 5, where `rpipower` does not attach.
- Each profile carries `gpclk`, the clock sources `rpiclk` knows: oscillator 54 MHz on the Pi 4, 19.2 MHz on the Zero 2 W and the Pi 3 B (device tree `clk-osc`, **[R]**), PLLD 500 MHz on the Zero 2 W and the Pi 3 B only, 0 (not offered) on the Pi 4, and `oscHz` 0 on the Pi 5, where `rpiclk` does not attach (see [rpiclk](#rpiclk)).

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

- Registers as in the tree's `bcm2835_wdog.c` **[R]**: `RSTC`, `RSTS` and `WDOG` at `0x1c`, `0x20`, `0x24` of the power-management block, password `0x5a` in bits 31:24, timer 20 bits in units of 1/65536 s. On the Pi 5 the BCM2835 offsets work **[M]**: `watchdogd -t 8` arms the timer at 8589 ms and it is disarmed when `watchdogd` stops, 11 of 11; stopping `watchdogd` while armed resets the board, 2 of 2, and it was back in about 1.5 minutes both times. `RSTC` reads idle at load **[M]**. The node's only compatible is `brcm,bcm2712-pm` **[M]**, and no vendor document for the BCM2712 PM block is in reach **[U]**. The countdown on the Pi 5 **[M]**: with `watchdogd -t 8` armed, `hw.rpiwdog.ticks_left` read every 0.25 s fell by 15 740 to 15 760 ticks per step, 11 steps, i.e. about 63 000 ticks/s against the 65 536 the layout assumes. Each step is longer than the nominal 0.25 s by the shell's `sleep` and `sysctl` overhead, so this figure is an upper bound and fits the 62 500 measured on the Pi 4 **[U]**. Check: `tools/wdograte` on `hw.rpiwdog.sample` (see Measuring the countdown rate below). After `watchdogd` stops, the register stays frozen at its last value **[M]** (equal 3 s apart). On the Pi 4 the countdown was read from the kernel side through `tools/wdogpeek` (below) **[M]**; `/dev/mem` is not a route: a read-only mapping of the PM block from user space returned one constant word for every offset, and a read of another unchecked SoC address through it took the Pi 4 down until it rebooted **[M]**.
- Timeouts from 1 ms to 15.99 s. `WD_TO_16SEC` and longer are refused, so run `watchdogd -t 8` or shorter. The same limit applies to `bcmwd` on the Pi 4.
- `PM_RSTS` (the firmware's boot-partition bits) is never written.
- Unload is refused with `EBUSY` while this module's own arm is active. Disarming it without notice would leave `watchdogd` believing the machine is protected. Load never arms, and unload does not touch a timer that something else started before the module was loaded.

| Sysctl | Meaning |
| --- | --- |
| `hw.rpiwdog.timeout_ms` | armed timeout, 0 when off |
| `hw.rpiwdog.armed_count` | number of times it has been armed |
| `hw.rpiwdog.ticks_left` | the timer register (20 bits, 1/65536 s per tick), read live under the module mutex; 0 when the registers are not mapped. Falls while armed; when disarmed it is whatever the hardware holds and says nothing about protection |
| `hw.rpiwdog.sample` | `"ticks ns"`: the timer register and the kernel uptime in nanoseconds, read back to back inside one critical section, so a series of samples gives the countdown rate without shell overhead; `"0 0"` when the registers are not mapped |

**Measuring the countdown rate** (patch 0003 check 2). Result on the Pi 4 **[M]**: 62 500.5 to 62 500.6 ticks/s in 3 of 3 armed runs, residual 0.2 to 0.3 ticks over 16 samples, ratio 0.9537 to the 65 536 that `bcmwd` (`sec << 16`) and `rpiwdog` assume. One tick is 16 µs, so a timeout is about 4.9 % longer than requested: `watchdog -t 8` writes 524 288 ticks, which run out after about 8.39 s. Pi 5 not run yet **[U]**; its shell-bound 63 000 is an upper bound. Neither driver is changed on one board's reading and no vendor document gives the tick **[U]**. `tools/wdograte` takes N samples of a `"ticks ns"` sysctl, fits ticks against the kernel's timestamps by least squares and prints ticks/s, the 65536 the layout assumes, the ratio and the RMS residual. It flags a frozen counter (every sample equal: timer not running) and a rising one (wrap or re-arm during the run) and exits 3 for both. Build with `make wdograte`.

- Pi 5, `rpiwdog` loaded: `wdograte -n 20 -i 250 hw.rpiwdog.sample`. With `watchdogd` running the daemon pats the timer every few seconds, so the counter jumps up and the tool reports `rising`; use the one-shot run below for a clean fit.
- Pi 4 and Pi 3 B, where `bcmwd` holds the block and `rpiwdog` refuses: `tools/wdogpeek` (`make wdogpeek`, then `kldload ./tools/wdogpeek/wdogpeek.ko`) is a test-only module outside `MODULES`, `make install` and `make modules`. It finds the attached `bcmwd` device with `devclass_find("bcmwd")`, refuses to attach unless the driver name is `bcmwd` and its softc size equals the copy of `struct bcmwd_softc` in `tools/wdogpeek/bcmwd_softc.h` (from `bcm2835_wdog.c` **[R]**), and reads the timer with `bus_space_read_4` on `bcmwd`'s own handle at `regs_offset + 0x08`. It never writes a register. It exposes `hw.wdogpeek.sample` in the same format: `wdograte hw.wdogpeek.sample`. On the Pi 3 B **[M]**: `rpiwdog`, `wdogpeek` and `wdograte` build on the board with `-Werror`. With no `watchdogd` running, `wdogpeek` attaches beside `bcmwd` and the timer reads 0 in 8 samples 0.25 s apart, so `wdograte` reports `frozen` and exits 3. It loaded and unloaded 20 of 20 times, and Wi-Fi stayed associated. The armed run, which gives the rate, was not done there, because that board must not be reset **[U]**. On the Pi 4 **[M]**: the same build and the same frozen read (no `watchdogd` running, `bcmwd0` attached), 20 of 20 load cycles. Armed runs on the Pi 4 **[M]**: `watchdog -t 8` exits 0 and leaves the timer armed (the first sample reads 524 122 to 524 125), `wdograte -n 16 -i 250 hw.wdogpeek.sample` reports `counting down`, `watchdog -t 0` disarms it and the next 8 samples read `frozen` at the last value, 3 of 3, no reset, Wi-Fi stayed associated. The run was started with `daemon(8)` on the board so the disarm does not depend on the ssh session.
- One-shot armed run: arm once with the one-shot `watchdog(8)` (`watchdog -t 8`; the longest timeout the hardware takes is 15.99 s but `WD_TO_16SEC` is refused, so 8 s is the practical choice **[R]**), start `wdograte -n 16 -i 250` at once (4 s, well inside the timeout), then disarm with `watchdog -t 0`. `watchdog -t 8` leaves the timer armed after it exits and `watchdog -t 0` disarms it, on the Pi 4 with `bcmwd` **[M]**; on the Pi 5 with `rpiwdog` check `hw.rpiwdog.timeout_ms` after arming **[U]**. If the disarm is missed the board resets when the timer expires; do not do this on a board that must not reboot.
- Frozen-value read (safe anywhere): with the watchdog disarmed the register holds its last value, so `wdograte` reports `frozen`. That checks the sample path and the module, not the rate, and cannot cause a reset.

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
| `dev.rpipower.0.throttled.raw` | the firmware's `get_throttled` answer as a number; only where the firmware answers it |
| `dev.rpipower.0.throttled.now.<flag>`, `.since_boot.<flag>` | 0 or 1: bits 0-3 now, bits 16-19 since boot; `<flag>` is `under_voltage`, `arm_freq_capped`, `throttled`, `soft_temp_limit` |

#### get_throttled sysctls (issue #6, step 2)

`rpipower_throttled.c` sends the fixed firmware command `get_throttled` (tag `0x00030080`, the value buffer of `tools/vcprop gencmd`) through `bcm2835_firmware_property()` and shows the answer as the `throttled` nodes above. It was put in `rpipower` because that module already attaches on the Pi 3 B, Pi 4 and Zero 2 W with the tree's firmware device and no other module does: `rpifreq` attaches only where the profile has a mailbox address (the Pi 5, with its own client) **[R]** `rpifreqIdentify()`, and that client's buffer holds 9 words, not 256.

- Only the fixed command string is ever sent, no command text is reachable from userland. The value buffer layout and the answer parser are `driver/common/rpisoc_gencmd.[ch]`, shared with `tools/vcprop` (host-tested in `tests/test_vcgencmd.c`).
- Buffer: `bcm2835_firmware_property()` mallocs the message (`M_WAITOK`) and its only size rule is a length that is a multiple of 4 **[R]** `sys/arm/broadcom/bcm2835/bcm2835_firmware.c`; the 1024-byte value buffer and the decoded reply (about 2 KiB together) are on the heap in the module, not the stack.
- The read at attach decides whether the nodes exist. A firmware that answers `EIO` (the Pi 4's **[M]** with `tools/vcprop gencmd`) gets no `throttled` nodes; the module attaches as before, logs one line and `bcm2835_mbox` logs its tag error once. A reply with a nonzero status word or without `throttled=0x...` is `EIO` too. A later failed read returns its errno to the reader and never panics.
- Reads are cached for 1 s, errors too, under the module's lock; the nodes are in the module's sysctl context and go with it at detach.
- Pi 3 B through the kernel path **[M]**: the module builds on the board, the nodes are created and read `raw` 0 with every flag 0, the same as `vcprop gencmd get_throttled` (`throttled=0x0`), so the firmware answers with the request length word that `bcm2835_firmware_property()` leaves at 0. 20 of 20 load/unload cycles with a read of `raw` each time, Wi-Fi stayed associated. A nonzero flag was not seen, so the bit mapping is checked only by the host tests **[U]**; check under low supply voltage or heat.
- Pi 4 **[M]**: the module builds on the board, logs `firmware has no get_throttled (error 5), throttled sysctls not created`, attaches with its 10 domains, `dev.rpipower.0.throttled` does not exist, 20 of 20 load/unload cycles. Zero 2 W and Pi 5 untested; the Pi 5 has no firmware device on ACPI, so `rpipower` does not attach there.
- Compiled against the 15.1 headers (syntax and warnings with gcc, `make kcheck` for the shared file); not built as a module or run on a board.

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
vcprop gencmd get_throttled             # a read-only firmware command, tag 0x00030080
```

- It sends only tags that read: firmware revision, board model, revision, MAC and serial, the customer OTP read, `GET_POWER_STATE`, `GET_TIMING`, and the clock, voltage, temperature and turbo getters of the tree's `bcm2835_firmware.h` **[R]**. Any other tag, a `SET_` tag included, is refused before the device is opened.
- Board identity and OTP tags (issue #5). Numbers from the vendor's "Mailbox property interface" page (`github.com/raspberrypi/firmware/wiki`) **[R]** for the first four, and from the vendor's `raspiotp(7)` and "industrial use of the Raspberry Pi" documentation (`github.com/raspberrypi/utils`, `vcmailbox/raspiotp.7`) **[R]** for the last:

  | Name | Tag | Reply |
  | --- | --- | --- |
  | `get_board_model` | `0x00010001` | one word, model |
  | `get_board_revision` | `0x00010002` | one word, revision code |
  | `get_board_mac` | `0x00010003` | 6 bytes in network order; printed also as `mac=aa:bb:cc:dd:ee:ff` |
  | `get_board_serial` | `0x00010004` | u64 in two words, low word first; printed also as `serial=` and 16 hex digits |
  | `get_customer_otp` | `0x00030021` | request `start rows` (rows 1 to 8, start + rows <= 8), value buffer 2 + rows words: start, rows, then the rows; customer rows are OTP rows 36 to 43 on the register map of `raspiotp(7)` |

  `vcprop get_customer_otp 0 8` reads all eight rows (value buffer of 10 words, the most `rpifreqPropBuild()` takes). The write side of the OTP, `0x00038021` (program rows, lock with `0xaffe0000`, make unreadable with `0xaffebabe`), and the customer MAC set tag are not in the table and `vcprop` refuses them by number and by name, with host tests **[R]**. The main OTP (`vcgencmd otp_dump`) goes through the firmware's command interface, not a tag of the mailbox page, and a command tag can also write, so it is not offered **[U]**: if the vendor documents a read-only tag for it, add it to the table.
  - Tool only, no module: the answers do not change and a sysctl would add a module and a Pi 5 mailbox client for four static values. Reading goes through `/dev/vcio` as every other `vcprop` tag.
  - Pi 3 B **[M]**: every tag answers with code `0x80000000`. `get_board_serial` equals the serial U-Boot prints (`serial#`); `get_board_mac` equals the `ether` of the wired interface `ue0` (the Wi-Fi interface has its own address); `get_board_revision` is `0xa02082`, the revision of this Pi 3 B; `get_board_model` answers 0; `get_customer_otp 0 8` gives eight zero rows.
  - Pi 4 **[M]**: every tag answers with code `0x80000000`. `get_board_serial` equals the board's recorded serial, `get_board_mac` the `ether` of `genet0` (Wi-Fi has its own), `get_board_revision` is `0xd03114` (a Pi 4 Model B Rev 1.4), `get_board_model` answers 0, `get_customer_otp 0 8` eight zero rows.
  - [U] The Pi 5 and the Zero 2 W. Check on each: `vcprop get_board_serial` against the serial on the board label (or the revision and serial the firmware prints at boot), `vcprop get_board_mac` against the `ether` line of the board's wired interface in `ifconfig` (the Zero 2 W has only Wi-Fi: compare with its `ether`), `vcprop get_board_revision` against the model the board reports (`sysctl hw.model`, or `kenv` / `dmesg` for the board name), `vcprop get_customer_otp 0 8` replies with code `0x80000000` and eight rows, mostly zero on a board nobody programmed. On the Pi 5 `/dev/vcio` is not present when the stock tree has no vcio client there: then `EIO`/`ENOENT` is the answer, not a bug of the tag **[U]** (check `ls /dev/vcio`).
- The message is the one-tag layout of `rpifreqPropBuild()`, with a two-word value buffer (ten words for the customer OTP read). Output: `tag=… code=… size=… len=… val=… …` and exit 0; exit 1 when the transfer fails or the reply's code or tag is not the request's; exit 2 on a usage error.
- `/dev/vcio` hands the message to `bcm2835_mbox_property()`, which returns `EIO` and copies nothing back when the reply code is not success or a tag has no response bit, and clears that bit in the reply it copies back **[R]** (`bcm2835_mbox.c`, `bcm2835_vcio.c`). So `len` prints without bit 31, and an ignored tag shows as `EIO`, not as an unchanged buffer.
- One exception, `vcprop unknown`: it sends tag `0x000f0001`, outside every range of the vendor's "Mailbox property interface" page **[R]**, with an empty request. The firmware ignores a tag it does not know, so this is not a SET. It settles whether the firmware sets the response bit for an unknown tag: exit 0 and a line when the reply comes back (bit set), exit 3 when `/dev/vcio` returns `EIO` (bit not set), the two paths of `bcm2835_mbox_err()` **[R]**. On the Zero 2 W it exits 3, 3 of 3, with `mbox response error` in the kernel log: the reply code itself is not success **[M]**.
- The layout code, argument checks, reply check and run flow are in `tools/vcprop_msg.c` with host tests (`tests/test_vcprop.c`); `tools/vcprop.c` adds only `main()` and the ioctl.
- The build is identical on the Pi 4 and the Zero 2 W (same SHA-256), with the system compiler and `-Werror` **[M]**.

### vcprop gencmd (issue #6, step 1)

`vcprop gencmd <command>` sends a firmware command string with the mailbox tag `GET_GENCMD_RESULT`, `0x00030080`, and prints the answer. Words after `gencmd` are joined by single spaces. It is the transport for what the vendor's `vcgencmd` tool reads without VCHIQ; step 2 (`get_throttled` as a sysctl in `rpipower`) is described under rpipower; a rail table still waits for the answers below.

- Read-only by an allow-list, checked before `/dev/vcio` is opened (exit 2 otherwise; at most 1000 bytes, words of `[A-Za-z0-9_]` only where a name is taken):

  | Command | Reads | Source |
  | --- | --- | --- |
  | `get_throttled` | under-voltage, frequency cap, throttling, soft temperature limit: bits 0-3 now, 16-19 since boot | **[R]** vendor `vcgencmd` documentation (Pi 3 B, Pi 4, Pi 5) |
  | `measure_temp`, `measure_temp pmic` | SoC temperature; PMIC die temperature (Pi 4, Pi 5) | **[R]** vendor documentation, white paper RP-004340-WP for the PMIC |
  | `pmic_read_adc`, `pmic_read_adc <name>` | voltage and current of the PMIC rails, `EXT5V_V` (Pi 5 only) | **[R]** vendor power-supplies documentation |
  | `measure_volts [core\|sdram_c\|sdram_i\|sdram_p]`, `measure_clock <name>`, `get_config int`, `get_config str`, `version` | voltages, clocks, config, firmware version | **[R]** vendor `vcgencmd` documentation |

  Every other command is refused: any `set`, `otp_`, `vcos`, `bootloader_`, config writes, a second command after `;`, a different spelling or case. Host tests cover the allow-list, the refusals, empty and over-long input (`tests/test_vcgencmd.c`).
- Message: tag `0x00030080` (from issue #6; not in the vendor's mailbox page nor `vcmailbox(7)`), value buffer 1024 bytes (256 words). The request is a `u32` 0, then the command text NUL-terminated, rest zero, request length word = 4 + text length + 1 **[M: Pi 3 B]**: with the text at word 0 the firmware answers status `0xffffffff` and `error=1 error_msg="Command not registered"`. The header is built by `vcpropGencmdBuild()` in `tools/vcprop_gencmd.c` (value buffer by `rpisocGencmdValBuild()`), not by `rpifreqPropBuild()`: its `RPIFREQ_PROP_LIMIT_WORDS` of 10 is the kernel-shared limit and stays.
- Reply **[M: Pi 3 B]**: value word 0 a `u32` status (0 success), then the NUL-terminated answer text. The length word is not used: the firmware answers 4 (the status word alone) with the text after it, so the text runs to its NUL within the buffer; without NUL it is cut at the buffer with a warning. Output: the text, `status=0x........`, and for `get_throttled` two more lines, `now: under-voltage=no ...` and `since-boot: ...`.
- Exit: 0 a reply (also with a nonzero status word), 3 `EIO` from the device (the firmware did not answer the tag, as `vcprop unknown`), 1 other errors or a reply whose code or tag is wrong, 2 usage or command not allowed.
- Pi 3 B **[M]** (firmware `0x6414467a`): `get_throttled` gives `throttled=0x0`; `version` the firmware build line; `measure_temp` `temp=49.4'C`, matching `dev.cpu.0.temperature`; `measure_volts core` `volt=1.2813V`; `measure_clock arm` `frequency(48)=1200126000`; all status 0. `measure_temp pmic` answers the SoC temperature there (no such PMIC on the board).
- Pi 4 **[M]** (firmware `0x603793c0`): the tag gets `EIO` (`mbox response error`) with every request layout tried, the text at word 0 or after a 0 word, length n + 1 or 1024: this firmware does not know it. The mailbox answers normally after. A newer firmware may; not tried.
- [U] Zero 2 W and Pi 5: `vcprop gencmd get_throttled`, `version`, `measure_temp`; on the Pi 5 also `measure_temp pmic` and `pmic_read_adc`, after checking `/dev/vcio` exists.
- Code: `tools/vcprop_gencmd.[ch]` (allow-list, message header, run), `tools/vcprop_throttled.[ch]` (flag lines), dispatched from `vcpropRun()`; the value buffer and `get_throttled` parser are `driver/common/rpisoc_gencmd.[ch]`, shared with the kernel (`rpipower_throttled.c`).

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
## rpiclk

The three general-purpose clock generators GPCLK0-2 of the BCM2835 family (Pi 3 B, Zero 2 W, Pi 4), issue #2. The tree has no driver for them: `bcm2835_clkman` drives the clock manager for the PWM clock only and refuses every other unit **[R]** (`sys/arm/broadcom/bcm2835/bcm2835_clkman.c`, `bcm2835_clkman_set_frequency`). The module has host tests only; it has not been loaded on a board **[U]**.

- Registers **[R]** (Broadcom "BCM2835 ARM Peripherals" section 6.3, "BCM2711 ARM Peripherals" section 5.4): `CM_GP0CTL` at clock manager offset `0x70`, `CM_GP0DIV` `0x74`, GP1 `0x78`/`0x7c`, GP2 `0x80`/`0x84`; password `0x5a` in bits 31:24; `CTL`: MASH 10:9, FLIP 8, BUSY 7, KILL 5, ENAB 4, SRC 3:0 (0 gnd, 1 oscillator, 2 and 3 test, 4 PLLA, 5 PLLC, 6 PLLD, 7 HDMI aux, 8-15 gnd); `DIV`: DIVI 23:12, DIVF 11:0 in 1/4096 **[M]**: the Pi 3 B firmware leaves GP2 at DIVI 585, DIVF 3840 with MASH 1 on the oscillator, a DIVF too large for 1/1024, and 19.2 MHz / (585 + 3840/4096) is exactly 32768 Hz. The BCM2835 datasheet's example table (650 MHz to 18.32 MHz, DIVF 492) is a 1/1024 figure; the driver follows the board. The datasheets: SRC, MASH and DIV are not changed while BUSY=1, and SRC and MASH not in the write that asserts ENAB; ENAB stops the clock without glitches and BUSY drops when the last cycle ends; KILL is test and debug only. The same offsets are named in `bcm2835_clkman.h` (`BCM_GPIO0_CLKSRC` `0x70` and so on) **[R]**.
- The sequence (`rpiclk_hw.c`): clear ENAB keeping SRC, MASH and FLIP, wait for BUSY=0 (100 polls of 100 us, then `ETIMEDOUT`; the datasheet gives no stop time **[U]**, check: BUSY on a board at the slowest divider, DIVI 4095 of the oscillator, one cycle about 0.2 ms), write DIV, write CTL without ENAB, set ENAB, wait for BUSY=1. KILL is never written. Only the six GP registers are read or written; the PWM clock at `0xa0` and every other unit are not.
- MASH rules **[R]** (table "Effect of MASH Filter on Frequency"): minimum DIVI 1, 2, 3, 5 for 0 to 3 stages; with MASH on the output spreads and "the user must ensure that the module is not exposed to frequencies higher than 25MHz". The highest frequency is source / (DIVI - 0, 0, 1, 3) for 1, 2, 3 stages; the BCM2835 print has the min and max columns swapped, the BCM2711 print and the worked example (650 MHz, DIVI 35: 20.31 MHz at 3 stages) agree with this form, and the host tests use that example. The module refuses MASH settings above 25 MHz (`ERANGE`); integer division is not limited to 25 MHz (the datasheet's operating maximum is about 125 MHz, which the module does not check).
- Sources: the oscillator is the board's `clk-osc`, taken as 19.2 MHz on the BCM2835 family and 54 MHz on the BCM2711 **[U]** (check: `ofwdump -P clock-frequency` on the board's `clk-osc` node, and a frequency counter on the pin with `source=osc`). PLLD is 500 MHz on the BCM2835 family because `bcm2835_clkman` divides 500 MHz to get the PWM clock from source 6 **[R]**; that the GPCLK sees the same PLLD output is **[U]** (check: a frequency counter on the pin with `source=plld`), and for the BCM2711 the figure is not known, so the Pi 4 profile offers the oscillator only. PLLA, PLLC and HDMI are set by the firmware, their rates are unknown, and they are shown but not selectable.
- Coexistence with `bcm2835_clkman`: it allocates the whole `reg` range of the `cprman` node (`0x7e101000`, size `0x2000`) as an active bus resource without `RF_SHAREABLE` **[R]**, so a second bus allocation of any part of it would fail. `rpiclk` therefore does not use the resource manager: `rpiclk_fdt.c` reads the node's `reg` and the parent's `ranges` and `#address-cells`/`#size-cells` and translates `0x7e101070` (child bus address) to the CPU physical address (tested on the host with the BCM2835 and BCM2711 `ranges` forms), then maps it with `rpisocMap()`, the way the other modules map blocks by address. `bcm2835_clkman` writes only the PWM unit at `0xa0` **[R]**, so the registers do not overlap. The mapping is one page, of which only `0x70` to `0x87` are accessed. Whether the second mapping is accepted by the kernel on a board is **[U]** (check: `kldload rpiclk` attaches, `dmesg` is clean, and `bcm2835_pwm` still sets its clock).
- Attachment: `identify` adds a child of `simplebus` when the profile has an oscillator (`gpclk.oscHz`, 0 on the Pi 5) and a `cprman` node (`brcm,bcm2711-cprman`, `brcm,bcm2835-cprman`, `broadcom,bcm2835-cprman`) is in the device tree. It does not depend on `bcm2835_clkman` being attached.
- Interface: sysctl, not a `clk(9)` provider. Nothing in the tree consumes a GPCLK as a `clk` and a provider needs the clock framework's own `clknode` structures and a consumer to be of use, while the scope is "put a clock on a pin from userland", which sysctl covers with one node per unit. A provider is a later addition if a consumer appears.
- Control: read only unless the loader tunable `hw.rpiclk.allow_control=1` (`EPERM` otherwise). A unit running at attach is the board's and refuses writes (`EBUSY`): on the Pi 3 B the firmware runs GP1 from PLLD / 20 = 25 MHz and GP2 from the oscillator at 32768 Hz **[M]**; what they feed is not known **[U]** (check: the board's device tree users of the clocks, or stopping one with the owner present). The registers are the state: reads ask them, a write changes them. Attach writes nothing and remembers each unit's configuration; unload writes back the remembered configuration of every unit the module changed (so a clock the module enabled is disabled again; a unit left alone is not written), and fails if that cannot be done, leaving the module loaded.
- Pins are not set by the module: `dev.gpio.N.pin.P.function` is read-write in `bcm2835_gpio.c` **[R]**. Pins **[R]** (BCM2835 table "GPIO Alternative function select register", BCM2711 section 5.3): GPIO4 alt0 GPCLK0 (header pin 7), GPIO5 alt0 GPCLK1 (pin 29), GPIO6 alt0 GPCLK2 (pin 31), GPIO20 and 21 alt5 GPCLK0 and 1 (pins 38, 40).
- Not FM: FM broadcast frequencies are above the datasheet limit.

| Sysctl / tunable | Meaning |
| --- | --- |
| `hw.rpiclk.allow_control` | loader tunable, 1 allows writes; default 0 |
| `dev.rpiclk.0.board` | the board profile's name |
| `dev.rpiclk.0.gpN.source` | read `gnd`, `osc`, `testdebug0/1`, `plla`, `pllc`, `plld`, `hdmi`; write `osc` or `plld` |
| `dev.rpiclk.0.gpN.mash` | 0 to 3 |
| `dev.rpiclk.0.gpN.rate` | average Hz from the registers; write picks DIVI and DIVF for the nearest rate (`EINVAL`, `ERANGE` as the man page lists) |
| `dev.rpiclk.0.gpN.enable` | 1 when ENAB is set; write 0 or 1 |
| `dev.rpiclk.0.gpN.divi`, `.divf`, `.busy` | read only |

Host tests (`tests/test_clk.c`, 100% lines and branches of `rpiclk_calc.c` and `rpiclk_hw.c`): the word build and parse, the divider maths against the datasheet's worked table, the 25 MHz rule at its edges, the range translation, and the register sequence on a model of the generator (the order of writes, no write of DIV or SRC and MASH while BUSY is set, ENAB never in the same write as a source change, no KILL, bounded waits, other units untouched).

Measured on the Pi 3 B **[M]**: the module builds with `-Werror` and attaches beside `bcm2835_clkman` (the second mapping of the GP registers is accepted). With the tunable unset every write gives `EPERM`. With it set: GP0 (stopped, source `gnd`) takes `source=osc`, `mash=0`, `rate=1000000` (DIVI 19, 1.0105 MHz), `enable=1` sets BUSY, `enable=0` clears it; a MASH 1 rate on PLLD above 25 MHz gives `ERANGE`; GP1 and GP2 writes give `EBUSY`; unload puts GP0 back as found; 20 of 20 load cycles; Wi-Fi stays associated. The oscillator at 19.2 MHz and PLLD at 500 MHz fit the firmware's own GP1 and GP2 settings exactly. On the Pi 4 **[M]** (read only, control off): the module builds and attaches, and `board` reads `Raspberry Pi 4 Model B`. The firmware runs none of the three units: all three read `enable=0`, `busy=0`, `divi=0`, `divf=0`, `rate=0`, `source=gnd`, `mash=1`. A write gives `EPERM`, and the values were equal over 20 of 20 load cycles. Not done: the output on a pin, and the Zero 2 W **[U]**; the pin run is scripted in `tools/clk-pin.sh`, which counts the edges on the board itself over a jumper wire from GPIO4 to a free input pin, no counter or scope (see [On-board test scripts](#on-board-test-scripts)). Which input pin is free is **[U]** and differs per board: check `gpioctl -l` on it.

## rpibscs

The BSC/SPI slave block of the BCM2835 family (Pi 3 B, Zero 2 W, Pi 4) as an I2C peripheral: another controller addresses the board as a 7-bit slave, and `/dev/rpibscs0` gives the bytes it wrote and takes the bytes it will read. Source of every register fact: Broadcom *BCM2835 ARM Peripherals*, chapter 11 **[R]**, pins from the GPIO alternate function tables of that document and of *BCM2711 ARM Peripherals* **[R]**. The module builds against the tree and its host tests pass, and on the Pi 4 and the Pi 3 B it builds as a module and loads read-only **[M]** (results below); the master-side checks need a second board **[U]**, plan at the end of this section.

- Interface: FreeBSD 15.1 has no iicbus slave interface (`dev/iicbus` has the `IIC_SLAVE` request flag and no slave-mode method) **[R]**, so the scope is a character device. SPI slave mode (CR bit 1) is left out: with no frame boundary visible in the registers, a byte stream is not an SPI slave interface **[U]** how a frame is delimited; check: CE_N and the FIFO levels against a master.
- Block: bus address `0x7e214000`, one block, no DMA, 7-bit addressing, no clock stretching, up to 400 kHz **[R]**. The physical address is the bus address translated by the `ranges` of the board's `/soc` node, read at load (`rpibscs_fdt.c`); the GPIO block (`0x7e200000` **[R]**) is translated the same way and only read. The Pi 4's datasheet gives `0xfe000000` for the peripheral window in low peripheral mode **[R]**; the translated values on each board are **[U]**. Check: `ofwdump -p /soc` `ranges`, and the log line at load.
- Registers (word offset x 4) **[R]**: `DR` 0x00 (read pops RX, write pushes TX), `RSR` 0x04 (bit 0 overrun, bit 1 underrun), `SLV` 0x08 (address in bits 6:0), `CR` 0x0c, `FR` 0x10, `IMSC` 0x18. `CR`: EN bit 0, SPI bit 1, I2C bit 2, BRK bit 7, TXE bit 8, RXE bit 9. `FR`: TXBUSY 0, RXFE 1, TXFF 2, RXFF 3, TXFE 4, RXBUSY 5, TXFLEVEL 10:6, RXFLEVEL 15:11. The module starts with `CR` = EN, I2C, RXE, TXE (`0x305`) and leaves `HOSTCTRLEN`, `ENCTRL` and `ENSTAT` at 0, so the master's first byte is data, not a host control or status register.
- Pins **[R]**: alt3 is the block. Pi 3 B and Zero 2 W: GPIO18 SDA, GPIO19 SCL (GPIO20 MISO, GPIO21 CE_N for SPI). Pi 4: GPIO10 SDA, GPIO11 SCL (GPIO9 MISO, GPIO8 CE_N); there GPIO18 to 21 are not routed to the block, they are PCM and SPI1 and SPI6 pins. Alt0 on GPIO18 to 21 of the Pi 3 B and Zero 2 W is PCM, alt0 on GPIO10 and 11 of the Pi 4 is SPI0. Enabling reads GPFSEL and refuses with `ENXIO` and a log line naming the pin and its function unless both I2C pins are alt3; the module never writes a pin function, the user sets it (for example with `gpioctl` or the firmware's `config.txt`) before enabling.
- Mode: polled. The tree has no device tree node for the block, so there is no interrupt resource; its interrupt is GPU interrupt 43 **[R]** and how it reaches each board's interrupt controller is not established here **[U]**. A callout every `poll_us` (default 1000 us) moves up to 32 bytes each way between the FIFOs and 4 KiB rings and runs only while enabled. Limit: the FIFO depth is not stated (the level fields are 5 bits wide, so at most 31 entries) **[U]**; at 400 kHz a 1 ms poll can overrun a FIFO of 16 inside a burst longer than about 16 bytes, counted in `overruns` (RSR.OE). Lower `poll_us` or keep master transfers short. There is no clock stretching, so the module cannot hold the master off.
- Lifecycle: loading maps the two blocks and creates `/dev/rpibscs0` (root, 0600, one opener); no register is read or written. `hw.rpibscs.enable=1` checks the address is set, the pins, and that `CR.EN` is clear (someone else has the block otherwise: `EBUSY`), saves `CR` and `SLV`, clears the FIFOs (`CR.BRK`), clears `RSR` and `IMSC`, sets the address and writes `CR`. `enable=0` and unload do the mirror: callout stopped, `CR` = 0, then `SLV` and `CR` written back as found (EN clear), sleeping readers and writers woken with `ENXIO`.
- Address: `hw.rpibscs.address` or the ioctls in `driver/rpibscs/rpibscs_ioctl.h`, 0x08 to 0x77 (the I2C reserved addresses refused), changeable while running.
- `read(2)`: waits for a byte unless `O_NONBLOCK` (`EWOULDBLOCK`), then returns what the ring holds. `write(2)`: waits for room in the TX ring; the bytes reach the TX FIFO at the next poll and go out as the master reads. `poll(2)`/`select(2)` supported. When the master reads with nothing queued the block underruns (`RSR.UE`, `underruns`); what the master receives then is not stated **[U]**. Check: a master reading with nothing queued; log the bytes.

| Sysctl | Meaning |
| --- | --- |
| `hw.rpibscs.enable` | 1 enables (pins, address and ownership checked), 0 disables |
| `hw.rpibscs.address` | 7-bit slave address, 8 to 119; 0 until set |
| `hw.rpibscs.poll_us` | poll period, 100 to 100000 |
| `hw.rpibscs.board` | board profile name |
| `hw.rpibscs.pins` | function of the four profile pins, read only (GPFSEL) |
| `hw.rpibscs.regs` | `CR`, `SLV`, `FR`, `RSR` as read now (reads registers, never `DR`) |
| `hw.rpibscs.rx_bytes`, `tx_bytes`, `overruns`, `underruns`, `rx_stalls` | counters; `rx_stalls` counts polls that left bytes in the FIFO because the RX ring was full |

Ambiguities in the chapter, all **[U]**: (1) it describes the status flags twice, in `DR` bits 31:16 and in `FR` bits 15:0 with different positions, and the `CR` text for `INV_TXF` and `INV_RXF` names "bit 6" and "bit 7"; the module uses `FR` and only the single-bit empty and full flags for decisions, the levels are decoded and not used. Check: with the block enabled and no master, write one byte to `DR` and read `FR` (`hw.rpibscs.regs`): TXFE should clear and TXFLEVEL read 1. (2) `RSR` errors are "cleared by writing 0"; the module writes 0 and counts again if the bit stays. Check: provoke an overrun and read `RSR` twice. (3) Whether `CR.BRK` clears itself; the module writes `CR` = 0 right after it. (4) Whether reading the block's registers is safe while it is disabled and clock gated; the module reads none before `enable`, except through `hw.rpibscs.regs`, which a user asks for.

Pi 4 read-only run **[M]**: the module builds on the board with the tree's kernel headers; no master is attached and `hw.rpibscs.enable` stays 0, so nothing is transferred. Attach maps the block and the GPIO block and creates the device: it writes no register and changes no pin (the code path was read first **[R]**). The load line gives the block at `0xfe214000` and the GPIO block at `0xfe200000`, so the translation through `/soc` `ranges` matches the datasheet's low peripheral window. `hw.rpibscs.regs` reads `CR` 0, `SLV` 0, `FR` `0x12` (RXFE and TXFE set), `RSR` 0, the reset values. `hw.rpibscs.pins` reads GPIO8 to GPIO11 as `input` (the block's pins, not alt3). GPIO18 to GPIO21 (the PCM pins) read `input` before, during and after, as do GPIO8 to GPIO11 through `dev.gpio.0`. 20 of 20 load and unload cycles gave the same registers and pins every time, left no module in `kldstat`, no `/dev/rpibscs0` and no `hw.rpibscs`, with no fault in the log; Wi-Fi stayed associated and the Bluetooth and Wi-Fi modules of the board were untouched. The enabled path (pins alt3, address, `CR` write) was not run **[U]**.

Pi 3 B read-only run **[M]**: the module builds on the board; `hw.rpibscs.enable` is never set, so nothing is transferred, and the code path was read first (attach maps the block and the GPIO block, creates the device, writes no register, changes no pin **[R]**). The load line gives the block at `0x3f214000` and the GPIO block at `0x3f200000`, the bus addresses translated through the `/soc` `ranges` (`0x7e000000` to `0x3f000000`, size `0x01000000`); `hw.rpibscs.board` reads `Raspberry Pi 3 Model B`. `hw.rpibscs.regs` reads `CR` 0, `SLV` 0, `FR` `0x12` (RXFE and TXFE set), `RSR` 0, the reset values, so reading the disabled block is safe on this board (ambiguity 4 below). `hw.rpibscs.pins` and `dev.gpio.0.pin.N.function` read GPIO18 to GPIO21 (SDA, SCL, MISO, CE_N, and also the PCM pins) as `input` before, while loaded, after unload and after the cycles. 20 of 20 load and unload cycles without an error, `kldstat` identical to the start, Wi-Fi associated throughout, the audio, Bluetooth and Wi-Fi modules of the board untouched. Not run: the refusal check (b) and everything with the block enabled **[U]**.

On-board plan, needs a second board as I2C master, wired SDA to SDA, SCL to SCL and ground to ground (3.3 V logic on both; the bus needs pull-ups on SDA and SCL from the master or the wiring, the module changes no pin pull): (a) read-only first: `kldload rpibscs`, `sysctl hw.rpibscs.board hw.rpibscs.pins`, check the load log line for the two translated addresses against `ofwdump`; `sysctl hw.rpibscs.regs` and compare with the reset values (`CR` 0, `SLV` 0, `FR` with RXFE and TXFE set); (b) with the pins not in alt3, `sysctl hw.rpibscs.address=0x42 hw.rpibscs.enable=1` must fail with `ENXIO` and a log line, `regs` unchanged; (c) set the pins to alt3 outside the module, enable, check `regs` shows `CR` `0x305`, `SLV` `0x42`; (d) the FR check above; (e) master side: `i2cdetect`-style scan finds `0x42`; master writes N bytes, `cat /dev/rpibscs0` shows them, `rx_bytes` grows by N; (f) `echo -n abc > /dev/rpibscs0`, master reads 3 bytes, compare; then a master read with nothing queued to see `underruns` and the bytes returned; (g) a 16 and a 32 byte master write at 100 kHz and 400 kHz, `overruns` and `poll_us` 100 versus 1000; (h) `enable=0`, `regs` shows `CR` and `SLV` back as at load, the master's scan no longer finds the address; 20 enable and disable cycles and 20 load and unload cycles; (i) an open reader blocked in `read` while unloading returns `ENXIO` and unload completes.
## rpiauxspi

The auxiliary SPI masters SPI1 and SPI2 of the BCM2835 family as spibus(4) controllers (issue #3). Pi 4, Zero 2 W and Pi 3 B; the Pi 5 profile has no aux SPI (`auxSpiClockId` 0) and the module does not attach there. Compiled against the 15.1 kernel headers (gcc syntax check with `-Wall`, no warning). Pi 3 B **[M]**: built and loaded, attach refusal path only (see "Measured on the Pi 3 B" below); transfers, the clock and the `AUX_ENABLES` handling have not run on any board **[U]**.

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

Measured on the Pi 3 B **[M]**, load only, no pin function changed, no transfer. The code path was read first: attach checks SCLK, MOSI and MISO on alt4 before it reads or writes any register, so with the pins elsewhere it writes nothing **[R]**. The device tree has `aux@7e215000` (`brcm,bcm2835-aux`), `serial@7e215040` with status `okay` (the mini UART, used by the board's Bluetooth modules) and `spi@7e215080`, `spi@7e2150c0` with status `disabled`, as on the Pi 4 (the assumption above is settled). The module builds and loads, and both nodes get a device (`mem 0x7e215080-0x7e2150bf` and `0x7e2150c0-0x7e2150ff`), each of which refuses before any register access: SPI1 because GPIO 21 reads `input`, SPI2 because GPIO 42 reads `alt0`, each with the message naming `sysctl dev.gpio.0.pin.N.function=alt4`, and `device_attach` returns 6 (`ENXIO`). So `AUX_ENABLES` was never touched, no `spibus` child exists, and the mini UART and Bluetooth were unaffected. GPIO 16 to 21 and 44, 45 read `input`, GPIO 40 to 43 `alt0` (the audio jack's PWM and SPI2's pins), identical before, while loaded, after unload and after the cycles. Reading the pin sysctl from attach through `kernel_sysctlbyname` works. `hw.rpiauxspi.coreHz` reads 0. 20 of 20 load and unload cycles without an error, `kldstat` identical to the start, Wi-Fi associated throughout. Two `clk_fixed2: clock-fixed has no clock-frequency` lines appeared in the log during the run; their origin is not established **[U]**, check: `dmesg` of a boot without the module. Not run: the attached path (pins on alt4, `AUX_ENABLES`, loop-back), which needs the owner to set the pins; GPIO 19 to 21 are PCM pins and 40 to 45 include the jack's pins on this board.

On-board check **[U]**, in this order, on one board at a time, never touching the mini UART or Bluetooth (steps 1 to 6 are scripted in `tools/auxspi-loop.sh`, except the scope readings and `AUX_ENABLES`, which needs a register read the base system does not have):

1. `ofwdump -ap` for `brcm,bcm2835-aux-spi` and the register windows; `sysctl dev.gpio.0.pin.19.function dev.gpio.0.pin.20.function dev.gpio.0.pin.21.function`; the mini UART's state (`devinfo`, the Bluetooth link) and `AUX_ENABLES` before.
2. Wire MOSI (GPIO 20) to MISO (GPIO 19) with nothing else on SPI1; set the three pins to alt4 and the chip select pins as needed (`sysctl dev.gpio.0.pin.18.function=alt4`).
3. `kldload ./driver/rpiauxspi/rpiauxspi.ko`; expect `spi1: SPI1, system clock ... Hz` and `spibus`. Read `AUX_ENABLES` again: only bit 1 may differ from before; the Bluetooth link must be unaffected.
4. `spigen` on CE0 (a `spigen` device node, or `kldload spigen` and `devctl`), `spi(8)` or a small `SPIIOC_TRANSFER` program: 1, 4, 5 and 64 bytes with a pattern; each must read back as sent (the 5 and 64 byte cases cross the FIFO depth). All zero reads would mean the data position of the transmit word is wrong, a shifted pattern a wrong STAT or edge.
5. Modes 0 to 3 in loop-back, then, with a scope or a known device, SCLK against the computed rate (tests the clock id), idle level and edges per mode, and which CE pin falls for each chip select.
6. 20 load and unload cycles: `AUX_ENABLES` back to its start value each time, the mini UART untouched; unload with the bit already set before load leaves it set.

## rpipmic

The MxL7704 PMIC of the Pi 4: its temperature code and the two ADC inputs over I2C, read-only (issue #7, step 2). Pi 4 only: the profile field `pmicAddr` is 0x2D there and 0 on the other boards. Compiled against the 15.1 kernel headers (gcc syntax check with `-Wall -Werror`); not run on a board **[U]**.

Sources: MaxLinear MxL7704 datasheet Rev 1B, p. 26 **[R]**: 7-bit I2C address 0x2D; register 0x1B temperature, 0x1C AN0, 0x1D AN1; 8-bit ADC; temperature code DEC = (T - 25) * 1.06 + 95, T in degrees Celsius. The FreeBSD tree **[R]** (`dev/iicbus/iiconf.h`, `iicbus.c` and `ofw_iicbus.c` for identify and the address ivar, `sensor/lm75.c` for the pointer-write plus read transaction). No Linux source is used.

- Read only **[R]** (by the code): the one transaction is a one-byte write of the register number with `IIC_M_NOSTOP`, then a one-byte read. `rpipmicRegIndex()` accepts 0x1B, 0x1C and 0x1D only and `rpipmicRead()` refuses any other number with `EINVAL` before a message is built, so those three numbers are the only bytes ever sent. There is no write interface, no sysctl that sets anything and no ioctl. The device's own behaviour on that pointer write is **[U]**: that selecting a register changes nothing else follows from the datasheet's register model; it is not measured.
- Attachment: an identify method on `iicbus` adds one child per bus, at the profile's address or `hw.rpipmic.addr`, only when `hw.rpipmic.enable=1` (loader tunable, default 0: the bus may be shared with the firmware) and the board's profile has an address. `hw.rpipmic.bus` limits it to one `iicbus` unit (default -1: every bus). Attach reads register 0x1B once; if the transfer fails the module prints one line and does not attach (`ENXIO`).
- Bus **[U]**: not known. Every ARM I2C controller in the Pi 4 device tree is disabled **[R]**, so an `iicbus` exists only after the owner enables one in `config.txt`, which has not been decided and which the module never does. Check: `ofwdump -ap` for the I2C nodes and their status; which of `i2c0`, `i2c1` (header pins), `i2c3` to `i2c6`, or a bit-banged bus the PMIC is wired to, from the board schematic or by measuring; the firmware's own use of the bus **[U]**.
- Conversion **[R]** (host-tested): milli-degrees = 25000 + (code - 95) * 100000 / 106, rounded half away from zero; readings outside -40 to 150 degrees Celsius (codes below 27 and above 227, including 0x00 and 0xFF of a stuck bus) fail with `EIO`. That the datasheet formula holds on this part, and the resolution (about 0.94 degrees per code), are **[U]**; check: against `vcgencmd measure_temp pmic` through `tools/vcprop gencmd` where the firmware answers.
- Rate limit: one register is read from the device at most once a second; a read within the second returns the earlier code. `sx` lock around transfers and slots.
- AN0 and AN1 are shown as raw codes only; what they measure and the scale are **[U]**.
- Unload: sysctls removed first (`sysctl_ctx_free` waits for readers), then the lock destroyed; safe after a failed attach.

| Sysctl | Meaning |
| --- | --- |
| `dev.rpipmic.0.temperature` | PMIC temperature, decikelvin (`IK`); `EIO` for an implausible code |
| `dev.rpipmic.0.tempRaw` | register 0x1B, raw 8-bit code |
| `dev.rpipmic.0.an0`, `an1` | registers 0x1C and 0x1D, raw 8-bit codes |
| `hw.rpipmic.enable` | loader tunable, 1 to look for the PMIC (default 0) |
| `hw.rpipmic.addr` | loader tunable, 7-bit address 0x08 to 0x77 (0: the profile's 0x2D) |
| `hw.rpipmic.bus` | loader tunable, `iicbus` unit to look on (-1: every one) |

Files: `rpipmic_conv.[ch]` (kernel-independent: register allow-list, address and bus choice, conversion, cache rule; host tests in `tests/test_pmic.c`, 100% of lines and branches), `rpipmic.c` (identify, probe, attach, tunables), `rpipmic_hw.c` (the only code that talks to the device), `rpipmic_sysctl.c`.

On-board check **[U]**, only after the owner has enabled an I2C controller in `config.txt` and says which bus: with `hw.rpipmic.enable=1` and `hw.rpipmic.bus=<unit>`, `kldload ./driver/rpipmic/rpipmic.ko`; expect one attach line with the temperature code, or one `no answer` line and no device. Then `sysctl dev.rpipmic.0` three times a few seconds apart: `temperature` near the SoC temperature plus a few degrees, `an0` and `an1` stable. 20 load and unload cycles with the firmware's own readings (`vcprop gencmd measure_temp pmic`) unchanged. Which bus, and whether the firmware tolerates a second master, are the open points.

Measured on the Pi 3 B **[M]**, which has no PMIC address in its profile and has `iicbus0` from `dtparam=i2c_arm=on`: the module builds on the board with `-Werror`, and no symbol is missing from the kernel. Without `hw.rpipmic.enable` it adds no child and passes 20 of 20 load cycles. With `hw.rpipmic.enable=1` it also adds no child, because the profile has no address, so nothing is sent on the bus. Wi-Fi stayed associated.

On the Pi 4 **[M]**, stock configuration: the module builds on the board. With `hw.rpipmic.enable` unset it loads and attaches nothing, and there is no `iicbus` at all. 20 of 20 load cycles.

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
| `clk-pin.sh [-n] -j PIN` | Pi 4, Zero 2 W, Pi 3 B | `rpiclk` GP0 on GPIO4 (#2), measured by the board over a jumper wire from GPIO4 to the free input PIN (no counter or scope), with `RPISOC_OWNER_PRESENT=1` and the operator at the board. First, read only: PIN must read function `input` in `dev.gpio.0.pin.PIN.function` and pass `gpiocount -c` (input, edge capable, no interrupt attached), else exit 3 with nothing changed; `-j 4` is refused. Then sets the tunable with `kenv`, loads, refuses (exit 3) when GP0 is enabled at start, sets GPIO4 to alt0 through `dev.gpio.0.pin.4.function` (when the write is refused: exit 3, set the pin with the overlay or pinctrl; `gpioctl(8)` sets pin flags and has no alternate function), runs `source=osc mash=0` at 5000 Hz (15000 Hz when the driver refuses it: the divider is 12 bits, so the Pi 4's 54 MHz oscillator cannot go below 13.2 kHz; `RPISOC_CLK_RATE` forces one rate), prints the computed rate, counts rising edges for `RPISOC_JUMPER_SECONDS` (default 3) and prints the relative error against the computed rate (`RPISOC_CLK_TOL`, default 0.1 % **[U]**), then MASH 1 at `RPISOC_CLK_FRAC_RATE` (default 1.2345 times the first rate, a fractional divider), disables, puts the pin and the tunable back, and checks after an unload and load that GP0 is as found. One `STEP` line per step |
| `auxspi-loop.sh [-n]` | Pi 4, Zero 2 W, Pi 3 B | `rpiauxspi` SPI1 in loop-back (GPIO20 wired to GPIO19, GPIO18 to 21 on alt4, else exit 3): `spigen` node (`RPISOC_SPIGEN` or the first `/dev/spigen*`), 1, 4, 5 and 64 bytes in modes 0 to 3 through `spi(8)` (16 `STEP echo-mM-nN` lines), `RPISOC_CYCLES` (20) unload and load cycles with the mini UART and Bluetooth state (`devinfo` lines and `cuau*`/`ttyu*` nodes, read only) equal after each, one more echo, unload. The `spi(8)` output format is read from "Input" lines **[U]** |
| `pwm-check.sh [-n] -j PIN` | Pi 4, Zero 2 W, Pi 3 B | the stock `bcm283x_clkman` and `bcm283x_pwm` (#11), with `RPISOC_OWNER_PRESENT=1` and a jumper wire from the PWM pin (GPIO12 or GPIO18, set by the overlay; the script sets no pin) to the free input PIN: stops (exit 3) when `ofwdump -P status` of the pwm node (`RPISOC_PWM_NODE`, default `/soc/pwm@7e20c000` **[U]**) says disabled, `dev.pwm.0` does not attach, or PIN fails the same read-only check as in `clk-pin.sh`; otherwise three settings through `dev.pwm.0.{freq,period,ratio,mode}` (1 kHz 25 %, 1 kHz 50 %, 1.25 kHz 75 %), each measured with `gpiocount -e both` for `RPISOC_JUMPER_SECONDS`: frequency against `pwm_freq` (`RPISOC_PWM_TOL` 1 % **[U]**) and mean duty against `ratio/period` (`RPISOC_PWM_DUTY_TOL` 2 points **[U]**; the smallest and largest duty are only printed, interrupt latency moves single edges), mode back to 0, unload. `kldunload` of the PWM module writes `CTL=0` **[R]** (`bcm_pwm_detach`) and may stop jack audio **[U]** |
| `rtc-check.sh [-n] [-b] [-w FILE] [-c FILE]` | Pi 5 | the RTC through the stock `efirtc` and the power button (#8), loads nothing: read only by default (`efirtc` lines of dmesg, time-of-day warnings, rtc and button devices of `devinfo`, `machdep.disable_rtc_set`, `date` not before `kern.boottime`). FreeBSD has no base tool that reads the RTC on demand: the kernel reads it at boot (source of `kern.boottime`) and writes it from `resettodr` when the system time is set and at shutdown, never when `machdep.disable_rtc_set=1` **[R]**. `-w FILE` (`RPISOC_OWNER_PRESENT=1`) saves the time and sets the clock to the same second so the kernel writes the RTC, exit 3 when `disable_rtc_set` is not 0, then prints the power-off procedure; after the owner's power-off, `RPISOC_OFF_MIN=<minutes> rtc-check.sh -c FILE`, before ntpd or `date` touch the clock, compares `kern.boottime` with saved time plus off time (`RPISOC_RTC_TOL`, 120 s **[U]**). `-b` (`RPISOC_OWNER_PRESENT=1`): the operator presses the button while dmesg is watched (`RPISOC_BUTTON_SECS`, 10); refuses (exit 2) unless `hw.acpi.power_button_state` is NONE or `RPISOC_BUTTON_OK=1`, because the default S5 shuts the board down **[R]**. Whether the Pi 5 UEFI implements GetTime and SetTime, whether the RTC survives power-off, the trickle charger default and whether a press reaches dmesg are **[U]** |
| `nvme-check.sh [-n] [-w DEVICE -y]` | Pi 5 | an NVMe drive on a PCIe HAT (#9), loads nothing: read only by default (`pcib` and `nvme` lines of dmesg, NVMe class 0x010802 in `pciconf -l`, `nvmecontrol devlist`, link width and speed from `pciconf -lvc`, whose line format is **[U]** until seen). `-w nvdN\|ndaN\|nvmeNnsM -y` (`RPISOC_OWNER_PRESENT=1`) reads `RPISOC_NVME_MB` (1024) MB with `dd bs=1m` and reports MB/s (`RPISOC_NVME_MIN_MBS`, default 0 = report only). It never writes to a drive: a write test would need a scratch drive and its own explicit flag, which is not implemented |

On the Pi 4 `pwm-check.sh` in its default mode (no owner-present flag) found the pwm node `disabled` in the device tree, stopped with exit 3 and `outcome=stopped`, loaded nothing and changed nothing **[M]**; `dev.pwm` does not exist there. Settings A to C need the node enabled by an overlay and a jumper wire from the PWM pin to a free input pin **[U]**.

The bench scripts (`clk-pin.sh`, `auxspi-loop.sh`, `pwm-check.sh`, `rtc-check.sh`, `nvme-check.sh`) are written for the owner at the board and have not run on one **[U]**. Each takes `-n` (print the commands and change nothing, no root needed), is run after the caller took the board lock (`board-lock acquire`; the script does not), prints one `STEP <name> PASS|FAIL` line per step and the usual `RESULT` line, and exits 0 (all passed), 1 (a step failed), 2 (usage, root or `RPISOC_OWNER_PRESENT` missing) or 3 (refused with nothing changed; `nvme-check.sh` has no exit 3). The helpers are in `tools/lib-operator.sh` (step lines, error maths) and `tools/lib-jumper.sh` (the jumper-wire measurement of `clk-pin.sh` and `pwm-check.sh`).

**`gpiocount`** (`make gpiocount`, `tools/gpiocount.c`; the maths in `gpiocount_calc.c`, host tests `tests/test_gpiocount.c` at 100 %): `gpiocount [-cF] [-f /dev/gpioc0] [-t seconds] [-e rising|both] pin`. It opens the gpioc device, reads the pin's flags (`GPIOGETCONFIG`), selects detail event reporting with a 16384-event fifo (`GPIOCONFIGEVENTS`, which must precede the first interrupt configuration on the descriptor **[R]**: `gpioc.c`), sets the pin to input with the edge interrupt (`GPIOSETCONFIG`), collects for `-t` seconds (default 2) with `poll(2)` and `read(2)`, then writes the original flags back, which detaches the interrupt, and checks them by reading them again (also on SIGINT, SIGTERM and SIGHUP). The event time is `sbinuptime()`, taken first in the interrupt handler **[R]**. One line is printed, `key=value`: `pin edge status events rising falling spanS freqHz dropped`, and with `-e both` also `highMeanUs highMinUs highMaxUs lowMeanUs lowMinUs lowMaxUs dutyMeanPct dutyMinPct dutyMaxPct`. The frequency is the rising edge count minus one over the first-to-last rising timestamp, not over the wall time of the run; the duty is high time over the rising-to-rising period of every full cycle. Exit 0 a valid measurement, 1 an error or a failed one (status `noEdges`, `oneEdge`, `noTime`, `unordered` or `overrun`), 2 usage, 3 the pin was refused and nothing changed. It writes nothing but the one pin it measures. A pin that is not an input is refused unless `-F` (an output is then switched to input for the run and its flags are written back); a pin with neither flag (an alternate function, which `gpioc(4)` cannot put back) and a pin whose interrupt is held by another descriptor are always refused. `-c` only checks the pin and changes nothing; the bench scripts use it before anything drives the output. Loss: the detail fifo of `gpioc` overwrites its oldest event when full and counts nothing **[R]**, so a read that returns a full fifo is reported as `overrun`, and with `-e both` so are two equal pin states in a row (a lost edge). Edges lost in `-e rising` mode below the fifo size are not seen directly, so a caller compares the frequency with what it expects (the scripts do). Practical limit **[U]**: every edge is an interrupt, a wakeup and a record, so it is not a counter for MHz signals; test at 1 to 15 kHz, and raise the rate only after a run shows no `overrun` and the frequency still matches. Both the kernel timestamps and the driver under test run from the board's crystal **[U]**, so the check covers the divider arithmetic and the pin path, not the crystal's accuracy. The pin is a GPIO number of the `gpioc` device; which pin is free differs per board, read it from `gpioctl -l`; on the Pi 4 GPIO 17, 22 to 25 and 27 read `input` with nothing on them **[M]**. The pin-decision code and `main()` are compiled, not run, on the host (they need `<sys/gpio.h>`; syntax-checked against the 15.1 header), so the host does not build it. On the Pi 4 **[M]**: `make gpiocount` builds with `-Wall -Wextra -Werror`; `gpiocount -c 27` accepts GPIO 27 (an input, no interrupt); a 1 s `-e both` run on GPIO 27 with no wire reports `oneEdge` (a floating input, exit 1) and the pin reads `input` with the same flags after; `gpiocount -c 14` (the UART pin, alternate function) is refused with exit 3. A run with a jumper and a signal is **[U]**.

Each script has host tests with stub commands. On boards: phases 0 to 3 ran on the Pi 5, phase 4 and phase 5 on the Zero 2 W and the Pi 4 **[M]**. Phase 4 and phase 5 also ran on the Pi 4 **[M]**. `phase4-temp-vs-fw.sh` takes its default tolerance from `hw.rpitemp.board`: 3.0 °C on the Pi 4, 1.5 °C elsewhere; `RPISOC_TOLERANCE` overrides it and `RESULT` prints `tolerance=`.

### What the build has shown

- All five modules build with the kernel's `-Werror` flags on 15.1-RELEASE-p7 arm64 GENERIC, with only the system's `/usr/src/sys`, on the Pi 4, the Zero 2 W and the Pi 5 **[M]**. The SHA-256 of all five `.ko` is identical on the three boards for one commit **[M]**, and builds that differ only in comments give the same bytes **[M]**.
- `make install` on all three boards: 5 `.ko`, `linker.hints` and 5 pages **[M]**. On the Zero 2 W and the Pi 4 `rpitemp` and `rpipower` load from `/boot/modules` and unload cleanly. On the Pi 5 each of the five loads and unloads once by name, 5 of 5; `rpipower` loads and attaches nothing there, by design. With `rpigio` added, `make install` on the Pi 5 gives 6 `.ko` and 6 pages, and each of the six loads and unloads once by name, 6 of 6: `rpitemp` 49.1 °C from the profile's coefficients, `rpifreq` on its own mailbox client by default (`hw.rpifreq.mailbox=1`, 1 level at 2400 MHz with `force_turbo`), `rpiwdog` idle (`ticks_left` 0), `rpirng` registers its source, `rpigio` `attached`; Wi-Fi stays associated and `rp1fan` keeps its sensor (`sensor_ok` 1, speed 0 below its 50 °C trip) **[M]**.
- `nm -u` of each `.ko` lists only kernel symbols **[M]**. `rpifreq` and `rpipower` import `bcm2835_firmware_property`, which GENERIC exports **[M]**.
- The common files (`rpisoc_board.c`, `rpisoc_detect.c`) are compiled into each module, but their symbols stay local to it: the only global symbols two modules share are the linker set bounds (`__start_set_*`, `__stop_set_*`) that every module has **[M]**. Loading several `rpi*` modules together therefore has no symbol clash to fear; the kernel linker accepts `rpifreq` and `rpitemp` side by side on the Pi 5 **[M]**.
- Every module that compiles `rpisoc_detect.c` lists `ofw_bus_if.h` in its `SRCS`, because that file includes `dev/ofw/ofw_bus_subr.h`.
