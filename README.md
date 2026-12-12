<h1 align="center">freebsd-rpi-soc</h1>

<p align="center">The Broadcom SoC functions of Raspberry Pi boards that FreeBSD leaves without a driver: temperature sensor, power domains, GPCLK outputs, aux SPI, I2C slave and PMIC readings, and, on the Pi 5, CPU frequency, watchdog, hardware RNG and the GIO pins. <b>Ten modules; the first five have run on every board they apply to, the newer five are at different stages (see State).</b></p>

<p align="center">
  <img alt="FreeBSD 15.1 arm64" src="https://img.shields.io/badge/FreeBSD-15.1%20arm64-AB2B28?style=flat-square&labelColor=1f2328&logo=freebsd&logoColor=white">
  <img alt="Raspberry Pi 3 Model B, 4 Model B, 5 Model B and Zero 2 W" src="https://img.shields.io/badge/Raspberry%20Pi-3%20B%20%C2%B7%204%20B%20%C2%B7%205%20B%20%C2%B7%20Zero%202%20W-C51A4A?style=flat-square&labelColor=1f2328&logo=raspberrypi&logoColor=white">
  <img alt="Release 0.1.0" src="https://img.shields.io/badge/release-0.1.0-1A7F37?style=flat-square&labelColor=1f2328">
  <img alt="Status: per module, see State" src="https://img.shields.io/badge/status-per%20module%2C%20see%20State-9A6700?style=flat-square&labelColor=1f2328">
  <img alt="Host test coverage 100%" src="https://img.shields.io/badge/host%20coverage-100%25-1A7F37?style=flat-square&labelColor=1f2328">
  <img alt="Licence BSD-2-Clause" src="https://img.shields.io/badge/licence-BSD--2--Clause-6E7781?style=flat-square&labelColor=1f2328">
</p>

FreeBSD 15.1 GENERIC covers most of the SoC on a Raspberry Pi 4 Model B and a Pi Zero 2 W. On a Pi 5 Model B, which starts through UEFI firmware, it covers almost none of it: the drivers exist but attach only from a device tree. This repository is to close the gaps with loadable modules, no kernel rebuild.

## State

Ten modules are written: `rpitemp`, `rpifreq`, `rpiwdog`, `rpirng`, `rpipower`, `rpigio`, `rpiclk`, `rpibscs`, `rpiauxspi` and `rpipmic`. The first five build, install and run as described below; `rpigio` runs on the Pi 5 in check and use mode. The other four are for the Pi 3 B, Zero 2 W and Pi 4 (`rpipmic`: Pi 4 only). All ten build on the Pi 3 B with `-Werror`, and every symbol they import is in the kernel. Their board state differs:
- `rpiclk` (GPCLK0-2) has run on the Pi 3 B: reads, refusals, GP0 start and stop, 20 of 20 load cycles. On the Pi 4 it loads read-only, refuses writes, and passed 20 of 20 cycles. The output on a pin, counted by the board itself over a jumper wire (`tools/gpiocount`), is not measured yet.
- `rpipmic` (read-only PMIC temperature and ADC codes over I2C, off by default) has loaded on the Pi 3 B, 20 of 20 cycles, and attaches nothing there by design. On the Pi 4 it loads and attaches nothing (no I2C controller there, 20 of 20 cycles). Reading the PMIC needs an I2C controller enabled in `config.txt`.
- `rpibscs` (BSC/SPI slave as an I2C peripheral) loads and unloads read-only on the Pi 4 (20 of 20 cycles), the transfer paths are not run; `rpiauxspi` (aux SPI1 and SPI2 as spibus(4)) has only been built. Their bench runs need a second board or a loop-back wire (`tools/auxspi-loop.sh`).

Details are in [docs/modules.md](docs/modules.md). The kernel-independent code passes its host tests with 100% line and branch coverage, and each test phase has a script in `tools/` with its own host tests. The first five build as modules against 15.1-RELEASE-p7 arm64 GENERIC with `-Werror`, every symbol they import is in that kernel, and the five `.ko` files have the same SHA-256 on the Pi 4, the Zero 2 W and the Pi 5 for one commit. `make install` has run on all three boards.

Run on the Pi 5 (phases 0 to 3):

