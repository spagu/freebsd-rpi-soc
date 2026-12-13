# Patches to the FreeBSD tree

Changes to FreeBSD's own drivers live here as patch files. Nothing in this directory is built by `make` and the modules in `driver/` work on stock GENERIC without it. The owner of the repository sends the patches upstream; until a patch is in a release, the modules keep their own copy of the code it would let them share.

Each file starts with a description (what, why, behaviour, how it was tested), followed by a unified diff with paths from the root of the source tree (`sys/...`). Apply from the top of a FreeBSD 15.1 source tree:

```sh
patch -p1 -C < 0001-bcm2835-wdog-export-register-code.patch   # check
patch -p1    < 0001-bcm2835-wdog-export-register-code.patch
```

| Patch | Changes | State |
|-------|---------|-------|
| `0001-bcm2835-wdog-export-register-code.patch` | `bcm2835_wdog.c`, `bcm2835_wdog.h` | ready for review |
| `0002-bcm2835-rng-export-register-code.patch` | `bcm2835_rng.c`, new `bcm2835_rng.h` | ready for review |
| `0003-bcm2835-wdog-bcm2712-pm-unverified.patch` | `bcm2835_wdog.c`, one line | **not to be sent**: partly checked, see below |
| `0004-bcm2835-clkman-bcm2711-plld.patch` | `bcm2835_clkman.c` | ready for review |
| `0005-bcm2835-rng-register-source.patch` | `bcm2835_rng.c` | ready for review |
| `0006-bcm2835-rng-register-source-after-0002.patch` | `bcm2835_rng.c` | the change of 0005 on top of 0002; ready for review |
| `0007-bcm2835-pwm-detach-leave-foreign-block.patch` | `bcm2835_pwm.c` | ready for review |

0001, 0002 and 0003 apply to the FreeBSD 15.1 tree alone and in this order, without offset or fuzz **[M]**. 0004 applies alone. 0005 is a bug fix of its own for the plain tree. After 0002 use 0006 in its place: 0001, 0002 and 0006 apply in this order without offset or fuzz **[M]**.

## 0001: watchdog register code behind an interface

`bcmwd`'s register sequences take a `struct bcmwd_hw` (bus space tag, handle, offset of RSTC) instead of the softc and become public: `bcmwd_hw_watchdog()` carries out a `watchdog(9)` command, `bcmwd_hw_reset()` resets the board. `bcmwd_attach_hw()` and `bcmwd_detach_hw()` are the attachment without a device tree: the caller brings a device and its own mapping of the PM block, and gets the same `watchdog_list` handler as the device tree attachment. Only one watchdog instance can be active, as before; the claim is now atomic and shared by both ways in, so a second one gets `EBUSY`. The attachment without a device tree installs no `shutdown_final` handler: on an ACPI-booted board the platform's reset is used. Its detach unhooks the handler and then disarms the timer.

The device tree attachment is unchanged in what it writes to the hardware **[R]** (diff). The register facts are those already in `bcm2835_wdog.c` **[R]**.

## 0002: RNG register code behind an interface

`bcmrng`'s register accesses take a `struct bcm2835_rng_hw` (bus space tag, handle, layout) and become public in a new header `bcm2835_rng.h`: `bcm2835_rng_hw_start()`, `_stop()`, `_avail()` (words in the FIFO), `_read()`. The layouts `bcm2835_rng_conf` and `bcm2838_rng_conf` (RNG200) are exported as opaque objects. `bcm2835_rng_attach_hw()` and `bcm2835_rng_detach_hw()` run the same callout harvesting and sysctls as the device tree attachment, under the caller's device.

Three changes to the existing driver come with it, each named in the patch description: the sysctls get their own context so that they are removed before the softc goes; detach drains the callout before stopping the block; and a failed resource allocation no longer calls detach, which touched registers through a NULL resource **[R]** (`bcm2835_rng.c`, attach and detach of 15.1).

## 0003: `brcm,bcm2712-pm` in bcmwd (partly checked)

One line in the compat table: `brcm,bcm2712-pm` with the BCM2835 PM layout. Kept apart from 0001 because the claim that the BCM2712's PM block has the BCM2835 layout is not fully checked, and the FreeBSD tree outside `contrib/` does not name the block **[R]**. It would also matter only for a device tree boot; the Pi 5 boots FreeBSD through ACPI **[M]**.

State: partly checked.

1. Done: the firmware's device tree has the PM node with `brcm,bcm2712-pm` as its only compatible and `reg` of `0x308` bytes at `0x10_7d200000` **[M]**.
2. Partly done: with the BCM2835 offsets `rpiwdog` armed the timer and the board reset, 2 of 2 **[M]**. The countdown reads on the Pi 5: it falls steadily, about 63 000 ticks/s with the sampling overhead, and freezes when disarmed **[M]**. No comparison with the same reads on a Pi 4 **[U]**. Check: RSTC and WDOG read on both boards; read WDOG while armed (on the Pi 5 `sysctl hw.rpiwdog.ticks_left` twice, with a long timeout armed).
3. Not done: a device tree boot with the patch **[U]**. Check: boot the Pi 5 from a device tree with the patch and see `bcmwd` attach.

Still not to be sent. The patch description repeats the open points.

## 0004: PWM clock of the Pi 4

