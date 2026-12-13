/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Board profiles shared by the modules of this repository.  A profile
 * holds what differs between the boards: whether the SoC blocks are
 * reached by physical address (Pi 5, started through ACPI) or through
 * the device tree (Pi 4, Zero 2 W, Pi 3 B, Pi 2 B), where the blocks are, and the
 * temperature conversion.  Modules look a profile up once at load and
 * never test for a board by name.
 *
 * Kernel-independent: the host tests run it (tests/test_board.c).  The
 * kernel side that finds the running board is rpisoc_detect.c.
 */

#ifndef _RPISOC_BOARD_H_
#define	_RPISOC_BOARD_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

enum rpisocBoard {
	RPISOC_BOARD_PI4 = 1,
	RPISOC_BOARD_ZERO2W,
	RPISOC_BOARD_PI5,
	RPISOC_BOARD_PI3,
	RPISOC_BOARD_PI2,	/* v1.1, BCM2836, armv7 */
};

/* How a profile is recognised. */
enum rpisocMatch {
	RPISOC_MATCH_SMBIOS,	/* kenv smbios.system.product, exact */
	RPISOC_MATCH_FDT,	/* compatible string of the device tree root */
};

/*
 * Temperature in milli-degrees Celsius:
 *	milliC = offset + slope * (raw & codeMask), when raw & validMask != 0.
 * reg is the register's offset in the block at base.  base is 0 when the
 * block comes from the device tree.
 */
struct rpisocTempProfile {
	uint64_t	base;
	uint32_t	reg;
	uint32_t	validMask;
	uint32_t	codeMask;
	int32_t		slope;
	int32_t		offset;
};

/*
 * How the VideoCore sees memory that the CPU hands it through the
 * mailbox: CPU physical addresses cpuBase .. cpuBase + size - 1 appear
 * at bus addresses busBase + (phys - cpuBase).  It is the device tree's
 * dma-ranges of the bus the mailbox sits on.  size 0: no window known,
 * the own mailbox client cannot be used.
 */
struct rpisocDmaWindow {
	uint64_t	cpuBase;
	uint64_t	size;
	uint32_t	busBase;
};

/*
 * The GPIO (GIO) bank the rpigio module owns: bank 0 is `bankSize` bytes
 * at physical `base`; the data word is at `dataOff` and the direction
 * word (1 = input) at `dirOff`, both inside the bank.  The layout is not
 * public and rpigio checks it before any write.  base 0: no such bank
 * on this board.
 */
struct rpisocGioProfile {
	uint64_t	base;
	uint32_t	bankSize;
	uint32_t	dataOff;
	uint32_t	dirOff;
};

/*
 * The general-purpose clocks (rpiclk) take their sources from the clock
 * manager: oscHz is the oscillator, plldHz the PLLD per-clock output
 * (0: not known on this board, so the source is not offered).  oscHz 0:
 * no GPCLK on this board.  The other PLLs and the HDMI source are set
 * by the firmware and not known here.
 */
struct rpisocGpclkProfile {
	uint32_t	oscHz;
	uint32_t	plldHz;
};

/*
 * The BSC/SPI slave block (rpibscs).  busBase is its bus address, the
 * same on every board of the family; the module finds the physical
 * address through the board's own device tree "ranges".  pin[] are the
 * GPIO pins of the block in the order SDA/MOSI, SCL/SCLK, MISO, CE_N,
 * all in alt3 when it is routed.  I2C mode uses the first two.  busBase
 * 0: no such block on this board.
 */
#define	RPISOC_BSCS_NPINS	4

struct rpisocBscsProfile {
	uint32_t	busBase;
	uint8_t		pin[RPISOC_BSCS_NPINS];
};

/*
 * A physical address of 0 means the block is not reached by address on
 * this board: the device tree attaches the tree's own driver instead.
 */
struct rpisocProfile {
	enum rpisocBoard	board;
	const char		*name;		/* for messages and sysctls */
	enum rpisocMatch	matchBy;
	const char		*match;
	struct rpisocTempProfile temp;
	uint64_t		wdogBase;	/* power management block */
	uint64_t		rngBase;	/* RNG block rpirng reads itself */
	bool			rngBcm2835;	/* its layout: BCM2835, else
						   RNG200 */
	uint64_t		mboxBase;	/* VideoCore mailbox */
	struct rpisocDmaWindow	mboxDma;	/* buffers handed to it */
	struct rpisocGioProfile	gio;		/* GIO bank 0 (rpigio) */
	struct rpisocGpclkProfile gpclk;	/* GPCLK0-2 (rpiclk) */
	struct rpisocBscsProfile bscs;		/* BSC/SPI slave (rpibscs) */
	bool			mboxClientOn;	/* own client on by default */
	uint32_t		powerIdMask;	/* firmware power devices, bit = id */
	uint32_t		auxSpiClockId;	/* firmware clock id of the aux
						   SPI system clock; 0: no aux
						   SPI on this board */
	uint8_t			pmicAddr;	/* 7-bit I2C address of the
						   MxL7704 PMIC (rpipmic); 0:
						   none on this board */
};

/* Size mapped for each block found by address. */
#define	RPISOC_BLOCK_SIZE	0x1000

/*
 * The profile whose SMBIOS product equals `product`, or NULL.
 * NULL `product` gives NULL.
 */
const struct rpisocProfile *rpisocProfileBySmbios(const char *product);

/*
 * The first profile matched by device tree root compatible string, for
 * which `isCompatible(compat, arg)` answers true, or NULL.
 */
const struct rpisocProfile *rpisocProfileByFdt(
		    bool (*isCompatible)(const char *compat, void *arg),
		    void *arg);

/*
 * The bus address at which the VideoCore sees the `len` bytes at CPU
 * physical address `phys`, through `w`.  False when any of the bytes is
 * outside the window, when `len` is 0, or when the bus address does
 * not fit in 32 bits; `*bus` is then left alone.
 */
bool	rpisocDmaBusAddr(const struct rpisocDmaWindow *w, uint64_t phys,
	    uint64_t len, uint32_t *bus);

/*
 * Whether a module may use its own mailbox client on the board of `p`.
 * `tunable` is the module's loader tunable: below 0 the profile's
 * mboxClientOn decides, 0 is off, above 0 is on.  Always false when the
 * profile has no mailbox address or no DMA window, whatever the tunable.
 */
bool	rpisocMboxClientOn(const struct rpisocProfile *p, int tunable);

#endif /* _RPISOC_BOARD_H_ */
