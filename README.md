<h1 align="center">freebsd-rpi-soc</h1>

<p align="center">The Broadcom SoC functions of Raspberry Pi boards that FreeBSD leaves without a driver: temperature sensor, power domains and, on the Pi 5, CPU frequency, watchdog and hardware RNG. <b>Code, host tests and on-board test scripts written; only the temperature sensor has run on a board.</b></p>

<p align="center">
  <img alt="FreeBSD 15.1 arm64" src="https://img.shields.io/badge/FreeBSD-15.1%20arm64-AB2B28?style=flat-square&labelColor=1f2328&logo=freebsd&logoColor=white">
  <img alt="Raspberry Pi 4 Model B, 5 Model B and Zero 2 W" src="https://img.shields.io/badge/Raspberry%20Pi-4%20B%20%C2%B7%205%20B%20%C2%B7%20Zero%202%20W-C51A4A?style=flat-square&labelColor=1f2328&logo=raspberrypi&logoColor=white">
  <img alt="Status: code written, untested on boards" src="https://img.shields.io/badge/status-untested%20on%20boards-9A6700?style=flat-square&labelColor=1f2328">
  <img alt="Host test coverage 100%" src="https://img.shields.io/badge/host%20coverage-100%25-1A7F37?style=flat-square&labelColor=1f2328">
  <img alt="Licence BSD-2-Clause" src="https://img.shields.io/badge/licence-BSD--2--Clause-6E7781?style=flat-square&labelColor=1f2328">
</p>

FreeBSD 15.1 GENERIC covers most of the SoC on a Raspberry Pi 4 Model B and a Pi Zero 2 W. On a Pi 5 Model B, which starts through UEFI firmware, it covers almost none of it: the drivers exist but attach only from a device tree. This repository is to close the gaps with loadable modules, no kernel rebuild.

## State

Five modules are written: `rpitemp`, `rpifreq`, `rpiwdog`, `rpirng` and `rpipower`. The kernel-independent code passes its host tests with 100% line and branch coverage, and each test phase has a script in `tools/` with its own host tests. The first four build as modules against 15.1-RELEASE-p7 arm64 GENERIC without warnings, and every symbol they import is in that kernel. `rpitemp` has been loaded on a Zero 2 W: 20 of 20 load and unload cycles, readings within 1.5 °C of the firmware's over 1380 samples. No other module has been loaded yet, so the table below still shows what stock GENERIC does.

| Function | Pi 4 | Zero 2 W | Pi 5 |
| --- | --- | --- | --- |
| CPU frequency (`powerd(8)`) | works | works | missing |
| watchdog | works | works | missing |
| hardware RNG | works | works | missing |
| temperature | through the firmware; the sensor itself has no driver | through the firmware; `rpitemp` reads the sensor | no system sensor |
| power domains | `rpipower` written, not yet run | `rpipower` written, not yet run | not looked at |

The Pi 5 column is where the work is. On the other two boards the missing drivers change little for a user today: the temperature is already readable, and nothing in FreeBSD asks for the power domains yet, so `rpipower` only shows and switches them by sysctl.

## Modules

| Module | Boards | Gives |
| --- | --- | --- |
| `rpitemp` | Pi 5, Pi 4, Zero 2 W | `hw.rpitemp.temperature`; on the Pi 5 also `dev.cpu.0.temperature` |
| `rpifreq` | Pi 5 | cpufreq(4): `dev.cpu.0.freq`, its levels, `powerd(8)` |
| `rpiwdog` | Pi 5 | watchdog(9) for `watchdogd(8)`, timeouts up to 15.99 s |
| `rpirng` | Pi 5 | a random(4) source |
| `rpipower` | Pi 4, Zero 2 W | `dev.rpipower.0.domain.*`: power domain state; switching only with `hw.rpipower.allow_control=1` |

Each module has a manual page in `man/`.

```sh
make test        # host tests of the C code and the tools/ scripts, any machine with a C compiler, gcov and a POSIX sh
make coverage    # fails below 98% lines or branches per file
make kcheck      # compile the _KERNEL branches against a FreeBSD sys/ tree (SYSDIR=/usr/src/sys by default)
make modules     # on FreeBSD 15.1 with kernel sources in /usr/src/sys
make install     # .ko to /boot/modules, man pages to /usr/share/man/man4 (DESTDIR honoured); make uninstall (reruns kldxref on /boot/modules, KLDXREF= to override)
make man-lint    # mandoc lint of man/*.4
make shellcheck  # shellcheck -x -s sh on tools/*.sh
kldload ./driver/rpitemp/rpitemp.ko && sysctl hw.rpitemp
```

Patches for the FreeBSD tree that would let `rpiwdog` and `rpirng` reuse `bcmwd` and `bcmrng`: [patches/README.md](patches/README.md). Sysctls, attachment paths, the on-board test scripts and what is still unverified: [docs/modules.md](docs/modules.md). Measurement and sources: [docs/background.md](docs/background.md). Steps: [docs/plan.md](docs/plan.md).

## Licence

BSD-2-Clause, see [LICENSE](LICENSE).
