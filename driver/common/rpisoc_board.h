/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Board profiles shared by the modules of this repository.  A profile
 * holds what differs between the boards: whether the SoC blocks are
 * reached by physical address (Pi 5, started through ACPI) or through
 * the device tree (Pi 4, Zero 2 W), where the blocks are, and the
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
	uint64_t		rngBase;	/* RNG200 block */
	uint64_t		mboxBase;	/* VideoCore mailbox */
	uint32_t		powerIdMask;	/* firmware power devices, bit = id */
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

#endif /* _RPISOC_BOARD_H_ */
