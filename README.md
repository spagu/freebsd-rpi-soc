> **This repository has moved.** The code is now in [`drivers/soc` of spagu/freebsd-rpi-drivers](https://github.com/spagu/freebsd-rpi-drivers/tree/main/drivers/soc). New work and releases happen there; this repository stays for its history.

<h1 align="center">freebsd-rpi-soc</h1>

<p align="center">FreeBSD kernel modules for the Broadcom SoC functions of Raspberry Pi boards that the stock system leaves without a driver: temperature sensor, power domains, random number generator, clock outputs, a second SPI bus, I2C slave, power chip readings, and on the Pi 5 also CPU frequency, watchdog and the Wi-Fi/Bluetooth power pins.</p>

<p align="center">
  <img alt="FreeBSD 15.1 arm64 and 15.2 armv7" src="https://img.shields.io/badge/FreeBSD-15.1%20arm64%20%C2%B7%2015.2%20armv7-AB2B28?style=flat-square&labelColor=1f2328&logo=freebsd&logoColor=white">
  <img alt="Raspberry Pi 2 Model B v1.1, 3 Model B, 4 Model B, 5 Model B and Zero 2 W" src="https://img.shields.io/badge/Raspberry%20Pi-2%20B%20v1.1%20%C2%B7%203%20B%20%C2%B7%204%20B%20%C2%B7%205%20B%20%C2%B7%20Zero%202%20W-C51A4A?style=flat-square&labelColor=1f2328&logo=raspberrypi&logoColor=white">
  <img alt="Release 0.2.0" src="https://img.shields.io/badge/release-0.2.0-1A7F37?style=flat-square&labelColor=1f2328">
  <img alt="Host test coverage 100%" src="https://img.shields.io/badge/host%20coverage-100%25-1A7F37?style=flat-square&labelColor=1f2328">
  <img alt="Licence BSD-2-Clause" src="https://img.shields.io/badge/licence-BSD--2--Clause-6E7781?style=flat-square&labelColor=1f2328">
</p>

The modules load into the stock GENERIC kernel; no kernel rebuild is needed. The Pi 5 gains the most: it starts through UEFI firmware, and the drivers FreeBSD has for this hardware attach only from a device tree.

## What works where

| Module | Function | Pi 5 | Pi 4 | Zero 2 W | Pi 3 B | Pi 2 B v1.1 |
| --- | --- | --- | --- | --- | --- | --- |
| `rpitemp` | SoC temperature | works | works | works | works | works |
| `rpifreq` | CPU frequency, `powerd(8)` | works | stock driver | stock driver | stock driver | stock driver |
| `rpiwdog` | watchdog, `watchdogd(8)` | works | stock driver | stock driver | stock driver | stock driver |
| `rpirng` | hardware random numbers | works | works | works | works | works |
| `rpigio` | Wi-Fi and Bluetooth power pins | works | n/a | n/a | n/a | n/a |
| `rpipower` | power domains, under-voltage flags | n/a | works, no flags | works | works | works |
| `rpiclk` | clock output on a header pin | n/a | works | works | works | works |
| `rpiauxspi` | second SPI bus (SPI1) | n/a | works | works | works | works |
| `rpibscs` | the board as an I2C slave | n/a | works | works | works | works |
| `rpipmic` | PMIC temperature and ADC | n/a | not tested with a PMIC bus | n/a | n/a | n/a |

On the Pi 4, Zero 2 W and Pi 3 B the stock `bcm2835_rng` driver reads the hardware generator, but the kernel does not use its data ([why, and a patch](docs/modules.md#the-stock-rng-driver-feeds-nothing)). Loading `rpirng` turns it on.

The stock PWM driver (`bcm283x_pwm`) works on the Zero 2 W, Pi 3 B and Pi 2 B after `dtoverlay=pwm`. On the Pi 4 it runs at 1.5 times the frequency asked for. On the Pi 3 B, unloading it after a sound has played on the 3.5 mm jack silences the jack until the next restart ([details and patches](docs/modules.md#pwm-on-the-header-with-the-stock-driver)).

## Install

A [binary package](#install-from-the-freebsd-rpi-package-repository) is available. To build on the board instead, with the kernel sources in `/usr/src/sys`:

```sh
make modules
make install                 # .ko to /boot/modules, manual pages to /usr/share/man/man4
kldload rpitemp
sysctl hw.rpitemp.temperature
sysrc kld_list+=rpitemp      # load at every boot
```

On armv7 `make modules` leaves out the modules that are for the Pi 5 only. For a single module use `cd driver/rpitemp && make SYSDIR=/usr/src/sys && make install`; this does not install the manual page. Rebuild after an upgrade to another FreeBSD release.

## Modules

Each module has a manual page (`man rpitemp`).

| Module | Gives |
| --- | --- |
| `rpitemp` | `hw.rpitemp.temperature`; on the Pi 5 also `dev.cpu.0.temperature` |
| `rpifreq` | cpufreq(4): `dev.cpu.0.freq` and its levels, 1500 to 2400 MHz. With `force_turbo=1` in `config.txt` there is one level, 2400 MHz; without it a Pi 5 stays at 1500 MHz until `rpifreq` and `powerd(8)` run. `dev.rpifreq.0.throttled.*` (under-voltage and throttling flags), `.pmic.*` (temperature, rail voltages and currents) and `.board.*` (serial number, MAC address, revision, customer OTP) come from the firmware |
| `rpiwdog` | watchdog(9), timeouts up to 8.59 s: run `watchdogd -t 8` |
| `rpirng` | a random(4) source; `hw.rpirng.mode` says whether the module or the stock driver reads the hardware. Load it from `kld_list`, not from `loader.conf` |
| `rpigio` | gpio(4) with `WL_ON` (pin 28) and `BT_ON` (pin 29) as outputs; writes only with the loader tunable `hw.rpigio.write=1` |
| `rpipower` | `dev.rpipower.0.domain.*`: state of the power domains; switching only with the loader tunable `hw.rpipower.allow_control=1`, and the firmware refuses most domains. `dev.rpipower.0.throttled.*`: under-voltage, frequency cap, throttling and temperature limit, now and since boot; the Pi 4 firmware does not provide them |
| `rpiclk` | `dev.rpiclk.0.gp0` to `gp2` with `.source`, `.mash`, `.rate`, `.enable`; writes only with the loader tunable `hw.rpiclk.allow_control=1` |
| `rpiauxspi` | spibus(4) on SPI1 and SPI2. Set the pins to `alt4` first (`sysctl dev.gpio.0.pin.21.function=alt4`, the same for 18 to 20). For `/dev/spigen*` on SPI1 run `make overlays install-overlays` and add `dtoverlay=rpi-spi1-spigen` to `config.txt` for chip select 0, or `dtoverlay=rpi-spi1-spigen3` for chip selects 0, 1 and 2 (GPIO18, 17 and 16). Both overlays take the I2S pins |
| `rpibscs` | `/dev/rpibscs0`: read what the I2C master wrote, write what it reads. Off until `hw.rpibscs.enable=1` |
| `rpipmic` | `dev.rpipmic.0.{temperature,tempRaw,an0,an1}`, read only. Off until `hw.rpipmic.enable=1`; needs an I2C controller enabled in `config.txt` |

`hw.rpitemp.raw` is the register word of the last temperature read, so it is 0 after a load until the temperature is read once.

A clock on GPIO4 (header pin 7), with nothing connected that drives the pin:

```sh
kenv hw.rpiclk.allow_control=1 && kldload rpiclk
sysctl dev.gpio.0.pin.4.function=alt0
sysctl dev.rpiclk.0.gp0.source=osc
sysctl dev.rpiclk.0.gp0.rate=100000
sysctl dev.rpiclk.0.gp0.enable=1
```

## Tools

| Command | What it does |
| --- | --- |
| `make vcprop` | `tools/vcprop`: asks the firmware, read only, for the board serial number, MAC address, revision and customer OTP, and sends read-only commands such as `vcprop gencmd get_throttled`. `vcprop -l` lists the tags. The Pi 4 firmware does not answer `gencmd` |
| `make gpiocount` | `tools/gpiocount`: frequency and duty cycle of a pin without a scope: `gpiocount -s 4` |
| `make wdograte` | `tools/wdograte`: rate of the watchdog countdown |
| `make efitime` | `tools/efitime`: reads the Pi 5's real-time clock and shows it next to the system time |
| `make pciepeek pciedump` | `tools/pciedump`: link state, speed and address windows of the Pi 5's PCIe controllers, read only. Load `tools/pciepeek/pciepeek.ko` first. For developers, not installed |
| `tools/clk-pin.sh`, `pwm-check.sh`, `auxspi-loop.sh`, `bscs-loop.sh`, `rtc-check.sh`, `nvme-check.sh`, `gencmd-check.sh`, `wlon-cycle.sh` | tests on the board; `-n` prints the commands only ([list](docs/modules.md#on-board-test-scripts)) |

## Development

```sh
make test        # host tests, any machine with a C compiler, gcov and a POSIX sh
make coverage    # fails below 98% lines or branches per file
make kcheck      # compiles the _KERNEL branches against a FreeBSD sys/ tree (SYSDIR=/usr/src/sys)
make man-lint
make shellcheck
```

Measurements, sysctls and open points per module: [docs/modules.md](docs/modules.md). Hardware facts and their sources: [docs/background.md](docs/background.md). Plan: [docs/plan.md](docs/plan.md). Patches for the FreeBSD tree, among them fixes for the stock PWM clock and RNG drivers: [patches/README.md](patches/README.md).

## Install from the freebsd-rpi package repository

The modules of this repository are also built as the package `freebsd-rpi-soc-kmod` in the signed pkg repository of [freebsd-rpi](https://github.com/spagu/freebsd-rpi), for `FreeBSD:15:aarch64` (`kmods_<minor>` per FreeBSD minor release). On a freebsd-rpi image the repository is already configured; update the drivers with:

```sh
freebsd-rpi-update -n    # dry run
freebsd-rpi-update       # upgrade, kldxref, names loaded modules that need a reload
```

On another system, copy `freebsd-rpi.conf` and the public key from the freebsd-rpi repository (`files/pkg/`, `files/keys/`; see docs/BUILD.md there), then `pkg install freebsd-rpi-soc-kmod`. The package kernel must match the release the modules were built for.

## Licence

BSD-2-Clause, see [LICENSE](LICENSE).
