/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * RNG register sequences, those of FreeBSD bcm2835_rng.c [R].  The
 * functions work on a mapped block and know nothing about how it was
 * mapped, so the host tests run them on plain arrays.  None of them
 * locks or sleeps; the caller serialises.
 */

#ifndef _RPIRNG_HW_H_
#define	_RPIRNG_HW_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdint.h>
#endif

/* Counters kept by rpirngHwRead(); the sysctls show some of them. */
struct rpirngStat {
	uint64_t	bytes;		/* delivered */
	uint64_t	resets;		/* stops and restarts after a stall */
	uint64_t	empty;		/* reads that found the FIFO empty */
	uint32_t	emptyRun;	/* empty reads in a row, not shown */
};

/* Where the registers of one kind of block are, as word indexes. */
struct rpirngLayout {
	unsigned int	count;		/* words available */
	unsigned int	countShift;
	unsigned int	data;
	unsigned int	intrMask;	/* 0: no interrupt mask register */
	uint32_t	intrOff;	/* bit that turns the interrupt off */
	uint32_t	warmup;		/* written to `count` before a start;
					   0: none */
	uint32_t	stallCount;	/* empty reads in a row that mean a
					   stall */
};

extern const struct rpirngLayout rpirngRng200;		/* Pi 5 */
extern const struct rpirngLayout rpirngBcm2835;		/* Pi 2 B */

/* What rpirngHwStart() changes, to put back at unload. */
struct rpirngSaved {
	uint32_t	ctrl;
	uint32_t	intrMask;
};

/* Read the registers rpirngHwStart() is about to change. */
void		rpirngHwSave(volatile uint32_t *regs,
		    const struct rpirngLayout *lay, struct rpirngSaved *saved);

/*
 * Start the block: interrupt off and warm-up count where the layout has
 * them, then set RBGEN, leaving the other control bits.
 */
void		rpirngHwStart(volatile uint32_t *regs,
		    const struct rpirngLayout *lay);

/* Write back what rpirngHwSave() read. */
void		rpirngHwRestore(volatile uint32_t *regs,
		    const struct rpirngLayout *lay,
		    const struct rpirngSaved *saved);

/*
 * Copy up to `count` bytes the FIFO holds now into `buf`; never waits.
 * Returns the bytes copied.  `count` 0 touches nothing.  An empty FIFO
 * counts in `empty` and `emptyRun`; at stallCount of
 * them in a row the block is stopped and started again (`resets`), the run
 * restarts and 0 is returned.  Otherwise it reads min(FIFO words,
 * ceil(count / 4)) words; a partial last word gives only the bytes
 * needed.  The bcmrng step that disables the block after a second
 * stall round is not done.
 */
unsigned int	rpirngHwRead(volatile uint32_t *regs,
		    const struct rpirngLayout *lay, void *buf,
		    unsigned int count, struct rpirngStat *stat);

#endif /* _RPIRNG_HW_H_ */
