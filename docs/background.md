# Background

Marks: **[M]** measured on a board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it. Boards: Raspberry Pi 4 Model B, Pi Zero 2 W and Pi 5 Model B, FreeBSD 15.1-RELEASE-p7 arm64, GENERIC. The first two start from a device tree, the Pi 5 through UEFI firmware with ACPI. Sources: the FreeBSD 15.1 kernel tree (`sys/`).

## Pi 4 and Zero 2 W

Attached on both **[M]**: the firmware driver and its mailbox, `bcm2835_cpufreq`, the watchdog `bcmwd`, the RNG `bcmrng`, the clock manager, DMA, GPIO, the LED driver.

- CPU frequency levels: 600 and 1500 MHz on the Pi 4, 600 and 1000 MHz on the Zero 2 W **[M]**.
- Temperature: `dev.cpu.0.temperature` and `hw.cpufreq.temperature` answer on both **[M]**; the value comes from the firmware through the CPU frequency driver.

Device tree nodes with no driver **[M]**:

| Node | Pi 4 | Zero 2 W |
| --- | --- | --- |
| temperature sensor | `brcm,bcm2711-thermal` | `brcm,bcm2837-thermal` |
| power domains | `raspberrypi,bcm2835-power` | `raspberrypi,bcm2835-power` |
| firmware reset controller | `raspberrypi,firmware-reset` | not present |
| thermal zones | `thermal-zones` | `thermal-zones` |

No file under `sys/arm`, `sys/arm64` or `sys/dev` names either thermal string or the power string **[R]**.

## Pi 5

Nothing of the SoC's own functions attaches beyond the debug UART, the two SD controllers and one PCIe bridge **[M]**. Missing **[M]**: `dev.cpu.0.freq` (the CPU devices are plain ACPI CPUs with one idle state), a watchdog device, an RNG device, a temperature sysctl.

Why, as far as the sources say:

- Every driver in `sys/arm/broadcom/bcm2835/` is listed in `sys/conf/files.arm64` with `fdt` **[R]**; none has an ACPI attachment.
- `bcm2835_cpufreq.c` matches SoC names up to `brcm,bcm2711` **[R]**; the Pi 5's SoC is not in its table.
- `bcm2835_rng.c` matches `brcm,bcm2711-rng200` and `brcm,iproc-rng200` among others **[R]**; whether the Pi 5's RNG is the same block is **[U]** (check: the SoC's documentation and the sources of the board's UEFI firmware).
- `bcm2835_wdog.c` matches `brcm,bcm2835-pm-wdt` and `brcm,bcm2835-pm` **[R]**; whether the Pi 5's power-management block is the same is **[U]** (same check).

Known about the hardware: the SoC temperature can be read at physical address `0x107d542000`, register `0x200`; the fan module from the separate fan repository does so once a second on this board **[M]**, with the conversion in its `driver/rp1fan_reg.h` **[R]**. It publishes the value only under its own sysctl node.

Not explained: `/dev/vcio` exists on the Pi 5 **[M]** although the firmware driver that normally creates it is device-tree only **[R]**. Check: `devinfo -v` and `kldstat -v` for who owns it.

## Pi 5: RTC, wake alarm and power button

Where each fact comes from: **[R]** the Pi 5 UEFI firmware sources (worproject `rpi5-uefi`, its `edk2-platforms` branch `rpi5-dev`) and the FreeBSD 15.1 tree; **[M]** measured on the board; **[U]** open.

RTC:

