# Modules

Marks as in [background.md](background.md): **[M]** measured on a board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it. What has run on which board is in the section of each module.

## Layout

| Path | What it is |
| --- | --- |
| `driver/common/rpisoc_board.[ch]` | board profiles: how a board is recognised, where its blocks are, the temperature conversion; kernel-independent, host-tested |
| `driver/common/rpisoc_detect.[ch]` | kernel side: finds the running board (SMBIOS product first, then the device tree root) and maps a block by physical address |
| `driver/rpitemp/` | SoC temperature sensor, all three boards |
| `driver/rpifreq/` | CPU frequency, Pi 5 |
| `driver/rpiwdog/` | watchdog, Pi 5 |
| `driver/rpirng/` | hardware RNG as a random(4) source, every board |
| `driver/rpipower/` | power domains, Pi 4 and Zero 2 W |
| `driver/rpigio/` | GIO bank 0 as gpio(4): WL_ON and BT_ON, Pi 5 |
| `driver/rpiclk/` | general-purpose clocks GPCLK0-2, Pi 4, Zero 2 W and Pi 3 B |
| `driver/rpibscs/` | BSC/SPI slave as an I2C peripheral, `/dev/rpibscs0`, Pi 3 B, Zero 2 W, Pi 4 |
| `driver/rpiauxspi/` | auxiliary SPI1 and SPI2 as spibus(4), Pi 4, Zero 2 W and Pi 3 B |
| `driver/rpipmic/` | MxL7704 PMIC temperature and ADC codes over iicbus(4), read-only, Pi 4 |
| `man/` | a section 4 manual page per module |
| `tools/` | on-board test scripts, one per phase of the [plan](plan.md); `vcprop`, a read-only firmware property probe; `gpiocount` (frequency and duty of a pin through gpioc(4), by sampling the pin itself or by counting edges on an input), `wdograte` (countdown rate from a `"ticks ns"` sysctl), `efitime` (the Pi 5's RTC through `/dev/efi`), `pciedump` (the Pi 5's PCIe controllers) and the test-only modules `wdogpeek/`, `softwire/` and `pciepeek/`, not shipped |
| `tests/` | host tests of every kernel-independent file and of the `tools/` scripts |

Each module compiles the two common files into itself. Kernel-independent code sits in its own files (`*_conv`, `*_hw`, `*_prop`, `*_levels`, `*_mbox_hw`, `*_dom`, `*_calc`) that build on any host; the kernel files only glue them to newbus, sysctl, cpufreq(4), watchdog(9), random(4) and the firmware driver.

## Board profiles

| Board | Recognised by | Blocks reached | Temperature register | Coefficients (slope, offset) |
| --- | --- | --- | --- | --- |
| Pi 5 | SMBIOS product `Raspberry Pi 5 Model B` | by physical address | `0x107d542000` + `0x200`, valid bit 16 **[M]** | −550, 450000 **[M]** |
| Pi 4 | device tree root `raspberrypi,4-model-b` | through the device tree | AVS monitor + `0x200` **[M]**, bits 16 and 10 both set in every sample; which is the valid flag is open **[U]** | −487, 410040 **[M]** |
| Zero 2 W | device tree root `raspberrypi,model-zero-2-w` | through the device tree | thermal block + `0x04` **[M]**, valid bit 10 **[M]** | −538, 412000 **[M]** |
| Pi 3 B | device tree root `raspberrypi,3-model-b` | through the device tree | thermal block + `0x04`, valid bit 10 in 1000 of 1000 samples, bit 16 never **[M]** | −538, 412000 from the device tree **[M]** |
| Pi 2 B v1.1 (armv7) | device tree root `raspberrypi,2-model-b` | through the device tree | thermal block + `0x04`, valid bit 10 in 1000 of 1000 samples, bit 16 never **[M]** | −538, 407000 from the device tree **[M]** |

Temperature in milli-degrees: `offset + slope × (raw & 0x3ff)`. Where the numbers come from:

