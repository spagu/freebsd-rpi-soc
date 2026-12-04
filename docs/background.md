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

## Reading registers from user space

Do not read SoC registers through `/dev/mem` on the boards. On the Pi 4 a read-only mapping of the PM block returned one constant word at every offset, not register data, and a read of an address not checked against the device tree took the board down until it rebooted **[M]**. Read a block through the driver that maps it (a sysctl, or a test-only module), and take addresses only from the board's device tree or the profile.

## What is not known

- Whether the firmware mailbox of the Pi 5 can be reached under ACPI. The address `rpifreq` assumes (`0x107c013880`), and the bus address the firmware expects for a message buffer, are **[U]**. Check: the device tree the Pi 5's firmware leaves on the boot partition. The board's UEFI firmware sources (`Bcm2712.h`, `Dsdt.asl`) do not describe the mailbox **[R]**. CPU frequency on the earlier boards goes through it.
- Whether the ACPI tables of the Pi 5 offer CPU performance control by themselves (`_CPC` or `_PSS`); if they do, FreeBSD's ACPI drivers may be the route and no new code is needed. Check: `acpidump -dt`.