- `rpitemp` beside `rp1fan`: 1000 sample pairs, mean difference +0.18 °C, largest 2.3 °C, 20 of 20 load and unload cycles, fan running.
- `rpifreq`: through its own mailbox client, on by default on the Pi 5, it sets and reads back all 10 levels from 1500 to 2400 MHz (10 of 10), and `powerd(8)` moved the clock from 1500 to 2400 MHz under load. With `force_turbo=1` in `config.txt` the firmware reports one level, 2400 MHz. The read-back is the firmware's reported value; the real clock is backed only by a coarse benchmark (about 1.6 times faster at 2400 than at 1500 MHz).
- `rpirng`: listed as a random(4) source, 10 of 10 checks, source gone after unload.
- `rpiwdog`: `watchdogd -t 8` arms and disarms the timer, 11 of 11; stopping `watchdogd` while armed reset the board, 2 of 2.
- `rpipower` loads and attaches nothing on the Pi 5, by design.

Run on the Zero 2 W: `rpitemp` (phase 4, 20 of 20 cycles, within 1.5 °C of the firmware's reading over 1380 samples) and `rpipower` (phase 5): 9 of 9 domains, 20 of 20 load and unload cycles with states unchanged. The firmware ignores a switch request for 6 of the 6 ids tried among 2 and 4 to 8, so those domains cannot be switched; details in [docs/modules.md](docs/modules.md).

Run on the Pi 2 Model B v1.1 (32-bit, FreeBSD 15.2 armv7): `make modules` builds the six modules that are not Pi 5 only; `rpitemp` (within 1.2 °C of the firmware over 1000 samples), `rpipower` (9 domains, read only), `rpiclk`, `rpibscs`, `rpiauxspi` and `rpipmic` load and unload 20 of 20. The armv7 GENERIC kernel leaves the hardware RNG without a driver; see [docs/modules.md](docs/modules.md).

On the Pi 4, `rpitemp` agrees with the firmware's temperature within about 2 °C over 1000 samples (the sensor's own read-to-read spread is up to 2.5 °C) and `rpipower` attaches with 10 domains (ids 0 to 9), states unchanged over 20 of 20 load and unload cycles; the firmware switches `id9` and ignores a switch of `uart1`, `i2c0`, `i2c1`, `i2c2`, `spi` and `ccp2tx`. Details in [docs/modules.md](docs/modules.md). The table below shows what stock GENERIC does.

| Function | Pi 4 | Zero 2 W | Pi 3 B | Pi 5 |
| --- | --- | --- | --- | --- |
| CPU frequency (`powerd(8)`) | works | works | works | missing |
| watchdog | works | works | works | missing |
| hardware RNG | works | works | works | missing |
| temperature | through the firmware (`dev.cpu.0.temperature`, `hw.cpufreq.temperature`); the sensor itself has no driver | through the firmware; `rpitemp` reads the sensor | through the firmware; `rpitemp` reads the sensor | no system sensor |
| power domains | `rpipower` reads them and switches `id9`; the firmware refuses the others tried | `rpipower` reads them; the firmware refuses some switches | `rpipower` reads them and switches `id9`; the firmware refuses `i2c0` | `rpipower` does not attach |
| general-purpose clocks GPCLK0-2 | `rpiclk` loads read-only; the firmware runs no unit | missing (`rpiclk` written, not run yet) | `rpiclk` runs; pin output not measured | not covered |
| aux SPI1/SPI2 | missing (`rpiauxspi` written, not run yet) | missing (`rpiauxspi` written, not run yet) | missing (`rpiauxspi` builds, not run yet) | not covered |
| PMIC temperature and ADC codes over I2C | missing (`rpipmic` written, not run yet; needs an I2C controller enabled in `config.txt`) | not covered | not covered | not covered |
| I2C slave (BSC/SPI slave block) | missing (`rpibscs` loads read-only, transfers not run) | missing (`rpibscs` written, not run yet) | missing (`rpibscs` builds, not run yet) | no such block |

The Pi 5 column is where the work is; `rpifreq`, `rpiwdog` and `rpirng` fill its gaps when loaded. On the other boards the missing drivers change little for a user today: the temperature is already readable, and nothing in FreeBSD asks for the power domains yet, so `rpipower` only shows and switches them by sysctl.

## Modules