- The firmware's runtime clock library (`RpiRtcLib`) implements GetTime, SetTime, GetWakeupTime and SetWakeupTime; it does not touch a register itself but asks the VideoCore firmware over the mailbox, tag `GET_RTC_REG` `0x00030087` and `SET_RTC_REG` `0x00038087`, with registers: time, alarm, alarm pending, alarm enable, battery charge voltage (with min and max), battery voltage **[R]**. Time is passed as epoch seconds, with the EFI time zone applied by the library **[R]**. So the host never needs to know the PMIC, I2C or the register layout; the path to the RTC sits behind the firmware **[R]**. The firmware project's own feature table lists the RTC as working (get and set time, wake alarm) **[R]**; that is the project's claim, not checked here.
- FreeBSD's `efirtc` (`sys/dev/efidev/efirtc.c`, listed in the kernel files as `optional efirt efirtc`) is the consumer: it attaches to an identify-created child and calls the EFI GetTime and SetTime runtime services **[R]**. It does not use GetWakeupTime or SetWakeupTime; the wake alarm has no FreeBSD consumer **[R]**.
- On the board **[M]**: `efirtc0` attaches and registers as a time-of-day clock with a resolution of 1 s, `machdep.disable_rtc_set` is 0 and the kernel logs no clock warning, so the kernel reads its time from GetTime at boot. Setting the system time writes the RTC: with the clock set one hour back, `tools/efitime` read the same time from the RTC 4 s and 10 s later. The RTC keeps running over a restart without a battery: set two days back, the kernel came up with that date and ntpd corrected it. Whether the time survives a power cycle is **[U]**; check: a battery on J5, then `tools/rtc-check.sh -w` and `-c`.

Power button:

- The FADT is hardware-reduced ACPI: every PM1 and GPE block is empty, no sleep control or status register; the flags set are WBINVD, the sleep-button flag and HW_REDUCED_ACPI, the power-button flag is clear **[R]**. With no PM1 block a fixed-hardware power button cannot be signalled, so the `ACPI_FPB` attachment of `acpi_button` has nothing to receive **[R]**.
- The DSDT has CPUs, the SoC and RP1 containers, the PL011 debug UART, the PCIe roots and the two SD controllers; no `PNP0C0C` or `PNP0C0E` device, no `_AEI` or GPIO interrupt resource, no generic event device (`ACPI0013`), no `_PRW` **[R]**. `acpi_button` matches only `PNP0C0C`, `ACPI_FPB`, `PNP0C0E`, `ACPI_FSB` **[R]**, so it does not attach on this firmware. On the board `devinfo` shows no button device **[M]**.
- Conclusion from the sources: under this firmware the power button is not exposed to the OS; the J2 button is handled by the VideoCore firmware and the PMIC **[U]** (no public schematic). `gpiokeys` is device-tree only **[R]**. Whether the firmware offers a mailbox or other event for a press, or the button is only a hardware power-on and power-off, is **[U]**: it needs a press with the board up (`tools/rtc-check.sh -b`).

## Pi 5: PCIe controllers

Register layout from the UEFI firmware sources **[R]**, values from `tools/pciedump` **[M]**.

| | Controller 1, external connector | Controller 2, RP1 |
| --- | --- | --- |
| Register block | `0x1000110000` | `0x1000120000` |
| Link | down, nothing fitted | up, 5 GT/s, x4 |
| Limit | 5 GT/s, x1 | 5 GT/s, x4 |
| Outbound window 0 | `0x1b00000000` to `0x1b3fffffff` | `0x1f00000000` to `0x1f3fffffff` |
| Outbound window 1 | `0x1800000000` to `0x1affffffff` | `0x1c00000000` to `0x1effffffff` |
| Inbound window | 64 GiB | 64 GiB |

- The limits of controller 1 agree with `pciconf -lvbc` **[M]**. Controller 2 has nothing to compare with: ACPI marks its root port as not present and offers RP1 as a plain container, so the kernel has no PCI bus there **[R]**.
- The firmware does not set up controller 0 **[R]**.

## Reading registers from user space

Do not read SoC registers through `/dev/mem` on the boards. On the Pi 4 a read-only mapping of the PM block returned one constant word at every offset, not register data, and a read of an address not checked against the device tree took the board down until it rebooted **[M]**. Read a block through the driver that maps it (a sysctl, or a test-only module), and take addresses only from the board's device tree or the profile.

## What is not known

- Whether the ACPI tables of the Pi 5 offer CPU performance control by themselves (`_CPC` or `_PSS`); if they do, FreeBSD's ACPI drivers may be the route and no new code is needed. Check: `acpidump -dt`.
