/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * RNG200 register sequences.  The functions work on a mapped block and
 * know nothing about how it was mapped, so the host tests run them on
 * plain arrays.  None of them locks or sleeps; the caller serialises.
 */

#ifndef _RPIRNG_HW_H_
#define	_RPIRNG_HW_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdint.h>
#endif

/* Counters kept by rpirngHwRead(); the sysctls show them. */
struct rpirngStat {
	uint64_t	bytes;	/* delivered */
	uint64_t	resets;	/* resets after an error or lockout */
	uint64_t	empty;	/* reads that found nothing to deliver */
};

/* The control register, to save before rpirngHwInit(). */
uint32_t	rpirngHwCtrl(volatile uint32_t *regs);

/*
 * Start the block.  A block that is already enabled (firmware may have
 * done it) is left alone, as the Linux driver does.
 */
void		rpirngHwInit(volatile uint32_t *regs);

/* Write back a control value saved with rpirngHwCtrl(). */
void		rpirngHwRestore(volatile uint32_t *regs, uint32_t ctrl);

/* True when the status shows a failed test or a lockout. */
int		rpirngHwFailed(volatile uint32_t *regs);

/*
 * Disable, clear the status, pulse both soft resets, enable again; the
 * order is that of the Linux iproc restart.
 */
void		rpirngHwReset(volatile uint32_t *regs);

/*
 * Copy up to `count` bytes the FIFO holds now into `buf`; never waits.
 * Returns the bytes copied.  Returns 0, and counts it in `stat`:
 *  - after resetting a failed block (resets);
 *  - while fewer than RPIRNG_WARMUP_BITS bits were generated (empty);
 *  - when the FIFO is empty (empty).
 * A `count` that is not a multiple of 4 takes the first bytes of the
 * last word and drops the rest.  `count` 0 does nothing.
 */
unsigned int	rpirngHwRead(volatile uint32_t *regs, void *buf,
		    unsigned int count, struct rpirngStat *stat);

#endif /* _RPIRNG_HW_H_ */
