<h1 align="center">freebsd-rpi-soc</h1>

<p align="center">The Broadcom SoC functions of Raspberry Pi boards that FreeBSD leaves without a driver: temperature sensor, power domains and, on the Pi 5, CPU frequency, watchdog and hardware RNG. <b>All five modules build and are installed on all three boards; every phase has run on the board it applies to.</b></p>

<p align="center">
  <img alt="FreeBSD 15.1 arm64" src="https://img.shields.io/badge/FreeBSD-15.1%20arm64-AB2B28?style=flat-square&labelColor=1f2328&logo=freebsd&logoColor=white">
  <img alt="Raspberry Pi 4 Model B, 5 Model B and Zero 2 W" src="https://img.shields.io/badge/Raspberry%20Pi-4%20B%20%C2%B7%205%20B%20%C2%B7%20Zero%202%20W-C51A4A?style=flat-square&labelColor=1f2328&logo=raspberrypi&logoColor=white">
  <img alt="Status: tested on all three boards" src="https://img.shields.io/badge/status-tested%20on%20all%203%20boards-1A7F37?style=flat-square&labelColor=1f2328">
  <img alt="Host test coverage 100%" src="https://img.shields.io/badge/host%20coverage-100%25-1A7F37?style=flat-square&labelColor=1f2328">
  <img alt="Licence BSD-2-Clause" src="https://img.shields.io/badge/licence-BSD--2--Clause-6E7781?style=flat-square&labelColor=1f2328">
</p>

FreeBSD 15.1 GENERIC covers most of the SoC on a Raspberry Pi 4 Model B and a Pi Zero 2 W. On a Pi 5 Model B, which starts through UEFI firmware, it covers almost none of it: the drivers exist but attach only from a device tree. This repository is to close the gaps with loadable modules, no kernel rebuild.

## State

Six modules are written: `rpitemp`, `rpifreq`, `rpiwdog`, `rpirng`, `rpipower` and `rpigio` (the last has been built and loaded on a Pi 5 as `gpio0` with `/dev/gpioc0`; a same-level store checked). The kernel-independent code passes its host tests with 100% line and branch coverage, and each test phase has a script in `tools/` with its own host tests. All five build as modules against 15.1-RELEASE-p7 arm64 GENERIC with `-Werror`, every symbol they import is in that kernel, and the five `.ko` files have the same SHA-256 on the Pi 4, the Zero 2 W and the Pi 5 for one commit. `make install` has run on all three boards.

Run on the Pi 5 (phases 0 to 3):

- `rpitemp` beside `rp1fan`: 1000 sample pairs, mean difference +0.18 °C, largest 2.3 °C, 20 of 20 load and unload cycles, fan running.
- `rpifreq`: through its own mailbox client, on by default on the Pi 5, it sets and reads back all 10 levels from 1500 to 2400 MHz (10 of 10), and `powerd(8)` moved the clock from 1500 to 2400 MHz under load. With `force_turbo=1` in `config.txt` the firmware reports one level, 2400 MHz. The read-back is the firmware's reported value; the real clock is backed only by a coarse benchmark (about 1.6 times faster at 2400 than at 1500 MHz).
- `rpirng`: listed as a random(4) source, 10 of 10 checks, source gone after unload.
- `rpiwdog`: `watchdogd -t 8` arms and disarms the timer, 11 of 11; stopping `watchdogd` while armed reset the board, 2 of 2.
- `rpipower` loads and attaches nothing on the Pi 5, by design.

Run on the Zero 2 W: `rpitemp` (phase 4, 20 of 20 cycles, within 1.5 °C of the firmware's reading over 1380 samples) and `rpipower` (phase 5): 9 of 9 domains, 20 of 20 load and unload cycles with states unchanged. The firmware ignores a switch request for 6 of the 6 ids tried among 2 and 4 to 8, so those domains cannot be switched; details in [docs/modules.md](docs/modules.md).

On the Pi 4, `rpitemp` agrees with the firmware's temperature within about 2 °C over 1000 samples (the sensor's own read-to-read spread is up to 2.5 °C) and `rpipower` attaches with 10 domains (ids 0 to 9), states unchanged over 20 of 20 load and unload cycles; the firmware switches `id9` and ignores a switch of `uart1`, `i2c0`, `i2c1`, `i2c2`, `spi` and `ccp2tx`. Details in [docs/modules.md](docs/modules.md). The table below shows what stock GENERIC does.