| Module | Boards | Gives |
| --- | --- | --- |
| `rpitemp` | Pi 5, Pi 4, Zero 2 W, Pi 3 B, Pi 2 B v1.1 | `hw.rpitemp.temperature`; on the Pi 5 also `dev.cpu.0.temperature` |
| `rpifreq` | Pi 5 | cpufreq(4): `dev.cpu.0.freq`, its levels, `powerd(8)` |
| `rpiwdog` | Pi 5 | watchdog(9) for `watchdogd(8)`, timeouts up to 15.99 s; `hw.rpiwdog.ticks_left`, `hw.rpiwdog.sample` |
| `rpirng` | Pi 5 | a random(4) source |
| `rpigio` | Pi 5 | gpio(4) for GIO bank 0: `WL_ON` (28) and `BT_ON` (29) as `/dev/gpiocN` outputs; BT_ON is switched to output on first use; stores only with `hw.rpigio.write=1` |
| `rpiclk` | Pi 4, Zero 2 W, Pi 3 B, Pi 2 B v1.1 | `dev.rpiclk.0.gp0` to `gp2` `.{source,mash,rate,enable}`: the general-purpose clocks GPCLK0-2 for a header pin; read only unless `hw.rpiclk.allow_control=1`; maps only the six GP registers, beside `bcm2835_clkman`; pin functions are set with `dev.gpio.N.pin.P.function`; run on the Pi 3 B, read-only on the Pi 4, pin output not measured |
| `rpibscs` | Pi 4, Zero 2 W, Pi 3 B, Pi 2 B v1.1 | `/dev/rpibscs0`: the board as an I2C slave (7-bit address, read = bytes the master wrote, write = bytes the master reads); off until `hw.rpibscs.enable=1`; never changes pin functions; built on the Pi 3 B, not run yet |
| `rpiauxspi` | Pi 4, Zero 2 W, Pi 3 B, Pi 2 B v1.1 | spibus(4) for the auxiliary SPI1 and SPI2 (3 chip selects each, modes 0 to 3, polled); the pins must already be on alt4; shares `AUX_ENABLES` with the mini UART and sets only its own bit; `hw.rpiauxspi.coreHz` overrides the clock rate the divider assumes; built on the Pi 3 B, not run yet |
| `rpipmic` | Pi 4 | `dev.rpipmic.0.{temperature,tempRaw,an0,an1}`: the MxL7704 PMIC's temperature and two ADC codes over `iicbus(4)`, address 0x2D; read-only (only the register numbers 0x1B to 0x1D are sent); off until `hw.rpipmic.enable=1`; `hw.rpipmic.addr` and `hw.rpipmic.bus` override the address and name the bus; needs an I2C controller enabled in `config.txt`, which the module does not do; loads on the Pi 3 B and Pi 4 (attaches nothing without an I2C controller); PMIC not read yet |
| `rpipower` | Pi 4, Zero 2 W, Pi 3 B, Pi 2 B v1.1 | `dev.rpipower.0.throttled.*`: firmware `get_throttled` flags (under-voltage, frequency cap, throttled, soft temperature limit; **[M]** on the Pi 3 B, none on the Pi 4 firmware **[M]**); `dev.rpipower.0.domain.*`: power domain state; switching only with `hw.rpipower.allow_control=1`; ids 9 and 10 as `id9`/`id10` on the Zero 2 W, `id9` on the Pi 4 and Pi 3 B |

Each module has a manual page in `man/`.

```sh
make test        # host tests of the C code and the tools/ scripts, any machine with a C compiler, gcov and a POSIX sh
make coverage    # fails below 98% lines or branches per file
make kcheck      # compile the _KERNEL branches against a FreeBSD sys/ tree (SYSDIR=/usr/src/sys by default)
make modules     # on FreeBSD 15.1 or later with kernel sources in /usr/src/sys; on armv7 without the Pi 5 modules
make install     # .ko to /boot/modules, man pages to /usr/share/man/man4 (DESTDIR honoured); make uninstall (reruns kldxref on /boot/modules, KLDXREF= to override)
make gpiocount   # tools/gpiocount: edge frequency and duty of a jumper-wired input pin through the stock gpioc(4) events, no scope or counter needed (FreeBSD)
make wdograte    # tools/wdograte: WDOG countdown rate (ticks/s) from a "ticks ns" sysctl such as hw.rpiwdog.sample; make wdogpeek builds the test-only read-only module for boards where bcmwd holds the block (FreeBSD)
make man-lint    # mandoc lint of man/*.4
make shellcheck  # shellcheck -x -s sh on tools/*.sh
make vcprop      # tools/vcprop: read-only firmware property probe through /dev/vcio (FreeBSD); also board serial, MAC, model, revision and customer OTP, and `vcprop gencmd <command>` (read-only firmware commands such as `get_throttled`, `pmic_read_adc`, `measure_temp pmic` over tag `0x00030080`: answers on the Pi 3 B **[M]**, `EIO` on the current Pi 4 firmware **[M]**)
kldload ./driver/rpitemp/rpitemp.ko && sysctl hw.rpitemp
```