- Pi 5: the fan module reads this register on this board and converts it with these coefficients **[M]** (its `driver/rp1fan_reg.h` **[R]**).
- Pi 4: the board's own device tree has `/thermal-zones/cpu-thermal` `coefficients` = `fffffe19 000641b8`, that is −487, 410040, and a `brcm,bcm2711-thermal` node under `avs-monitor@7d5d2000` **[M]** (`ofwdump`).
- Zero 2 W: the board's device tree has `/thermal-zones/cpu-thermal` `coefficients` = `fffffde6 00064960`, that is −538, 412000, and `thermal@7e212000` with `compatible` `brcm,bcm2837-thermal` and `reg` of 8 bytes **[M]** (`ofwdump`). `rpitemp` attached to that node on `simplebus` after `kldload` (the bus probed the new driver again). Reading the node's register at `+0x04` gave raw values 1672 to 1717, all with bit 10 set; with the coefficients above they differ from the firmware's `dev.cpu.0.temperature` by −1.5 to +1.3 °C over 1380 samples (mean +0.1 °C) and both rise together under load (correlation 0.996 over 280 samples, 41 to 63 °C) **[M]**. No FreeBSD source or vendor document in reach names the register layout, so the offset and valid bit rest on this match **[M]**, not on a document.
- Pi 4 sensor, measured **[M]**: `rpitemp` attaches on `simple_mfd` after `kldload` and reads the AVS monitor register `0x200` through its syscon; coefficients −487, 410040 come from the device tree. Raw 0x106e2 to 0x106e9, codes 723 to 747, bits 16 and 10 set in all 2123 samples. Against the firmware's `dev.cpu.0.temperature`: −1.9 to +2.0 °C, mean +0.03 to +0.07 °C over 1000 samples, 20 of 20 load and unload cycles; under load correlation 0.983 over 1123 samples at 46 to 58 °C. Two back-to-back firmware reads differ by up to 2.5 °C and two `rpitemp` reads by up to 2.4 °C, so the spread is the sensor's own. The profile accepts either bit; the same-board read-to-read spread on the Pi 5 is 3.85 °C over 7 codes.
- [U] Which of bits 16 and 10 is the valid flag on the Pi 4. Both were set in 900 further samples, at idle and under load, and in the first read after each of 15 loads **[M]**, never one alone, so the profile keeps both in `validMask`. Check: a sample taken before the firmware starts the sensor. A module loaded after boot cannot reach it; only an early load from `loader.conf` and a reboot could, and the project does not change `loader.conf`, so this stays open. It does not change the readings: the profile accepts either bit, so a reading with only one of them set still counts as valid, and an all-clear register is still refused.
- `rpitemp` reads the coefficients from the board's device tree itself, so the profile values are only a fallback.
- Pi 3 B **[M]**: `rpitemp` attaches with the device tree's coefficients; against the firmware's `dev.cpu.0.temperature` −1.6 to +1.7 °C, mean +0.06 °C over 1000 samples, 20 of 20 load and unload cycles, hence a default tolerance of 2.0 °C in `phase4-temp-vs-fw.sh`. `rpipower` attaches with 9 domains (`sdcard` and `usb` on), 20 of 20 cycles unchanged; the firmware refuses a switch of `i2c0` (`EIO`). `vcprop`: ids 0 to 10 known (0 and 3 on), 11 to 20 absent, firmware revision `0x6414467a`, the Zero 2 W's; `vcprop unknown` exits 3. `rpiwdog` refuses with ENXIO, the tree's `bcmwd` being attached; `rpifreq` loads without attaching, the tree's `bcm2835_cpufreq` covers the board. Raw `SET_POWER_STATE` with read-back switched `id9` on (request 3) and off (request 0), 4 of 4 cycles with `powerd` stopped, the mailbox and the network answering after each, so the profile offers it (`0x3ff`, 10 domains); through the module `phase5-power.sh --toggle` (default `id9`) ends `outcome=switched`, 16 of 16, 3 of 3 runs, and the read-only run 7 of 7. `id10` exists but its switch-off was not tried, since it stalls the Pi 4 mailbox, so it stays out.
- Pi 2 B v1.1 **[M]** (BCM2836, Cortex-A7, FreeBSD 15.2-RELEASE armv7 GENERIC): the device tree has `coefficients` `fffffde6 000635d8` (−538, 407000), `thermal@7e212000` as `brcm,bcm2836-thermal` and `clk-osc` at 19.2 MHz. `make modules` builds the six modules that are not Pi 5 only, with `-Werror`, on the board. `rpitemp` against `dev.cpu.0.temperature`: −1.0 to +1.2 °C, mean +0.07 °C over 1000 samples, `phase4-temp-vs-fw.sh` 10 of 10. `rpipower`: 9 domains, `usb` on, `throttled.raw` 0, `phase5-power.sh` 7 of 7; no domain was switched, so ids 9 and 10 are left out of its profile (`0x1ff`). `rpiclk` shows GP1 running from PLLD / 20 (25 MHz) and GP0, GP2 off. `rpibscs` loads disabled, block at `0x3f214000`, `regs` at the reset values. `rpiauxspi` refuses both controllers, the pins not being on alt4. `rpipmic` loads and attaches nothing. 20 of 20 load and unload cycles for each of the six. `vcprop gencmd` answers (`get_throttled`, `measure_temp`). The tree's `bcmwd` arms and disarms with `watchdog -t 8` and `-t 0`.
- The armv7 GENERIC kernel has no hardware RNG driver **[M]** (15.2: no `bcm2835_rng` symbol in the kernel, `rng@7e104000` without a driver): `files.bcm283x` lists `bcm2835_rng.c` as `optional random`, and no configuration has `device random` any more **[R]**. A 15.2 kernel with the condition of `files.arm64` (`!random_loadable`, for `soc_bcm2836` and `soc_brcm_bcm2837`) and `MODULE_DEPEND` on `random_device` instead of `randomdev`, a name nothing provides, boots, attaches `bcmrng0` and reads `/dev/random` **[M]**. Attached is not yet in use: see [the stock RNG driver](#the-stock-rng-driver-feeds-nothing). `rpirng` reads the block on the stock kernel. Not reported to FreeBSD yet.
- Each profile also carries `powerIdMask`, the firmware device ids `rpipower` asks about: `0x7ff` (ids 0 to 10) on the Zero 2 W, `0x3ff` (ids 0 to 9) on the Pi 4, `0x3ff` (ids 0 to 9) on the Pi 3 B, `0x1ff` (ids 0 to 8) on the Pi 2 B, 0 on the Pi 5, where `rpipower` does not attach.
- Each profile carries `gpclk`, the clock sources `rpiclk` knows: oscillator 54 MHz on the Pi 4, 19.2 MHz on the Zero 2 W, the Pi 3 B and the Pi 2 B (device tree `clk-osc`, **[R]**), PLLD 500 MHz on the same three, 0 (not offered) on the Pi 4, and `oscHz` 0 on the Pi 5, where `rpiclk` does not attach (see [rpiclk](#rpiclk)).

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
| `dev.rpifreq.0.throttled.raw`, `.now.<flag>`, `.since_boot.<flag>` | the firmware's `get_throttled`, the same nodes as [`dev.rpipower.0.throttled`](#rpipower) |
| `dev.rpifreq.0.pmic.temperature` | temperature of the power management chip |
| `dev.rpifreq.0.pmic.volts.<rail>`, `.amps.<rail>` | voltage in mV and current in mA of each rail the firmware names |
| `dev.rpifreq.0.board.{model,revision,serial,mac}` | the board's identity, hex digits; `mac` is the wired interface's |
| `dev.rpifreq.0.board.customer_otp` | the eight customer OTP rows, hex; root only |

#### Firmware measurements (issue #6)

The `throttled` and `pmic` nodes come from three fixed read-only firmware commands, `get_throttled`, `measure_temp pmic` and `pmic_read_adc`, sent through the module's own mailbox client. They exist on the route `mailbox` only, and only for a command the firmware answered at attach; for one it did not, the module logs one line and attaches without those nodes. No command text is reachable from userland. Answers are cached for 1 s, errors too.

The `board` strings are the read tags `vcprop` uses on the other boards, sent once at attach (`rpifreq_ident.c`); a tag the firmware does not answer gets no node. `GET_BOARD_MAC` answers 6 bytes and the customer OTP read 40 **[M]** (Pi 2 B firmware).

The code of the measurements is `driver/rpifreq/rpifreq_gencmd.c`; the cache and the `throttled` nodes are `driver/common/rpisoc_fwq.[ch]`, shared with `rpipower`, and the answer parsers `driver/common/rpisoc_fwtext.[ch]`, host-tested in `tests/test_fwtext.c`. On the Pi 5 `gencmd-check.sh` passes 12 of 12 **[M]**: the PMIC temperature, 26 rails (for example `EXT5V` 4899 mV, `3V3_SYS` 3304 mV, `VDD_CORE` 907 mV and 2081 mA), `throttled.raw` 0, 200 reads of every node beside `dev.cpu.0.freq`, 20 load and unload cycles. `board.serial` equals the SMBIOS serial number. The firmware answers no board model there, so `board.model` is missing. The customer OTP rows read zero and only root can read them. A nonzero throttling flag has not been seen **[U]**.

Measured on the Pi 5 **[M]**:

- With no tunable set, the module attaches with route `mailbox` and `hw.rpifreq.mailbox` reads 1, 2 of 2 loads; with `hw.rpifreq.mailbox=0` attach returns `ENXIO` and says the client is off, 1 of 1; with `hw.rpifreq.mailbox=1` it attaches as by default, 1 of 1. Every load unloaded cleanly, and `rp1fan` kept reading the temperature with no invalid reading throughout.
- `force_turbo` in `config.txt` decides the level count; see below.
- The read-back is the firmware's reported value. The real clock follows: the same loop runs 1.60 times faster at 2400 than at 1500 MHz, the ratio of the two rates.
- `rpifreq` and `rpitemp` load side by side, and beside `rp1fan`: under full load for 8 minutes the board rose from 47 to 60 °C, the fan went from 3530 to about 6200 rpm at 59 °C and back after the load, and `rpitemp` stayed within 1.5 °C of `rp1fan`.

### force_turbo on the Pi 5

| `config.txt` | Firmware min / max | Levels (step 100) | Clock found at attach | `powerd` |
| --- | --- | --- | --- | --- |
| `force_turbo=1` | 2400 / 2400 MHz **[M]** | 1: 2400 MHz **[M]** | 2400 MHz **[M]** | nothing to choose |
| no `force_turbo` | 1500 / 2400 MHz **[M]** | 10: 1500 to 2400 MHz **[M]** | 1500 MHz, system idle **[M]** | 1500 to 2400 MHz under load **[M]** |

- The vendor's `config.txt` documentation (overclocking section) gives the Pi 5 defaults `arm_freq` 2400 and `arm_freq_min` 1500, and says `force_turbo=1` "forces maximum frequencies even when the Arm cores are not busy" **[R]**. The measured min and max match those defaults.
- Without the module nothing in FreeBSD asks for a rate: there is no `dev.cpu.0.freq` and `powerd` has no driver **[M]**. The clock found at attach is the firmware's own choice: 2400 MHz with `force_turbo=1`, 1500 MHz idle without it **[M]**. Without `force_turbo` the firmware does not raise the clock under load by itself **[M]**: with three cores busy `rpifreq`, loaded during the load, finds 1500 MHz, and a fixed loop takes 2.77 s without the module, idle or loaded, the same as at 1500 MHz, against 1.73 s at 2400 MHz. So a Pi 5 without `force_turbo=1` needs `rpifreq` and `powerd` to run faster than 1500 MHz.
- With `force_turbo=1`, setting the one level reads back 2400 MHz **[M]**.

## rpiwdog

Drives the Pi 5 power-management watchdog through watchdog(9), so `watchdogd(8)` works.

- Registers as in the tree's `bcm2835_wdog.c` **[R]**: `RSTC`, `RSTS` and `WDOG` at `0x1c`, `0x20`, `0x24` of the power-management block, password `0x5a` in bits 31:24, timer 20 bits at 62 500 ticks/s (measured, see below). On the Pi 5 the BCM2835 offsets work **[M]**: `watchdogd -t 8` arms the timer at 8589 ms and it is disarmed when `watchdogd` stops, 11 of 11; stopping `watchdogd` while armed resets the board, 2 of 2, and it was back in about 1.5 minutes both times. `RSTC` reads idle at load **[M]**. The node's only compatible is `brcm,bcm2712-pm` **[M]**, and no vendor document for the BCM2712 PM block is in reach **[U]**. The countdown on the Pi 5 **[M]**: with `watchdogd -t 8` armed, `hw.rpiwdog.ticks_left` read every 0.25 s falls steadily. After `watchdogd` stops, the register stays frozen at its last value **[M]** (equal 3 s apart). On the Pi 4 the countdown was read from the kernel side through `tools/wdogpeek` (below) **[M]**; `/dev/mem` is not a route: a read-only mapping of the PM block from user space returned one constant word for every offset, and a read of another unchecked SoC address through it took the Pi 4 down until it rebooted **[M]**.
- Timeouts from 1 ms to 8.59 s, the longest watchdog(9) interval (2^33 ns) that fits the 16.77 s of the timer. `WD_TO_16SEC` and longer are refused, so run `watchdogd -t 8` or shorter. The same limit applies to `bcmwd` on the Pi 4.
- `PM_RSTS` (the firmware's boot-partition bits) is never written.
- Unload is refused with `EBUSY` while this module's own arm is active. Disarming it without notice would leave `watchdogd` believing the machine is protected. Load never arms, and unload does not touch a timer that something else started before the module was loaded.

| Sysctl | Meaning |
| --- | --- |
| `hw.rpiwdog.timeout_ms` | armed timeout, 0 when off |
| `hw.rpiwdog.armed_count` | number of times it has been armed |
| `hw.rpiwdog.ticks_left` | the timer register (20 bits, 62 500 ticks per second), read live under the module mutex; 0 when the registers are not mapped. Falls while armed; when disarmed it is whatever the hardware holds and says nothing about protection |
| `hw.rpiwdog.sample` | `"ticks ns"`: the timer register and the kernel uptime in nanoseconds, read back to back inside one critical section, so a series of samples gives the countdown rate without shell overhead; `"0 0"` when the registers are not mapped |

**Measuring the countdown rate** (patch 0003 check 2). Result on the Pi 4 **[M]**: 62 500.5 to 62 500.6 ticks/s in 3 of 3 armed runs, residual 0.2 to 0.3 ticks over 16 samples, ratio 0.9537 to the 65 536 that `bcmwd` assumes (`sec << 16`). One tick is 16 µs, so a `bcmwd` timeout is about 4.9 % longer than requested: 8 s writes 524 288 ticks, which run out after about 8.39 s. The Pi 5 gives the same **[M]**: 62 498.3 to 62 498.6 ticks/s in 3 of 3 armed runs, residual 0.3 ticks or less. `rpiwdog` converts with 62 500: with `watchdog -t 8` armed `wdograte` gives a ratio of 0.99998 to it, 3 of 3 runs. No vendor document gives the tick **[U]**. `tools/wdograte` takes N samples of a `"ticks ns"` sysctl, fits ticks against the kernel's timestamps by least squares and prints ticks/s, the expected 62 500, the ratio and the RMS residual. It flags a frozen counter (every sample equal: timer not running) and a rising one (wrap or re-arm during the run) and exits 3 for both. Build with `make wdograte`.

- Pi 5, `rpiwdog` loaded: `wdograte -n 20 -i 250 hw.rpiwdog.sample`. With `watchdogd` running the daemon pats the timer every few seconds, so the counter jumps up and the tool reports `rising`; use the one-shot run below for a clean fit.
- Pi 4 and Pi 3 B, where `bcmwd` holds the block and `rpiwdog` refuses: `tools/wdogpeek` (`make wdogpeek`, then `kldload ./tools/wdogpeek/wdogpeek.ko`) is a test-only module outside `MODULES`, `make install` and `make modules`. It finds the attached `bcmwd` device with `devclass_find("bcmwd")`, refuses to attach unless the driver name is `bcmwd` and its softc size equals the copy of `struct bcmwd_softc` in `tools/wdogpeek/bcmwd_softc.h` (from `bcm2835_wdog.c` **[R]**), and reads the timer with `bus_space_read_4` on `bcmwd`'s own handle at `regs_offset + 0x08`. It never writes a register. It exposes `hw.wdogpeek.sample` in the same format: `wdograte hw.wdogpeek.sample`. On the Pi 3 B **[M]**: `rpiwdog`, `wdogpeek` and `wdograte` build on the board with `-Werror`. With no `watchdogd` running, `wdogpeek` attaches beside `bcmwd` and the timer reads 0 in 8 samples 0.25 s apart, so `wdograte` reports `frozen` and exits 3. It loaded and unloaded 20 of 20 times, and Wi-Fi stayed associated. The armed run, which gives the rate, was not done there, because that board must not be reset **[U]**. On the Pi 4 **[M]**: the same build and the same frozen read (no `watchdogd` running, `bcmwd0` attached), 20 of 20 load cycles. Armed runs on the Pi 4 **[M]**: `watchdog -t 8` exits 0 and leaves the timer armed (the first sample reads 524 122 to 524 125), `wdograte -n 16 -i 250 hw.wdogpeek.sample` reports `counting down`, `watchdog -t 0` disarms it and the next 8 samples read `frozen` at the last value, 3 of 3, no reset, Wi-Fi stayed associated. The run was started with `daemon(8)` on the board so the disarm does not depend on the ssh session.
- One-shot armed run: arm once with the one-shot `watchdog(8)` (`watchdog -t 8`; the longest one the driver takes), start `wdograte -n 16 -i 250` at once (4 s, well inside the timeout), then disarm with `watchdog -t 0`. `watchdog -t 8` leaves the timer armed after it exits and `watchdog -t 0` disarms it, on the Pi 4 with `bcmwd` **[M]**; on the Pi 5 with `rpiwdog` the same, `hw.rpiwdog.timeout_ms` reads 8589 while armed and 0 after **[M]**. If the disarm is missed the board resets when the timer expires; do not do this on a board that must not reboot.
- Frozen-value read (safe anywhere): with the watchdog disarmed the register holds its last value, so `wdograte` reports `frozen`. That checks the sample path and the module, not the rate, and cannot cause a reset.

## rpirng

Makes random(4) use the hardware generator. At load it picks one of two modes, shown in `hw.rpirng.mode`:

- `bcmrng` (Pi 4, Pi 3 B, Zero 2 W): the kernel's own driver is attached and reads the block, but [never registers its source](#the-stock-rng-driver-feeds-nothing). The module registers the source in its place (`RANDOM_PURE_BROADCOM`, no `rs_read`) and touches no register. If the kernel's driver lists a source itself, as with [patch 0005](../patches/README.md#0005-bcm2835_rng-registers-its-source), the load fails with `EEXIST` and nothing changes. The mode is decided once, so load the module after the boot (`kld_list` in `rc.conf`): from `loader.conf` it runs before `bcmrng` attaches and refuses with `ENXIO`.
- `own` (Pi 5, Pi 2 B v1.1): the kernel has no driver for the block there. The module maps it at the profile's `rngBase` and reads the registers itself. random(4) polls it, so there is no callout.

Mode `own`:

- Registers and start sequence as in the tree's `bcm2835_rng.c` **[R]**. Pi 5, RNG200 (`brcm,bcm2711-rng200` in the firmware's device tree **[M]**): control `0x00`, data `0x20`, word count `0x24`. Pi 2 B, `rng@7e104000`: control `0x00`, status `0x04` (word count in bits 31:24; takes the warm-up count `0x40000` at start), data `0x08`, interrupt mask `0x10`.
- Start masks the interrupt and writes the warm-up count where the block has them, then sets the enable bit. Unload writes back the control and mask values found at load. The counters start from zero at each load.
- Each read takes only what the FIFO holds at that moment and never waits. After a run of empty reads the block is stopped and started again and the restart is counted: 10 reads on the Pi 5, 400 on the Pi 2 B, whose block stays empty for about 33 reads (2 s) while it warms up **[M]**. `bcmrng` gives up after a second stall round; this module does not.

| Sysctl | Meaning |
| --- | --- |
| `hw.rpirng.mode` | `own` or `bcmrng` |
| `hw.rpirng.bytes` | bytes delivered, mode `own` only |
| `hw.rpirng.resets` | stops and restarts after a stall, mode `own` only |
| `hw.rpirng.empty` | reads that found the FIFO empty, mode `own` only |

With the module loaded `kern.random.random_sources` names the source and `kern.random.harvest.mask` goes from 4575 to 528863 (the Broadcom bit); unloading puts both back. Measured **[M]**:

- Pi 5: `phase3-rng.sh` 11 of 11, no restarts and no empty reads, 20 of 20 load and unload cycles.
- Pi 2 B: 11 of 11, about 160 bytes a second, no restarts, 20 of 20 load and unload cycles.
- Zero 2 W, mode `bcmrng`: 9 of 9, 20 of 20 load and unload cycles.
- Pi 4, mode `bcmrng`: 9 of 9, 20 of 20 load and unload cycles. With the module random(4) takes 3 harvests (24 bytes) from the generator in 10 s, without it none (`dtrace` on `random_harvest_queue_`).
- Pi 3 B, mode `bcmrng`: 9 of 9, 20 of 20 load and unload cycles; 80 bytes in 20 s with the module, none without it.
### The stock RNG driver feeds nothing

On the boards that start from a device tree the tree's `bcm2835_rng` attaches as `bcmrng0` and reads the hardware from a callout, but random(4) gets none of it. `random_harvest_queue()` drops the data of a source whose bit is not set in the harvest mask, for a hardware source only `random_source_register()` sets that bit, and the driver never calls it **[R]** (`sys/random.h`, `random_harvestq.c`, `bcm2835_rng.c`; the same in FreeBSD main). On the Pi 4 and the Zero 2 W `kern.random.random_sources` is empty with `bcmrng0` attached, and `kern.random.harvest.mask` is 4575, without the Broadcom bit **[M]**. `/dev/random` works, fed by interrupts and the other software sources. [Patch 0005](../patches/README.md#0005-bcm2835_rng-registers-its-source) registers the source. On a stock kernel [`rpirng`](#rpirng) does it.

Measured on the Pi 2 B **[M]**, whose kernel has no such driver, with the driver built as a module: unpatched, 2 harvests in 10 s and nothing passed to random(4); with the patch the source is listed, the mask has the Broadcom bit, 2 harvests pass 32 bytes, and unloading removes the source again, 20 of 20 cycles.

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

`rpipower_throttled.c` sends the fixed firmware command `get_throttled` (tag `0x00030080`, the value buffer of `tools/vcprop gencmd`) through `bcm2835_firmware_property()` and shows the answer as the `throttled` nodes above. It was put in `rpipower` because that module already attaches on the Pi 3 B, Pi 4 and Zero 2 W with the tree's firmware device and no other module does: `rpifreq` attaches only where the profile has a mailbox address (the Pi 5, with its own client) **[R]** `rpifreqIdentify()`, and offers [the same nodes there](#firmware-measurements-issue-6).

- Only the fixed command string is ever sent, no command text is reachable from userland. The value buffer layout and the answer parser are `driver/common/rpisoc_gencmd.[ch]`, shared with `tools/vcprop` (host-tested in `tests/test_vcgencmd.c`).
- Buffer: `bcm2835_firmware_property()` mallocs the message (`M_WAITOK`) and its only size rule is a length that is a multiple of 4 **[R]** `sys/arm/broadcom/bcm2835/bcm2835_firmware.c`; the 1024-byte value buffer and the decoded reply (about 2 KiB together) are on the heap in the module, not the stack.
- The read at attach decides whether the nodes exist. A firmware that answers `EIO` (the Pi 4's **[M]** with `tools/vcprop gencmd`) gets no `throttled` nodes; the module attaches as before, logs one line and `bcm2835_mbox` logs its tag error once. A reply with a nonzero status word or without `throttled=0x...` is `EIO` too. A later failed read returns its errno to the reader and never panics.
- Reads are cached for 1 s, errors too, under the module's lock; the nodes are in the module's sysctl context and go with it at detach.
- Pi 3 B through the kernel path **[M]**: the module builds on the board, the nodes are created and read `raw` 0 with every flag 0, the same as `vcprop gencmd get_throttled` (`throttled=0x0`), so the firmware answers with the request length word that `bcm2835_firmware_property()` leaves at 0. 20 of 20 load/unload cycles with a read of `raw` each time, Wi-Fi stayed associated. A nonzero flag was not seen, so the bit mapping is checked only by the host tests **[U]**; check under low supply voltage or heat.
- Pi 4 **[M]**: the module builds on the board, logs `firmware has no get_throttled (error 5), throttled sysctls not created`, attaches with its 10 domains, `dev.rpipower.0.throttled` does not exist, 20 of 20 load/unload cycles. The Pi 5 has no firmware device on ACPI, so `rpipower` does not attach there. On the Zero 2 W **[M]** and the Pi 2 B **[M]** the nodes exist and read 0.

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
- A tag the firmware does not know reaches the module as `EIO`: on the Zero 2 W `vcprop unknown` got `EIO` 3 of 3, and the kernel logged `mbox response error`, so the firmware fails the whole reply code, not only the tag's response bit **[M]**. Either way `bcm2835_mbox_err()` returns `EIO` **[R]**. The same on the Pi 4, exit 3 with `mbox response error`, the mailbox answering after it **[M]**. On the Pi 5 no tag gets that far (see [vcprop](#vcprop)).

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
  - Reading goes through `/dev/vcio` as every other `vcprop` tag. The Pi 5 has no mailbox device behind it under ACPI; there `rpifreq` [gives the same values](#firmware-measurements-issue-6).
  - Pi 3 B **[M]**: every tag answers with code `0x80000000`. `get_board_serial` equals the serial U-Boot prints (`serial#`); `get_board_mac` equals the `ether` of the wired interface `ue0` (the Wi-Fi interface has its own address); `get_board_revision` is `0xa02082`, the revision of this Pi 3 B; `get_board_model` answers 0; `get_customer_otp 0 8` gives eight zero rows.
  - Pi 4 **[M]**: every tag answers with code `0x80000000`. `get_board_serial` equals the board's recorded serial, `get_board_mac` the `ether` of `genet0` (Wi-Fi has its own), `get_board_revision` is `0xd03114` (a Pi 4 Model B Rev 1.4), `get_board_model` answers 0, `get_customer_otp 0 8` eight zero rows.
  - Pi 2 B **[M]**: every tag answers. Revision `0x00a01041`, model 0, the MAC equals the `ether` of `ue0`, eight zero OTP rows.
  - Pi 5 **[M]**: `/dev/vcio` exists, but every tag and every `gencmd` command fails with `ENXIO` ("Device not configured"), with `rpifreq` loaded as well: no mailbox device attaches under ACPI, so `vcprop` has no route to the firmware there.
  - Zero 2 W **[M]**: every tag answers. Revision `0x00902120`, model 0, the serial equals the board's recorded one, eight zero OTP rows. The MAC differs from that of `wlan0`: the board has no wired interface, and the radio has its own address.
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
- Pi 2 B **[M]**: `get_throttled` `0x0`, `measure_temp` and `version` answer. Pi 5 **[M]**: `ENXIO`, as for every tag, so `measure_temp pmic` and `pmic_read_adc` cannot be read with this tool; [`rpifreq` offers them as sysctls](#firmware-measurements-issue-6).
- Zero 2 W **[M]**: `get_throttled` `0x0`, `version`, `measure_temp` (42.4 °C), `measure_volts core` and `measure_clock arm` answer, status 0.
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
- `WL_ON`, `tools/wlon-cycle.sh`, 3 of 3 runs: after `28 0` the pin reads 0, Wi-Fi drops and the state stays `attached`. After `28 1` the chip starts cold and `cywfm` does not notice, so `wlan0` is destroyed, `cywfm` reloaded and the interface created again; the network was back in 22 to 27 s without a restart.

## rpiclk

The three general-purpose clock generators GPCLK0-2 of the BCM2835 family (Pi 3 B, Zero 2 W, Pi 4), issue #2. The tree has no driver for them: `bcm2835_clkman` drives the clock manager for the PWM clock only and refuses every other unit **[R]** (`sys/arm/broadcom/bcm2835/bcm2835_clkman.c`, `bcm2835_clkman_set_frequency`). It runs on the Pi 3 B, the Pi 4, the Zero 2 W and the Pi 2 B, with the output checked on GPIO4 (results at the end of this section).

- Registers **[R]** (Broadcom "BCM2835 ARM Peripherals" section 6.3, "BCM2711 ARM Peripherals" section 5.4): `CM_GP0CTL` at clock manager offset `0x70`, `CM_GP0DIV` `0x74`, GP1 `0x78`/`0x7c`, GP2 `0x80`/`0x84`; password `0x5a` in bits 31:24; `CTL`: MASH 10:9, FLIP 8, BUSY 7, KILL 5, ENAB 4, SRC 3:0 (0 gnd, 1 oscillator, 2 and 3 test, 4 PLLA, 5 PLLC, 6 PLLD, 7 HDMI aux, 8-15 gnd); `DIV`: DIVI 23:12, DIVF 11:0 in 1/4096 **[M]**: the Pi 3 B firmware leaves GP2 at DIVI 585, DIVF 3840 with MASH 1 on the oscillator, a DIVF too large for 1/1024, and 19.2 MHz / (585 + 3840/4096) is exactly 32768 Hz. The BCM2835 datasheet's example table (650 MHz to 18.32 MHz, DIVF 492) is a 1/1024 figure; the driver follows the board. The datasheets: SRC, MASH and DIV are not changed while BUSY=1, and SRC and MASH not in the write that asserts ENAB; ENAB stops the clock without glitches and BUSY drops when the last cycle ends; KILL is test and debug only. The same offsets are named in `bcm2835_clkman.h` (`BCM_GPIO0_CLKSRC` `0x70` and so on) **[R]**.
- The sequence (`rpiclk_hw.c`): clear ENAB keeping SRC, MASH and FLIP, wait for BUSY=0 (100 polls of 100 us, then `ETIMEDOUT`; the datasheet gives no stop time **[U]**, check: BUSY on a board at the slowest divider, DIVI 4095 of the oscillator, one cycle about 0.2 ms), write DIV, write CTL without ENAB, set ENAB, wait for BUSY=1. KILL is never written. Only the six GP registers are read or written; the PWM clock at `0xa0` and every other unit are not.
- MASH rules **[R]** (table "Effect of MASH Filter on Frequency"): minimum DIVI 1, 2, 3, 5 for 0 to 3 stages; with MASH on the output spreads and "the user must ensure that the module is not exposed to frequencies higher than 25MHz". The highest frequency is source / (DIVI - 0, 0, 1, 3) for 1, 2, 3 stages; the BCM2835 print has the min and max columns swapped, the BCM2711 print and the worked example (650 MHz, DIVI 35: 20.31 MHz at 3 stages) agree with this form, and the host tests use that example. The module refuses MASH settings above 25 MHz (`ERANGE`); integer division is not limited to 25 MHz (the datasheet's operating maximum is about 125 MHz, which the module does not check).
- Sources: the oscillator is the board's `clk-osc`, 19.2 MHz on the BCM2835 family and 54 MHz on the BCM2711; the output on the pin agrees with both **[M]**. PLLD is 500 MHz on the BCM2835 family because `bcm2835_clkman` divides 500 MHz to get the PWM clock from source 6 **[R]**; that the GPCLK sees the same PLLD output is **[U]** (check: `gpiocount -s -e rising` on the pin with `source=plld` at the slowest rate, about 122 kHz). On the BCM2711 the PWM runs as if PLLD were 750 MHz **[M]** ([patch 0004](../patches/README.md#0004-pwm-clock-of-the-pi-4)); the Pi 4 profile offers the oscillator only. PLLA, PLLC and HDMI are set by the firmware, their rates are unknown, and they are shown but not selectable.
- Coexistence with `bcm2835_clkman`: it allocates the whole `reg` range of the `cprman` node (`0x7e101000`, size `0x2000`) as an active bus resource without `RF_SHAREABLE` **[R]**, so a second bus allocation of any part of it would fail. `rpiclk` therefore does not use the resource manager: `rpiclk_fdt.c` reads the node's `reg` and the parent's `ranges` and `#address-cells`/`#size-cells` and translates `0x7e101070` (child bus address) to the CPU physical address (tested on the host with the BCM2835 and BCM2711 `ranges` forms), then maps it with `rpisocMap()`, the way the other modules map blocks by address. `bcm2835_clkman` writes only the PWM unit at `0xa0` **[R]**, so the registers do not overlap. The mapping is one page, of which only `0x70` to `0x87` are accessed. The kernel accepts the second mapping **[M]**.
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

Measured on the Pi 3 B **[M]**: the module builds with `-Werror` and attaches beside `bcm2835_clkman` (the second mapping of the GP registers is accepted). With the tunable unset every write gives `EPERM`. With it set: GP0 (stopped, source `gnd`) takes `source=osc`, `mash=0`, `rate=1000000` (DIVI 19, 1.0105 MHz), `enable=1` sets BUSY, `enable=0` clears it; a MASH 1 rate on PLLD above 25 MHz gives `ERANGE`; GP1 and GP2 writes give `EBUSY`; unload puts GP0 back as found; 20 of 20 load cycles; Wi-Fi stays associated. The oscillator at 19.2 MHz and PLLD at 500 MHz fit the firmware's own GP1 and GP2 settings exactly. On the Pi 4 the firmware runs none of the three units, on the Pi 2 B it runs GP1 (25 MHz from PLLD) and on the Zero 2 W GP2 (32768 Hz) **[M]**. Writing the value a unit already has is accepted and changes nothing.

The output on GPIO4 (`tools/clk-pin.sh`, 17 of 17 steps on each board, the pin sampled by the board itself) **[M]**:

| Board | Integer divider, MASH 0 | Fractional divider, MASH 1 |
| --- | --- | --- |
| Pi 3 B | 5000 Hz set, 5000.029 Hz measured | 6172 Hz set, 6172.031 Hz measured |
| Pi 2 B v1.1 | 5000 Hz set, 4999.984 Hz measured | 6172 Hz set, 6172.227 Hz measured |
| Pi 4 | 15000 Hz set, 15007.664 Hz measured | 18517 Hz set, 18526.635 Hz measured |
| Zero 2 W | 5000 Hz set, 4999.979 Hz measured | 6172 Hz set, 6171.982 Hz measured |

The Pi 4 cannot go below 13.2 kHz (54 MHz oscillator, 12-bit divider) and refuses 5000 Hz with `ERANGE`. Its two figures are 0.05 % high, within the script's 0.5 %; the run came shortly after a boot, while `ntpd` may still have been adjusting the clock that times the samples **[U]** (check: repeat it an hour after boot).

## rpibscs

The BSC/SPI slave block of the BCM2835 family (Pi 3 B, Zero 2 W, Pi 4) as an I2C peripheral: another controller addresses the board as a 7-bit slave, and `/dev/rpibscs0` gives the bytes it wrote and takes the bytes it will read. Source of every register fact: Broadcom *BCM2835 ARM Peripherals*, chapter 11 **[R]**, pins from the GPIO alternate function tables of that document and of *BCM2711 ARM Peripherals* **[R]**. Transfers with a master work on the Pi 4, the Zero 2 W and the Pi 2 B **[M]** ([results below](#rpibscs-against-a-master)); on the Pi 3 B the module loads and the enabled path is **[U]**.

- Interface: FreeBSD 15.1 has no iicbus slave interface (`dev/iicbus` has the `IIC_SLAVE` request flag and no slave-mode method) **[R]**, so the scope is a character device. SPI slave mode (CR bit 1) is left out: with no frame boundary visible in the registers, a byte stream is not an SPI slave interface **[U]** how a frame is delimited; check: CE_N and the FIFO levels against a master.
- Block: bus address `0x7e214000`, one block, no DMA, 7-bit addressing, no clock stretching, up to 400 kHz **[R]**. The physical address is the bus address translated by the `ranges` of the board's `/soc` node, read at load (`rpibscs_fdt.c`); the GPIO block (`0x7e200000` **[R]**) is translated the same way and only read. The Pi 4's datasheet gives `0xfe000000` for the peripheral window in low peripheral mode **[R]**; the translated values on each board are **[U]**. Check: `ofwdump -p /soc` `ranges`, and the log line at load.
- Registers (word offset x 4) **[R]**: `DR` 0x00 (read pops RX, write pushes TX), `RSR` 0x04 (bit 0 overrun, bit 1 underrun), `SLV` 0x08 (address in bits 6:0), `CR` 0x0c, `FR` 0x10, `IMSC` 0x18. `CR`: EN bit 0, SPI bit 1, I2C bit 2, BRK bit 7, TXE bit 8, RXE bit 9. `FR`: TXBUSY 0, RXFE 1, TXFF 2, RXFF 3, TXFE 4, RXBUSY 5, TXFLEVEL 10:6, RXFLEVEL 15:11. The module starts with `CR` = EN, I2C, RXE, TXE (`0x305`) and leaves `HOSTCTRLEN`, `ENCTRL` and `ENSTAT` at 0, so the master's first byte is data, not a host control or status register.
- Pins **[R]**: alt3 is the block. Pi 3 B and Zero 2 W: GPIO18 SDA, GPIO19 SCL (GPIO20 MISO, GPIO21 CE_N for SPI). Pi 4: GPIO10 SDA, GPIO11 SCL (GPIO9 MISO, GPIO8 CE_N); there GPIO18 to 21 are not routed to the block, they are PCM and SPI1 and SPI6 pins. Alt0 on GPIO18 to 21 of the Pi 3 B and Zero 2 W is PCM, alt0 on GPIO10 and 11 of the Pi 4 is SPI0. Enabling reads GPFSEL and refuses with `ENXIO` and a log line naming the pin and its function unless both I2C pins are alt3; the module never writes a pin function, the user sets it (for example with `gpioctl` or the firmware's `config.txt`) before enabling.
- Mode: polled. The tree has no device tree node for the block, so there is no interrupt resource; its interrupt is GPU interrupt 43 **[R]** and how it reaches each board's interrupt controller is not established here **[U]**. A callout every `poll_us` (default 1000 us) moves up to 32 bytes each way between the FIFOs and 4 KiB rings and runs only while enabled. Limit: the FIFO depth is not stated (the level fields are 5 bits wide, so at most 31 entries) **[U]**; at 400 kHz a 1 ms poll can overrun a FIFO of 16 inside a burst longer than about 16 bytes, counted in `overruns` (RSR.OE). Lower `poll_us` or keep master transfers short. There is no clock stretching, so the module cannot hold the master off.
- Lifecycle: loading maps the two blocks and creates `/dev/rpibscs0` (root, 0600, one opener); no register is read or written. `hw.rpibscs.enable=1` checks the address is set, the pins, and that `CR.EN` is clear (someone else has the block otherwise: `EBUSY`), saves `CR` and `SLV`, clears the FIFOs (`CR.BRK`), clears `RSR` and `IMSC`, sets the address and writes `CR`. `enable=0` and unload do the mirror: callout stopped, `CR` = 0, then `SLV` and `CR` written back as found (EN clear), sleeping readers and writers woken with `ENXIO`.
- Address: `hw.rpibscs.address` or the ioctls in `driver/rpibscs/rpibscs_ioctl.h`, 0x08 to 0x77 (the I2C reserved addresses refused), changeable while running.
- `read(2)`: waits for a byte unless `O_NONBLOCK` (`EWOULDBLOCK`), then returns what the ring holds. `write(2)`: waits for room in the TX ring; the bytes reach the TX FIFO at the next poll and go out as the master reads. `poll(2)`/`select(2)` supported. When the master reads with nothing queued the block underruns (`RSR.UE`, `underruns`) and the master receives the last byte sent again **[M]**.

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

Pi 4 read-only run **[M]**: the module builds on the board with the tree's kernel headers; no master is attached and `hw.rpibscs.enable` stays 0, so nothing is transferred. Attach maps the block and the GPIO block and creates the device: it writes no register and changes no pin (the code path was read first **[R]**). The load line gives the block at `0xfe214000` and the GPIO block at `0xfe200000`, so the translation through `/soc` `ranges` matches the datasheet's low peripheral window. `hw.rpibscs.regs` reads `CR` 0, `SLV` 0, `FR` `0x12` (RXFE and TXFE set), `RSR` 0, the reset values. `hw.rpibscs.pins` reads GPIO8 to GPIO11 as `input` (the block's pins, not alt3). GPIO18 to GPIO21 (the PCM pins) read `input` before, during and after, as do GPIO8 to GPIO11 through `dev.gpio.0`. 20 of 20 load and unload cycles gave the same registers and pins every time, left no module in `kldstat`, no `/dev/rpibscs0` and no `hw.rpibscs`, with no fault in the log; Wi-Fi stayed associated and the Bluetooth and Wi-Fi modules of the board were untouched.

Pi 3 B read-only run **[M]**: the module builds on the board; `hw.rpibscs.enable` is never set, so nothing is transferred, and the code path was read first (attach maps the block and the GPIO block, creates the device, writes no register, changes no pin **[R]**). The load line gives the block at `0x3f214000` and the GPIO block at `0x3f200000`, the bus addresses translated through the `/soc` `ranges` (`0x7e000000` to `0x3f000000`, size `0x01000000`); `hw.rpibscs.board` reads `Raspberry Pi 3 Model B`. `hw.rpibscs.regs` reads `CR` 0, `SLV` 0, `FR` `0x12` (RXFE and TXFE set), `RSR` 0, the reset values, so reading the disabled block is safe on this board (ambiguity 4 below). `hw.rpibscs.pins` and `dev.gpio.0.pin.N.function` read GPIO18 to GPIO21 (SDA, SCL, MISO, CE_N, and also the PCM pins) as `input` before, while loaded, after unload and after the cycles. 20 of 20 load and unload cycles without an error, `kldstat` identical to the start, Wi-Fi associated throughout, the audio, Bluetooth and Wi-Fi modules of the board untouched. Not run: the refusal check (b).

On the Zero 2 W and the Pi 2 B **[M]** the module loads disabled with the registers at their reset values, 20 of 20 load and unload cycles.

### rpibscs against a master

`tools/bscs-loop.sh` runs an I2C master made of software on the same board, with no wire and no second board ([`softwire`](#test-scripts-without-wires)). On the Pi 4 (GPIO10 and 11), the Zero 2 W, the Pi 3 B and the Pi 2 B (GPIO18 and 19) it passes 24 of 24 **[M]**: the address is acked and another address is not, 4 and 40 bytes written by the master arrive in order, 4 bytes queued in `/dev/rpibscs0` are read back in order, a write followed by a repeated start and a read works, the counters agree, the address is no longer acked after `enable=0`, and 20 load and unload cycles pass. On the Zero 2 W 40 of 40 transfers passed with each of the byte values `00`, `5a` and `ff` at half clock periods of 10, 40 and 200 µs. So the enabled block runs with `CR` `0x305`, the FIFO and the 1 ms poll keep up with 40 bytes, and `BRK` at enable leaves the block usable.

Open **[U]**, for a real master at 100 and 400 kHz: `overruns` in bursts longer than the FIFO with `poll_us` 1000 and 100, and a blocked reader while the module is unloaded (must return `ENXIO`).

## rpiauxspi

The auxiliary SPI masters SPI1 and SPI2 of the BCM2835 family as spibus(4) controllers (issue #3). Pi 4, Zero 2 W, Pi 3 B and Pi 2 B; the Pi 5 profile has no aux SPI (`auxSpiClockId` 0) and the module does not attach there. Data sent on SPI1 comes back unchanged in modes 0 to 3 on all four **[M]** (below).

Sources: the BCM2835 ARM Peripherals datasheet, chapter 2 **[R]** (registers, clock, pins in table 6-31); the FreeBSD tree **[R]** (`bcm2835_spi.c` for the spibus methods and the `"spi"` devclass, `uart_dev_mu.c` for the mini UART, `simplebus.c` for resources, `bcm2835_gpio.c` for the pin function sysctl, `bcm2835_firmware.h` for the clock id); the Pi 4's device tree dump **[R]**. No Linux source is used.

- Device tree **[R]** (Pi 4 dump): `/soc/aux@7e215000` (`brcm,bcm2835-aux`, `reg` 8 bytes: AUX_IRQ and AUX_ENABLES), `serial@7e215040` (mini UART, `reg` 0x40, disabled), `spi@7e215080` and `spi@7e2150c0` (`brcm,bcm2835-aux-spi`, `reg` 0x40 each, `#address-cells` 1, status `disabled`, one interrupt shared with the others). The Zero 2 W and the Pi 3 B are assumed to have the same nodes **[U]**; check: `ofwdump -ap` on each. No driver in the tree matches `brcm,bcm2835-aux-spi` or `brcm,bcm2835-aux` **[R]** (grep over `sys/`), so nothing competes for the nodes.
- Attachment: a driver on `simplebus` named `"spi"` (as `bcm2835_spi`) matching the compatible string. simplebus creates a device for a disabled node and its resource list holds the bus addresses that `simplebus_alloc_resource` maps through `ranges` **[R]**, so the module needs no board address. It does not require status `okay`: loading the module is the opt-in, because the default tree disables both nodes and the module cannot edit `config.txt`. `ofw_spibus` then adds the children of the node.
- Sharing with the mini UART **[R]**: `AUX_ENABLES` bit 0 is the mini UART, 1 SPI1, 2 SPI2. `uart_dev_mu.c` never writes `AUX_ENABLES`; it maps `serial@7e215040`, 0x40 bytes. The module maps its own 0x40-byte window (rid 0, from the node) and, as rid 1, the four bytes at aux base + 4, allocated `RF_SHAREABLE` and addressed from the node's bus address, so it does not conflict with a UART driver that maps its own window, or with a future driver of `aux@7e215000`. `AUX_IRQ` is never read or written. Attach: read, set only its own bit, write back, under a lock shared by both controllers; the bit's earlier state is kept. Detach: the controller is put in reset state (FIFOs cleared, block disabled), then the bit is cleared only if the module was the one that set it. A write from the mini UART's driver or from the firmware between the read and the write is possible; the window is a few instructions and the UART driver does not write the word **[R]**.
- Registers **[R]** (datasheet 2.1.1 and 2.3.4): CNTL0 `+0x00` (speed 31:20, CS pattern 19:17, variable width 14, enable 11, in rising 10, clear FIFOs 9, out rising 8, invert clock 7, MS bit out first 6), CNTL1 `+0x04` (shift in MS bit first bit 1), STAT `+0x08`, PEEK `+0x0c`, IO `+0x20`, TXHOLD `+0x30`. The datasheet's register map lists IO at `0x90` and PEEK at `0x94`; its register descriptions give `0xa0..0xac`, `0xb0..0xbc` and `0x8c`. The module follows the descriptions, and they are right: data leaves the pins and the receive level falls on a read of IO **[M]**. The STAT description contradicts itself and puts the levels where the block does not have them. Read on the Zero 2 W during transfers of one and four bytes **[M]**: TX level 30:28, RX level 22:20, TX empty 9, RX full 8, RX empty 7, busy 6, bits left in the beat 5:0.
- Transfer **[R]** (2.3.1, 2.3.3, variable width): each byte is one beat of 8 bits in variable-width mode, the FIFO word being `8 << 24 | byte << 16` (length in 28:24, data 23:0, first bit out is bit 23 with MS first). Writes to TXHOLD keep chip select asserted afterwards, writes to IO release it, so every byte but the last goes to TXHOLD, and the last also with `SPI_FLAG_KEEP_CS`. Up to four bytes (the FIFO depth) are loaded, then as many read back. The receive word holds the beat in its low byte **[R]** (the keep-input example in the datasheet). That the transmit data is read from bits 23:16 for a beat of 8, and not from bits 7:0, follows from the datasheet's "first bit is bit 23"; MOSI carries the pattern **[M]**, with bits 7:0 it would stay low.
- Modes: independent clock-in edge, clock-out edge and idle level **[R]**. Both edge bits name edges of the clock on the pin, after the inversion **[M]**. The block puts the first bit on MOSI together with the chip select, before any clock edge **[M]**. So in modes 0 and 2 data changes on the edge opposite to the sampling one, and in modes 1 and 3 on the sampling edge itself, with the extra DOUT hold time of 1, 4 or 7 system clocks (CNTL0 13:12 **[R]**), the longest that fits half an SPI clock. Changing on the leading edge in modes 1 and 3 loses the first bit: `a5` leaves as `4a` **[M]**. Sampling edge: rising in modes 0 and 3, falling in 1 and 2.
- Chip select **[R]**: native lines CE0..CE2, active low only; `SPIBUS_CS_HIGH` returns `EINVAL`. The pattern in CNTL0 19:17 is written with only the selected line low; bit 17 is CE0: GPIO18 falls once per transfer to chip select 0 **[M]**. CE1 and CE2 are not checked **[U]**.
- Clock **[R]**: `system clock / (2 * (speed + 1))`, speed 0 to 4095. The module takes the largest rate not above the device's: `speed = ceil(sys / (2 * want)) - 1`; above `sys / 2` it gives `sys / 2`; a rate below the slowest returns `ERANGE`. The system clock is the firmware's CORE clock, id 4 in the Pi 3, Pi 4 and Zero 2 W profiles (`auxSpiClockId`), read with `GET_CLOCK_RATE` through `bcm2835_firmware_property` **[R]** (same call as `rpipower`), at each transfer that may sleep; `SPI_FLAG_NO_SLEEP` uses the last rate. CORE is the datasheet's system clock: at 50 kHz SCLK is high for 9.99 µs **[M]** (`gpiocount -s 21`, Zero 2 W). `hw.rpiauxspi.coreHz` overrides it. Whether the firmware changes CORE with load on the Pi 4 is not known **[U]**.
- Pins **[R]** (table 6-31, alt4): SPI1 GPIO 16 CE2, 17 CE1, 18 CE0, 19 MISO, 20 MOSI, 21 SCLK; SPI2 GPIO 40 MISO, 41 MOSI, 42 SCLK, 43 CE0, 44 CE1, 45 CE2. The board's device tree has pin groups `spi1_gpio16` and `spi2_gpio40` with `brcm,function` 3, which is alt4 **[R]**. The module never writes a pin function. Attach reads `dev.gpio.0.pin.P.function` for SCLK, MOSI and MISO through `kernel_sysctlbyname` and fails with a message and the command to set it unless it reads `alt4` **[R]** (`bcm_gpio_func_proc`); the chip select pin is read at the first transfer to it and the transfer fails with `EIO` otherwise.
- Locking: one `sx` lock per controller serialises transfers (the firmware call may sleep); polled waits are bounded by `rpiauxspiTimeoutUs()`, and a timeout resets the controller and returns `EIO`.
- Not done: interrupt-driven transfers (the interrupt is shared with the mini UART, and the module does not claim it), DMA (the controller has none), post-input mode, extra chip select high time, active-high chip select, shift lengths other than 8.

| Sysctl | Meaning |
| --- | --- |
| `hw.rpiauxspi.coreHz` | loader tunable and run-time sysctl: system clock rate in Hz; 0 asks the firmware |

Files: `rpiauxspi_hw.[ch]` and `rpiauxspi_reg.h` (kernel-independent: location, enable rules, divider, control words, buffer split, pins; host tests in `tests/test_auxspi.c`, 100% of lines and branches), `rpiauxspi.c` (newbus, enable bit), `rpiauxspi_xfer.c` (transfer), `rpiauxspi_fw.c` (clock, tunable), `rpiauxspi_pin.c` (pin check).

Measured on the Pi 3 B **[M]**, load only, no pin function changed, no transfer. The code path was read first: attach checks SCLK, MOSI and MISO on alt4 before it reads or writes any register, so with the pins elsewhere it writes nothing **[R]**. The device tree has `aux@7e215000` (`brcm,bcm2835-aux`), `serial@7e215040` with status `okay` (the mini UART, used by the board's Bluetooth modules) and `spi@7e215080`, `spi@7e2150c0` with status `disabled`, as on the Pi 4 (the assumption above is settled). The module builds and loads, and both nodes get a device (`mem 0x7e215080-0x7e2150bf` and `0x7e2150c0-0x7e2150ff`), each of which refuses before any register access: SPI1 because GPIO 21 reads `input`, SPI2 because GPIO 42 reads `alt0`, each with the message naming `sysctl dev.gpio.0.pin.N.function=alt4`, and `device_attach` returns 6 (`ENXIO`). So `AUX_ENABLES` was never touched, no `spibus` child exists, and the mini UART and Bluetooth were unaffected. GPIO 16 to 21 and 44, 45 read `input`, GPIO 40 to 43 `alt0` (the audio jack's PWM and SPI2's pins), identical before, while loaded, after unload and after the cycles. Reading the pin sysctl from attach through `kernel_sysctlbyname` works. `hw.rpiauxspi.coreHz` reads 0. 20 of 20 load and unload cycles without an error, `kldstat` identical to the start, Wi-Fi associated throughout. Two `clk_fixed2: clock-fixed has no clock-frequency` lines appeared in the log during the run; their origin is not established **[U]**, check: `dmesg` of a boot without the module. Not run: the attached path (pins on alt4, `AUX_ENABLES`, loop-back), which needs the owner to set the pins; GPIO 19 to 21 are PCM pins and 40 to 45 include the jack's pins on this board.

#### Device tree overlay for SPI1

`overlays/rpi-spi1-spigen.dts` enables the `spi1` node, points it at the base tree's pin group `spi1_gpio16` narrowed to GPIO18 to 21 (alt4), and adds a `freebsd,spigen` child on chip select 0. `overlays/rpi-spi1-spigen3.dts` takes GPIO16 to 21 and adds children on chip selects 0, 1 and 2 (GPIO18, 17 and 16). Use one of them. SPI2, the mini UART and Bluetooth are untouched. GPIO18 to 21 are also the I2S pins, so neither can be used together with an I2S overlay.

The pin group is addressed by its label: the node is called `spi1-gpio16` or `spi1_gpio16`, depending on the firmware release, the latter on the Pi 3 B **[M]**. All four device trees have the label **[M]**.

```sh
make overlays
make install-overlays        # to /boot/efi/overlays, or OVERLAYDIR=
```

Then `dtoverlay=rpi-spi1-spigen` or `dtoverlay=rpi-spi1-spigen3` in `config.txt` and a reboot. The Pi 4, the Zero 2 W, the Pi 3 B and the Pi 2 B boot with the first one **[M]**: the node reads `okay`, the four pins `alt4`, and with the module and `spigen` loaded there is `/dev/spigen1.0`, on the Pi 4 `/dev/spigen0.0`. The second one has run on the Pi 2 B. The armv7 kernel of the Pi 2 B has `spigen` built in.

Measured with the overlay **[M]**, without a wire:

| Check | Pi 4 | Zero 2 W | Pi 3 B | Pi 2 B |
| --- | --- | --- | --- | --- |
| `auxspi-loop.sh -s -a`: 1, 4, 5 and 64 bytes in modes 0 to 3 at 31 kHz read back as sent | 31 of 31 steps | 31 of 31 | 31 of 31 | 30 of 30 |
| `auxspi-loop.sh -w`: the same transfers at 1 MHz return the level of the pull on GPIO19 | not run | passes | passes | passes |
| `auxspi-loop.sh -s -c`: a transfer on chip select 0, 1 or 2 moves only GPIO18, 17 or 16, data as sent | not run | not run | not run | 42 of 42 |
| SCLK, MOSI and chip select 0 toggle | yes | yes | yes | yes |
| 20 load and unload cycles, mini UART and Bluetooth as before | passes | passes | passes | passes |

Open **[U]**: data at more than 31 kHz over a real wire (`auxspi-loop.sh` with GPIO20 wired to GPIO19), chip selects 1 and 2 on the other boards, a real device.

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

The tree already has drivers for both kinds of block: `bcmwd` (`bcm2835_wdog.c`) and `bcmrng` (`bcm2835_rng.c`). Both are linked into the arm64 GENERIC **[R]** (`sys/conf/files.arm64`). They attach only from a device tree, and their functions are static, so on the ACPI-booted Pi 5 nothing attaches **[M]**. A loadable module cannot reuse that code without a change in the tree. The tree change that would let these modules become attachments is in the backlog: export the register code behind a small interface and add an attachment that does not need a device tree.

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
| `gencmd-check.sh [-n]` | Pi 5 | the `board`, `throttled` and `pmic` nodes of `rpifreq` (#6): present, well formed, values in range, 200 reads of every node beside `dev.cpu.0.freq`, 20 load and unload cycles, fan running before and after. Loads `rpifreq` itself and stops when it is already loaded |
| `phase3-rng.sh` | all | `rpirng` among the random(4) sources and gone after unload; in mode `own` its counters growing while `/dev/random` is read, in mode `bcmrng` the harvest mask bit |
| `phase3-wdog.sh [--hang]` | Pi 5 | `rpiwdog` armed by `watchdogd -t 8` and disarmed when it stops; `--hang` resets the board and runs only with `RPISOC_OWNER_PRESENT=1` |
| `phase4-temp-vs-fw.sh` | Pi 4, Zero 2 W | `hw.rpitemp` against the firmware's `dev.cpu.0.temperature`, 1000 samples, 20 cycles; on the Pi 4 which valid bit is set |
| `phase5-power.sh [--toggle [DOMAIN]]` | Pi 4, Zero 2 W, Pi 3 B | `rpipower` domains readable and unchanged over 20 load and unload cycles; `--toggle` switches one domain to the opposite state and back (never `sdcard`) with `RPISOC_OWNER_PRESENT=1`. Without DOMAIN it follows `dev.rpipower.0.board`: `id9` on every board it runs on. `RESULT` ends `outcome=switched`, `refused` (the firmware ignored the switch: `EIO` and the state unchanged; exit 3, no FAILs) or `failed` |
| `clk-pin.sh [-n] [-j PIN]` | Pi 4, Zero 2 W, Pi 3 B, Pi 2 B | `rpiclk` GP0 on GPIO4 (#2), with `RPISOC_OWNER_PRESENT=1` and nothing on GPIO4. The board samples GPIO4 itself (`gpiocount -s`); with `-j PIN` it counts edges over a jumper wire to the free input PIN instead. Sets the tunable with `kenv`, loads, refuses (exit 3) when GP0 is enabled at start, sets GPIO4 to alt0, runs `source=osc mash=0` at 5000 Hz (15000 Hz when the driver refuses it; `RPISOC_CLK_RATE` forces one rate), then MASH 1 at `RPISOC_CLK_FRAC_RATE` (default 1.2345 times the first rate), each against the driver's `rate` within `RPISOC_CLK_TOL` (0.5 % sampling, 0.1 % wire), disables, puts the pin and the tunable back, and checks after an unload and load that GP0 is as found |
| `auxspi-loop.sh [-n] [-s \| -w] [-a] [-c]` | Pi 4, Zero 2 W, Pi 3 B, Pi 2 B | `rpiauxspi` SPI1 on `/dev/spigen*`, GPIO18 to 21 on alt4 (else exit 3): 1, 4, 5 and 64 bytes in modes 0 to 3 must read back as sent. `-s` needs no wire: [`softwire`](#test-scripts-without-wires) copies MOSI to MISO at 31 kHz. Without `-s` and `-w` GPIO20 is wired to GPIO19 and the clock is 1 MHz. `-w` needs neither: the internal pull on GPIO19 must come back as all `ff`, then all `00`, which checks clocking, length and the input path. `-a` samples SCLK, MOSI and chip select with `gpiocount` for edges. `-c` needs the overlay `rpi-spi1-spigen3` and checks that each of the three chip selects moves only its own pin. Then `RPISOC_CYCLES` (20) unload and load cycles with the mini UART and Bluetooth state equal after each |
| `bscs-loop.sh [-n]` | Pi 4, Zero 2 W, Pi 3 B, Pi 2 B | `rpibscs` against the I2C master of [`softwire`](#test-scripts-without-wires): ack, write, read, wrong address, a write longer than the FIFO, repeated start, counters, disable, 20 cycles. Sets the two pins to alt3 and puts their functions back. Nothing may be connected to them |
| `pwm-check.sh [-n] [-j PIN]` | Pi 4, Zero 2 W, Pi 3 B, Pi 2 B | the stock `bcm283x_pwm` (#11), with `RPISOC_OWNER_PRESENT=1` and the PWM node enabled by the vendor's `pwm` overlay: stops (exit 3) when the node (`RPISOC_PWM_NODE`, default `/soc/pwm@7e20c000`) is disabled or `dev.pwm.0` does not attach. Samples the PWM pin (`RPISOC_PWM_PIN`, default 18) at 100 Hz 25 %, 400 Hz 50 % and 1 kHz 75 %, or with `-j PIN` counts edges over a wire at 1 kHz 25 %, 1 kHz 50 % and 1.25 kHz 75 %; frequency against `pwm_freq` and mean duty against `ratio/period`; mode back to 0, unload. `kldunload` of the PWM module writes `CTL=0` **[R]** (`bcm_pwm_detach`) and [silences the jack](#pwm-on-the-header-with-the-stock-driver) **[M]** |
| `rtc-check.sh [-n] [-b] [-w FILE] [-c FILE]` | Pi 5 | the RTC through the stock `efirtc` and the power button (#8), loads nothing: read only by default (`efirtc` lines of dmesg, time-of-day warnings, rtc and button devices of `devinfo`, `machdep.disable_rtc_set`, `date` not before `kern.boottime`). FreeBSD has no base tool that reads the RTC on demand (`tools/efitime` does): the kernel reads it at boot (source of `kern.boottime`) and writes it from `resettodr` when the system time is set and at shutdown, never when `machdep.disable_rtc_set=1` **[R]**. `-w FILE` (`RPISOC_OWNER_PRESENT=1`) saves the time and sets the clock to the same second so the kernel writes the RTC, exit 3 when `disable_rtc_set` is not 0, then prints the power-off procedure; after the owner's power-off, `RPISOC_OFF_MIN=<minutes> rtc-check.sh -c FILE`, before ntpd or `date` touch the clock, compares `kern.boottime` with saved time plus off time (`RPISOC_RTC_TOL`, 120 s **[U]**). `-b` (`RPISOC_OWNER_PRESENT=1`): the operator presses the button while dmesg is watched (`RPISOC_BUTTON_SECS`, 10); refuses (exit 2) unless `hw.acpi.power_button_state` is NONE or `RPISOC_BUTTON_OK=1`, because the default S5 shuts the board down **[R]**. On the Pi 5 the read-only run passes, 6 of 6 **[M]**. Whether the RTC survives power-off, the trickle charger default and whether a press reaches dmesg are **[U]** |
| `wlon-cycle.sh [-n]` | Pi 5 | `WL_ON` low and high through `rpigio` (#1), then `cywfm` and `wlan0` again. It cuts the board's network, so it runs detached and logs to `/root/wlon-cycle`; a second job restarts the board when the network is not back after `RPISOC_WLON_DEADMAN` (480) seconds |
| `nvme-check.sh [-n] [-w DEVICE -y]` | Pi 5 | an NVMe drive on a PCIe HAT (#9), loads nothing: read only by default (`pcib` and `nvme` lines of dmesg, NVMe class 0x010802 in `pciconf -l`, `nvmecontrol devlist`, link width and speed from `pciconf -lvc`, whose line format is **[U]** until seen; without a drive the script reports no controller and fails, as it should **[M]**). `-w nvdN\|ndaN\|nvmeNnsM -y` (`RPISOC_OWNER_PRESENT=1`) reads `RPISOC_NVME_MB` (1024) MB with `dd bs=1m` and reports MB/s (`RPISOC_NVME_MIN_MBS`, default 0 = report only). It never writes to a drive: a write test would need a scratch drive and its own explicit flag, which is not implemented |

### PWM on the header with the stock driver

The node is `disabled` by default; `dtoverlay=pwm` in `config.txt` enables it and puts GPIO18 on alt5. On the Pi 4 **[M]** `dev.pwm.0` then attaches and the duty cycle is right (25.000, 50.000 and 75.001 %), but every frequency is 1.5 times what was asked: 150.001, 600.006 and 1500.036 Hz for 100, 400 and 1000 Hz. The cause is the stock clock driver, which divides 500 MHz where the BCM2711 behaves as 750 MHz; [patch 0004](../patches/README.md#0004-pwm-clock-of-the-pi-4) corrects it: with it in the kernel the same settings give 100.001, 400.005 and 1000.013 Hz **[M]**. Without it set `dev.pwm.0.freq` to two thirds of the wanted clock, or the period to 1.5 times. On the Zero 2 W **[M]** frequency and duty are both right: 100.002, 400.009 and 1000.020 Hz, 24.999, 50.000 and 75.000 %, 16 of 16 steps. The Pi 2 B is right as well **[M]**: 100.000, 400.000 and 999.999 Hz, 25.000, 49.998 and 75.033 %, 16 of 16. The Pi 3 B too **[M]**: 100.005, 400.019 and 1000.043 Hz, 24.999, 49.999 and 75.000 %, 16 of 16.

On the Pi 3 B the firmware plays the 3.5 mm jack through the same PWM block. It sets the block and its clock up at the first sound only **[M]**. `kldunload bcm283x_pwm` after that stops both, and every later write to the sound device fails with `EAGAIN` until a restart **[M]**. Loading and unloading before the first sound does no harm **[M]**. [Patch 0007](../patches/README.md#0007-bcm2835_pwm-detach-leaves-a-block-it-never-started) leaves the block alone at unload unless the driver was switched on. Nobody listened: the evidence is playback in real time and level changes on GPIO40 and 41.

The bench scripts (`clk-pin.sh`, `auxspi-loop.sh`, `bscs-loop.sh`, `pwm-check.sh`, `rtc-check.sh`, `nvme-check.sh`) are for the owner at the board. Each takes `-n` (print the commands and change nothing, no root needed), is run after the caller took the board lock (`board-lock acquire`; the script does not), prints one `STEP <name> PASS|FAIL` line per step and the usual `RESULT` line, and exits 0 (all passed), 1 (a step failed), 2 (usage, root or `RPISOC_OWNER_PRESENT` missing) or 3 (refused with nothing changed; `nvme-check.sh` has no exit 3). The helpers are in `tools/lib-operator.sh` (step lines, error maths) and `tools/lib-jumper.sh` (the pin measurement of `clk-pin.sh` and `pwm-check.sh`).

### Test scripts without wires

`make softwire` builds `tools/softwire/softwire.ko`, a test-only module for the Pi 4, Zero 2 W, Pi 3 B and Pi 2 B that is never installed. It replaces jumper wires by the SoC's internal pull resistors: a pin on an alternate function sees the level its pull gives. It touches GPIO18 to 21, on the Pi 4 also 8 to 11, refuses a pin that is an output, and releases the pulls at unload. Nothing may be connected to the pins.

- `hw.softwire.mirror="20 19 2000"` copies the level of GPIO20 to the pull of GPIO19 for up to 2000 ms on one CPU; `stop` ends it. It follows an edge in a few microseconds, enough for a 31 kHz SPI clock. An interrupt on that CPU can hold it up for longer than half a bit (16 µs), which garbles one bit. On the Pi 2 B this hit 41 of 200 transfers of 16 bytes in modes 0 and 2 and none of 200 in modes 1 and 3, where MISO has a whole bit to settle; at 62 kHz modes 1 and 3 failed too, 47 of 200 **[M]**. `auxspi-loop.sh` therefore repeats a wrong transfer, at most five times in all, when the mirror reports such a delay, and prints the number of repeats as `mirrorRetries`.
- `hw.softwire.i2c="42 w 05 r 3"` runs one transfer of a bit-banged I2C master on SDA and SCL of `rpibscs` (address `0x42`, write one byte, repeated start, read three); reading it gives the result. `hw.softwire.half_us` is half the clock period, 5 to 1000 µs. SDA moves only through its pull. SCL is an output for a few microseconds at each edge, because the block counts the slow edge of a pull twice in about 3 % of the clocks **[M]**.

**`gpiocount`** (`make gpiocount`, `tools/gpiocount.c`; the maths in `gpiocount_calc.c`, host tests `tests/test_gpiocount.c`) measures frequency and duty without a scope or counter. Sources: `gpioc.c`, `bcm2835_gpio.c` **[R]**.

- Sampling: `gpiocount -s [-c] [-x HZ] [-f /dev/gpioc0] [-t seconds] [-e rising|both] PIN` reads the level of the pin with `GPIOGET` as fast as it can. The level register shows the pin whatever its function, so an output on an alternate function is measured directly, with no wire, and nothing is configured or changed. `-x` is the expected frequency: when the samples are too few for it the result is `lowRate`. Rates reached **[M]**: about 840 000 and 550 000 samples/s on the Pi 4 (`-e rising`, `-e both`), 640 000 on the Pi 3 B, 220 000 on the Pi 2 B. Pauses of the process show as `gaps`.
- Edges: `gpiocount [-cF] [-f /dev/gpioc0] [-t seconds] [-e rising|both] PIN` counts edge events on an input through `GPIOCONFIGEVENTS` and `GPIOSETCONFIG`. It needs a wire from the output to a free input. The original pin flags are written back at the end, also on SIGINT, SIGTERM and SIGHUP. A pin that is not an input is refused unless `-F`; a pin on an alternate function or with its interrupt held by another descriptor is always refused. A full event fifo or two equal states in a row report `overrun`. `-c` only checks the pin.
- One line of `key=value` is printed. Frequency comes from the first and last rising edge and their count, duty from high time over each full period. Exit 0 a valid measurement, 1 an error or a failed one (`noEdges`, `oneEdge`, `noTime`, `unordered`, `overrun`, `lowRate`), 2 usage, 3 pin refused and nothing changed.
- The timestamps and the clock under test come from the same crystal, so the check covers the dividers and the pin, not the accuracy of the crystal.
- A wired run is **[U]**; on the Pi 4 the edge mode accepts a free input, reports `oneEdge` on it without a signal and refuses the UART pin **[M]**. Pins that read `input` with nothing on them on the Pi 4: GPIO 17, 22 to 25 and 27 **[M]**.

Each script has host tests with stub commands. On boards: phases 0 to 3 ran on the Pi 5, phase 4 and phase 5 on the Zero 2 W and the Pi 4 **[M]**. Phase 4 and phase 5 also ran on the Pi 4 **[M]**. `phase4-temp-vs-fw.sh` takes its default tolerance from `hw.rpitemp.board`: 3.0 °C on the Pi 4, 1.5 °C elsewhere; `RPISOC_TOLERANCE` overrides it and `RESULT` prints `tolerance=`.

### PCIe controllers of the Pi 5

`tools/pciedump` (#13) prints link state, speed, width and address windows of the two PCIe controllers the firmware sets up. It reads the register words from `tools/pciepeek`, a test-only module that is never installed:

```sh
make pciepeek pciedump
kldload ./tools/pciepeek/pciepeek.ko
tools/pciedump                  # -c 1: external connector, -c 2: RP1
```

- The module loads on the Pi 5 only, writes no register and reads only registers the firmware reads itself, the link status only while the link is up **[R]**. 300 reads gave the same words; 50 of 50 load and unload cycles passed with a second process reading all the time **[M]**.
- A module is needed because `/dev/mem` does not suit device registers on arm64: a `read` outside the direct map panics and `mmap` maps the registers as cached memory **[R]**.
- Measured **[M]**: [background.md](background.md#pi-5-pcie-controllers).
- Not printed, because the firmware sources do not name the registers or only write them **[U]**: interrupt status and mask, the bus addresses of the windows, outbound windows 2 and 3.

### What the build has shown

- All five modules build with the kernel's `-Werror` flags on 15.1-RELEASE-p7 arm64 GENERIC, with only the system's `/usr/src/sys`, on the Pi 4, the Zero 2 W and the Pi 5 **[M]**. The SHA-256 of all five `.ko` is identical on the three boards for one commit **[M]**, and builds that differ only in comments give the same bytes **[M]**.
- `make install` on all three boards: 5 `.ko`, `linker.hints` and 5 pages **[M]**. On the Zero 2 W and the Pi 4 `rpitemp` and `rpipower` load from `/boot/modules` and unload cleanly. On the Pi 5 each of the five loads and unloads once by name, 5 of 5; `rpipower` loads and attaches nothing there, by design. With `rpigio` added, `make install` on the Pi 5 gives 6 `.ko` and 6 pages, and each of the six loads and unloads once by name, 6 of 6: `rpitemp` 49.1 °C from the profile's coefficients, `rpifreq` on its own mailbox client by default (`hw.rpifreq.mailbox=1`, 1 level at 2400 MHz with `force_turbo`), `rpiwdog` idle (`ticks_left` 0), `rpirng` registers its source, `rpigio` `attached`; Wi-Fi stays associated and `rp1fan` keeps its sensor (`sensor_ok` 1, speed 0 below its 50 °C trip) **[M]**.
- `nm -u` of each `.ko` lists only kernel symbols **[M]**. `rpifreq` and `rpipower` import `bcm2835_firmware_property`, which GENERIC exports **[M]**.
- The common files (`rpisoc_board.c`, `rpisoc_detect.c`) are compiled into each module, but their symbols stay local to it: the only global symbols two modules share are the linker set bounds (`__start_set_*`, `__stop_set_*`) that every module has **[M]**. Loading several `rpi*` modules together therefore has no symbol clash to fear; the kernel linker accepts `rpifreq` and `rpitemp` side by side on the Pi 5 **[M]**.
- Every module that compiles `rpisoc_detect.c` lists `ofw_bus_if.h` in its `SRCS`, because that file includes `dev/ofw/ofw_bus_subr.h`.
