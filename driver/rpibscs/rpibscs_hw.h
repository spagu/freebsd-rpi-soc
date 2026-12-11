/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * BSC slave register words and sequences (I2C mode only; the SPI mode of
 * the block is not used).  The functions work on a mapped block, know
 * nothing about how it was mapped, and so run on plain arrays in the host
 * tests.  None of them locks or sleeps; the caller serialises.
 */

#ifndef _RPIBSCS_HW_H_
#define	_RPIBSCS_HW_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

#include "rpibscs_ring.h"

/* Most bytes moved in each direction by one rpibscsHwPoll(). */
#define	RPIBSCS_BURST		32

/* Usable 7-bit addresses: 0x08 to 0x77 (the rest are reserved by I2C). */
#define	RPIBSCS_ADDR_MIN	0x08u
#define	RPIBSCS_ADDR_MAX	0x77u

/* FR decoded. */
struct rpibscsFlags {
	bool		rxEmpty;
	bool		rxFull;
	bool		txEmpty;
	bool		txFull;
	bool		rxBusy;
	bool		txBusy;
	unsigned int	rxLevel;
	unsigned int	txLevel;
};

/* CR and SLV as found at load, written back at stop. */
struct rpibscsSaved {
	uint32_t	cr;
	uint32_t	slv;
};

/* Counters kept by rpibscsHwPoll(). */
struct rpibscsStat {
	uint64_t	rxBytes;	/* taken from the RX FIFO */
	uint64_t	txBytes;	/* put into the TX FIFO */
	uint64_t	overruns;	/* RSR.OE seen */
	uint64_t	underruns;	/* RSR.UE seen */
	uint64_t	rxStalls;	/* polls that left bytes in the FIFO */
};

/* CR word that runs the block as I2C slave with RX and TX on. */
uint32_t	rpibscsCtrlWord(void);

/* True for an address from RPIBSCS_ADDR_MIN to RPIBSCS_ADDR_MAX. */
bool		rpibscsAddrValid(unsigned int addr);

void		rpibscsFlagsDecode(uint32_t fr, struct rpibscsFlags *f);

/* True when nobody has enabled the block (CR.EN clear). */
bool		rpibscsHwFree(volatile uint32_t *regs);

/* Read CR and SLV, to give back to rpibscsHwStop(). */
void		rpibscsHwSave(volatile uint32_t *regs,
		    struct rpibscsSaved *saved);

/*
 * Start: disable, clear the FIFOs (BRK), clear the errors, mask all
 * interrupts, set the address, then enable.  `addr` must be valid.
 */
void		rpibscsHwStart(volatile uint32_t *regs, unsigned int addr);

/* Change the address of a running block. */
void		rpibscsHwSetAddr(volatile uint32_t *regs, unsigned int addr);

/* Stop: disable first, then write back the saved SLV and CR (EN clear). */
void		rpibscsHwStop(volatile uint32_t *regs,
		    const struct rpibscsSaved *saved);

/*
 * One pass: move up to RPIBSCS_BURST bytes from the RX FIFO into `rx`
 * while the FIFO is not empty and `rx` has room (bytes left behind count
 * in rxStalls), move up to RPIBSCS_BURST from `tx` into the TX FIFO while
 * it is not full, then count and clear RSR errors.  Reads DR only when
 * the FIFO is not empty, because a read pops it.
 */
void		rpibscsHwPoll(volatile uint32_t *regs,
		    struct rpibscsRing *rx, struct rpibscsRing *tx,
		    struct rpibscsStat *stat);

#endif /* _RPIBSCS_HW_H_ */