Bench scripts for the owner at the board, written and host-tested but not run on a board yet: `tools/clk-pin.sh -j PIN` (`rpiclk` GPCLK0 on GPIO4, counted over a jumper wire), `tools/auxspi-loop.sh` (`rpiauxspi` loop-back), `tools/pwm-check.sh -j PIN` (stock `bcm283x_pwm`, frequency and duty counted over a jumper wire), `tools/rtc-check.sh` (Pi 5 RTC through `efirtc` and the power button), `tools/nvme-check.sh` (Pi 5 NVMe on a PCIe HAT, read only). Each takes `-n` to print its commands; see [docs/modules.md](docs/modules.md#on-board-test-scripts).

Testing without a scope or a counter: fit one jumper wire from the output pin under test (GPIO4 for `clk-pin.sh`, the PWM pin for `pwm-check.sh`) to a free GPIO input of the same board and pass that pin with `-j`. `tools/gpiocount` counts the edges through the stock `gpioc(4)` event interface and the scripts compare the result with the driver's own figures. Which input pin is free differs per board **[U]**: read `gpioctl -l` on the board first. The measurement is limited by the interrupt rate **[U]**, so the scripts run at a few kHz.

To build and install one module, for example `rpitemp`, on FreeBSD 15.1 with kernel sources in `/usr/src/sys`:

```sh
cd driver/rpitemp && make SYSDIR=/usr/src/sys && make install   # .ko to /boot/modules; no man page
sysrc kld_list+=rpitemp                                         # load at every boot
```

The per-module `make install` copies only the `.ko`. The man pages are installed by the top-level `make install`, or copy `man/rpitemp.4` by hand.

`hw.rpitemp.raw` is the register word of the last read of `hw.rpitemp.temperature` (or `dev.cpu.0.temperature`). The driver reads the sensor only when one of them is read, so `raw` is 0 after a load until then, and `sysctl hw.rpitemp` may print `raw` before it reads the temperature. A 0 there with a valid temperature is not a fault; read the temperature first, then `raw`.

Rebuild the modules (`make clean && make modules && make install`) when the kernel changes in a way that matters to a module: an upgrade to a new release or a branch with a different kernel. The modules were built and run only against 15.1-RELEASE-p7, so a patch-level `freebsd-update` was not tested here. If `kldload` fails with an unresolved symbol or a version message after an update, rebuild.

Patches for the FreeBSD tree that would let `rpiwdog` and `rpirng` reuse `bcmwd` and `bcmrng`: [patches/README.md](patches/README.md). Sysctls, attachment paths, the on-board test scripts and what is still unverified: [docs/modules.md](docs/modules.md). Measurement and sources: [docs/background.md](docs/background.md). Steps: [docs/plan.md](docs/plan.md).

## Install from the freebsd-rpi package repository

The modules of this repository are also built as the package `freebsd-rpi-soc-kmod` in the signed pkg repository of [freebsd-rpi](https://github.com/spagu/freebsd-rpi), for `FreeBSD:15:aarch64` (`kmods_<minor>` per FreeBSD minor release). On a freebsd-rpi image the repository is already configured; update the drivers, and only them, with:

```sh
freebsd-rpi-update -n    # dry run
freebsd-rpi-update       # upgrade, kldxref, names loaded modules that need a reload
```

On another system, copy `freebsd-rpi.conf` and the public key from the freebsd-rpi repository (`files/pkg/`, `files/keys/`; see docs/BUILD.md there), then `pkg install freebsd-rpi-soc-kmod`. The package kernel must match the release the modules were built for.

## Licence

BSD-2-Clause, see [LICENSE](LICENSE).
