<h1 align="center">freebsd-rpi-soc</h1>

<p align="center">The Broadcom SoC functions of Raspberry Pi boards that FreeBSD leaves without a driver: temperature sensor, power domains and, on the Pi 5, CPU frequency, watchdog and hardware RNG. <b>Plan only; no code yet.</b></p>

<p align="center">
  <img alt="FreeBSD 15.1 arm64" src="https://img.shields.io/badge/FreeBSD-15.1%20arm64-AB2B28?style=flat-square&labelColor=1f2328&logo=freebsd&logoColor=white">
  <img alt="Raspberry Pi 4 Model B, 5 Model B and Zero 2 W" src="https://img.shields.io/badge/Raspberry%20Pi-4%20B%20%C2%B7%205%20B%20%C2%B7%20Zero%202%20W-C51A4A?style=flat-square&labelColor=1f2328&logo=raspberrypi&logoColor=white">
  <img alt="Status: plan only, no code" src="https://img.shields.io/badge/status-plan%20only%2C%20no%20code-9A6700?style=flat-square&labelColor=1f2328">
  <img alt="Licence BSD-2-Clause" src="https://img.shields.io/badge/licence-BSD--2--Clause-6E7781?style=flat-square&labelColor=1f2328">
</p>

FreeBSD 15.1 GENERIC covers most of the SoC on a Raspberry Pi 4 Model B and a Pi Zero 2 W. On a Pi 5 Model B, which starts through UEFI firmware, it covers almost none of it: the drivers exist but attach only from a device tree. This repository is to close the gaps with loadable modules, no kernel rebuild.

## State

Nothing is built and nothing has run.

| Function | Pi 4 | Zero 2 W | Pi 5 |
| --- | --- | --- | --- |
| CPU frequency (`powerd(8)`) | works | works | missing |
| watchdog | works | works | missing |
| hardware RNG | works | works | missing |
| temperature | through the firmware; the sensor itself has no driver | the same | no system sensor |
| power domains | no driver | no driver | not looked at |

The Pi 5 column is where the work is. On the other two boards the missing drivers change little for a user today: the temperature is already readable, and nothing in FreeBSD asks for the power domains yet.

Measurement and sources: [docs/background.md](docs/background.md). Steps: [docs/plan.md](docs/plan.md).

## Licence

BSD-2-Clause, see [LICENSE](LICENSE).