`bcm2835_clkman` divides the PWM clock from PLLD and takes PLLD as 500 MHz on every SoC **[R]**. On a Pi 4 every PWM frequency comes out 1.5 times too high with the right duty cycle **[M]** ([figures](../docs/modules.md#pwm-on-the-header-with-the-stock-driver)), which fits 750 MHz. The patch keeps the rate per compatible string: 500 MHz as before, 750 MHz for `brcm,bcm2711-cprman`. The 750 MHz is derived from the measurement; no vendor document with the figure is at hand **[U]**. With the patch in a 15.1 GENERIC kernel on a Pi 4 `tools/pwm-check.sh` passes 16 of 16: 100.001, 400.005 and 1000.013 Hz **[M]**.

## 0005: bcm2835_rng registers its source

Without `random_source_register()` random(4) drops everything the driver reads ([why](../docs/modules.md#the-stock-rng-driver-feeds-nothing)). The patch registers the source at attach and deregisters it after the callout is drained at detach. Measured as a module on a Pi 2 B: without the patch the driver harvests and nothing reaches random(4), with it 32 bytes arrive in 10 s, and 20 of 20 load and unload cycles pass **[M]**. In a 15.1 arm64 GENERIC kernel on a Pi 4 the source is listed from boot and 40 bytes reach random(4) in 20 s **[M]**.

## 0006: the same after 0002

0002 moves the attach code, so 0005 does not apply cleanly beside it. 0006 makes the same change in the functions 0002 adds, which covers the attachment without a device tree as well. Use either 0005 alone, or 0002 and 0006. Run as a module on a Pi 5, through the attachment without a device tree: the source is listed, the harvest mask has the Broadcom bit, and both are gone after detach **[M]**.

## 0007: bcm2835_pwm detach leaves a block it never started

`bcm_pwm_detach()` always writes `CTL = 0` and stops the PWM clock. On a Pi 3 B the firmware plays the 3.5 mm jack through the same block and sets `CTL` to `0x0000a1a1` and the clock once, at the first tone **[M]**. Loading `bcm283x_pwm` and unloading it afterwards, with no mode set, leaves `CTL` 0 and the clock stopped; the next stream to the jack gets `EAGAIN` on write and GPIO40 and 41 show no edges until a restart **[M]**. `CTL = 0xa1a1` together with the clock at 100 MHz restores it, either alone does not **[M]**. The patch stops the block at detach only when a mode is not 0. With it a tone, a load and unload and a second tone play for their real time with edges on both pins **[M]**. After a mode was set, unloading still silences the jack. Loading and unloading before the first tone is harmless without the patch, the firmware sets the block up itself **[M]**.

## Verification

The points below are about 0001 to 0003.

- Applied with `patch -p1 -C` and then `patch -p1` to copies of the three files of the 15.1 tree, alone and in series; the result matches the files that were built **[M]**. The same with BSD `patch(1)` on a Pi 4 against copies of its 15.1 sources **[M]**.
- Built, never loaded: the patched `bcm2835_wdog.c` and `bcm2835_rng.c` with a small consumer that calls every exported function, as a throwaway kernel module against the 15.1 sources on a Pi 4, for aarch64, for armv7, and for aarch64 with `BCM2835_RNG_DEBUG_REGISTERS`, with the kernel's `-Werror`: no warnings **[M]**. The unpatched files build the same way with no warnings **[M]**.
- 0001 and 0002 apply to FreeBSD main with `patch -p1`, alone and in series, without offset or fuzz; the three files they touch are the same in main as in 15.1 **[M]**. Added lines stay within 80 columns **[M]**.
- Run on a Pi 5 as a module that uses the attachments without a device tree **[M]**: the watchdog attaches, a second attachment gets `EBUSY`, arming and disarming work and detach disarms; the RNG attaches, harvests and detaches; 20 of 20 cycles each. `bcm2835_rng.c` has `MODULE_DEPEND` on `randomdev`, a name nothing provides, so built as a module it loads only with that line removed. The device tree attachments have not run with the patches **[U]**.

## What changes in the modules once 0001 and 0002 are in the tree

Nothing changes now: stock GENERIC 15.1 has neither patch, so `driver/rpiwdog` and `driver/rpirng` keep their own register code. Once a release carries the patches:

- **`rpiwdog`** maps the PM block as today, fills a `struct bcmwd_hw` (tag of the memory bus, handle from its mapping, `BCMWD_PM_REGS_OFFSET` when the mapping starts at the block) and drops `rpiwdog_hw.c`'s arm and disarm sequences in favour of `bcmwd_hw_watchdog()`. Two behaviours differ and must be decided before switching: the tree's code takes whole seconds from 1 to 15 only, where `rpiwdog` also arms for intervals below a second; and for an interval out of range the tree returns `EINVAL`, where `rpiwdog` leaves `*error` for another handler. Calling `bcmwd_attach_hw()` instead would drop the module's own handler and sysctls, and `bcmwd_detach_hw()` disarms, where `rpiwdog` refuses to unload while armed; so the hw functions, not the attachment, fit `rpiwdog` as it is designed.
- **`rpirng`** fills a `struct bcm2835_rng_hw` with `bcm2838_rng_conf` and replaces `rpirng_reg.h` and the register accesses of `rpirng_hw.c` with `bcm2835_rng_hw_start()`, `_avail()`, `_read()` and `_stop()`. It stays a pure `random_source` read by `random(4)`, so it does not use `bcm2835_rng_attach_hw()`, whose callout harvesting is what `rpirng` avoids. Its saved control word and the restore on unload stay in the module: `bcm2835_rng_hw_stop()` clears only the enable bit.
- Both then need the tree headers (`arm/broadcom/bcm2835/bcm2835_wdog.h`, `bcm2835_rng.h`) and a kernel that links `bcm2835_wdog.c` and `bcm2835_rng.c`, which GENERIC on arm64 does **[R]** (`sys/conf/files.arm64`; `bcm2835_rng.c` only without `random_loadable`). The host tests of the removed code go with it.
