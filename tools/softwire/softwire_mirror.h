/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The mirror: one pin's level copied onto another pin's pull, in a tight
 * loop, so an output on the first (SPI1 MOSI, GPIO20) reaches an input on
 * the second (SPI1 MISO, GPIO19) like a jumper wire would.  The loop runs
 * for a bounded time or until told to stop.  Kernel-independent: the
 * clock and the stop flag come in through callbacks.
 *
 * Latency from an edge on `src` to the pull of `dst` being set is one
 * GPLEV read plus one pull sequence: two waits of the platform's
 * softwirePull wait on a BCM2835 (each at least a microsecond, so about
 * 2 to 4 us [U: not measured]), a register read-modify-write on a BCM2711.
 */

#ifndef _SOFTWIRE_MIRROR_H_
#define	_SOFTWIRE_MIRROR_H_

#include "softwire_pull.h"

/* Longest run a caller may ask for, milliseconds. */
#define	SOFTWIRE_MIRROR_MS_MAX	5000

struct softwireClock {
	uint64_t	(*now)(void *arg);	/* nanoseconds, monotonic */
	int		(*stop)(void *arg);	/* nonzero: end the run */
	void		(*ready)(void *arg);	/* dst set to src's level */
	void		*arg;
};

struct softwireMirrorStat {
	uint64_t	loops;		/* passes of the loop */
	uint64_t	changes;	/* edges followed */
	uint64_t	worstNs;	/* slowest pass */
	uint64_t	sumNs;		/* all passes, for the mean */
	uint64_t	changeWorstNs;	/* slowest pass that moved the pull */
};

/*
 * Copy `src`'s level to `dst`'s pull for `durationNs` or until
 * `clock->stop` answers nonzero.  Both pins must have passed
 * softwirePinCheck().  `stat` is cleared first.
 */
void	softwireMirrorRun(struct softwirePull *p, unsigned int src,
	    unsigned int dst, uint64_t durationNs,
	    const struct softwireClock *clock, struct softwireMirrorStat *stat);

/* "changes=N loops=N worstNs=N meanNs=N changeWorstNs=N" into `buf`. */
void	softwireMirrorFormat(const struct softwireMirrorStat *stat,
	    char *buf, size_t len);

#endif /* _SOFTWIRE_MIRROR_H_ */