| Function | Pi 4 | Zero 2 W | Pi 3 B | Pi 5 |
| --- | --- | --- | --- | --- |
| CPU frequency (`powerd(8)`) | works | works | works | missing |
| watchdog | works | works | works | missing |
| hardware RNG | works | works | works | missing |
| temperature | through the firmware; the sensor itself has no driver | through the firmware; `rpitemp` reads the sensor | through the firmware; `rpitemp` reads the sensor | no system sensor |
| GPIO lines `WL_ON`, `BT_ON` (GIO bank 0) | not used | not used | not used | missing (`rpigio` loads; a same-level store on `WL_ON` checked, a level change not tried) |
| power domains | `rpipower` reads them and switches `id9`; the firmware refuses the others tried | `rpipower` reads them; the firmware refuses some switches | `rpipower` reads them and switches `id9`; the firmware refuses `i2c0` | `rpipower` does not attach |

The Pi 5 column is where the work is; `rpifreq`, `rpiwdog` and `rpirng` fill its gaps when loaded, and `rpigio` is written for the GIO bank. On the other boards the missing drivers change little for a user today: the temperature is already readable, and nothing in FreeBSD asks for the power domains yet, so `rpipower` only shows and switches them by sysctl.

## Modules

| Module | Boards | Gives |
| --- | --- | --- |
| `rpitemp` | Pi 5, Pi 4, Zero 2 W, Pi 3 B | `hw.rpitemp.temperature`; on the Pi 5 also `dev.cpu.0.temperature` |
| `rpifreq` | Pi 5 | cpufreq(4): `dev.cpu.0.freq`, its levels, `powerd(8)` |
| `rpiwdog` | Pi 5 | watchdog(9) for `watchdogd(8)`, timeouts up to 15.99 s; `hw.rpiwdog.ticks_left` |
| `rpirng` | Pi 5 | a random(4) source |
| `rpigio` | Pi 5 | gpio(4) on GIO bank 0: `WL_ON` (pin 28) and `BT_ON` (pin 29) through `gpiobus` and `/dev/gpiocN`, settable only if the direction word shows them as outputs (on the Pi 5 `BT_ON` is an input at boot); `PWR_GPIO` (20) read-only; checked stores, read-only if the unverified layout does not match; `dev.gpio.N.state`. Loaded on a Pi 5 (read-only run); no store tried yet |
| `rpipower` | Pi 4, Zero 2 W, Pi 3 B | `dev.rpipower.0.domain.*`: power domain state; switching only with `hw.rpipower.allow_control=1`; ids 9 and 10 as `id9`/`id10` on the Zero 2 W, `id9` on the Pi 4 and Pi 3 B |

Each module has a manual page in `man/`.

```sh
make test        # host tests of the C code and the tools/ scripts, any machine with a C compiler, gcov and a POSIX sh
make coverage    # fails below 98% lines or branches per file
make kcheck      # compile the _KERNEL branches against a FreeBSD sys/ tree (SYSDIR=/usr/src/sys by default)
make modules     # on FreeBSD 15.1 with kernel sources in /usr/src/sys
make install     # .ko to /boot/modules, man pages to /usr/share/man/man4 (DESTDIR honoured); make uninstall (reruns kldxref on /boot/modules, KLDXREF= to override)
make man-lint    # mandoc lint of man/*.4
make shellcheck  # shellcheck -x -s sh on tools/*.sh
make vcprop      # tools/vcprop: read-only firmware property probe through /dev/vcio (FreeBSD)
kldload ./driver/rpitemp/rpitemp.ko && sysctl hw.rpitemp
```

Patches for the FreeBSD tree that would let `rpiwdog` and `rpirng` reuse `bcmwd` and `bcmrng`: [patches/README.md](patches/README.md). Sysctls, attachment paths, the on-board test scripts and what is still unverified: [docs/modules.md](docs/modules.md). Measurement and sources: [docs/background.md](docs/background.md). Steps: [docs/plan.md](docs/plan.md).

## Licence

BSD-2-Clause, see [LICENSE](LICENSE).
