/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * RNG200 register sequences, those of FreeBSD bcm2835_rng.c [R].  The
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

/* The control register, to save before rpirngHwStart(). */
uint32_t	rpirngHwCtrl(volatile uint32_t *regs);

/* Start the block: set RBGEN, leave the other control bits. */
void		rpirngHwStart(volatile uint32_t *regs);

/* Write back a control value saved with rpirngHwCtrl(). */
void		rpirngHwRestore(volatile uint32_t *regs, uint32_t ctrl);

/*
 * Copy up to `count` bytes the FIFO holds now into `buf`; never waits.
 * Returns the bytes copied.  `count` 0 touches nothing.  An empty FIFO
 * counts in `empty` and `emptyRun`; at RPIRNG_STALL_COUNT empty reads
 * in a row the block is stopped and started again (`resets`), the run
 * restarts and 0 is returned.  Otherwise it reads min(FIFO words,
 * ceil(count / 4)) words; a partial last word gives only the bytes
 * needed.  The bcmrng step that disables the block after a second
 * stall round is not done.
 */
unsigned int	rpirngHwRead(volatile uint32_t *regs, void *buf,
		    unsigned int count, struct rpirngStat *stat);

#endif /* _RPIRNG_HW_H_ */
