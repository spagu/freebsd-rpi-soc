/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* RNG200 register sequences.  See rpirng_hw.h. */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <string.h>
#endif

#include "rpirng_hw.h"
#include "rpirng_reg.h"

/* Clear RBGEN, keep the other control bits (bcm2835_rng_stop). */
static void
rpirngHwStop(volatile uint32_t *regs)
{

	regs[RPIRNG_CTRL] &= ~RPIRNG_CTRL_RBGEN;
}

uint32_t
rpirngHwCtrl(volatile uint32_t *regs)
{

	return (regs[RPIRNG_CTRL]);
}

void
rpirngHwStart(volatile uint32_t *regs)
{

	regs[RPIRNG_CTRL] |= RPIRNG_CTRL_RBGEN;
}

void
rpirngHwRestore(volatile uint32_t *regs, uint32_t ctrl)
{

	regs[RPIRNG_CTRL] = ctrl;
}

unsigned int
rpirngHwRead(volatile uint32_t *regs, void *buf, unsigned int count,
    struct rpirngStat *stat)
{
	unsigned char *out = buf;
	unsigned int avail, done, want, words;
	uint32_t word;

	if (count == 0)
		return (0);
	avail = regs[RPIRNG_FIFO_COUNT] & RPIRNG_FIFO_COUNT_MASK;
	if (avail == 0) {
		stat->empty++;
		if (++stat->emptyRun >= RPIRNG_STALL_COUNT) {
			rpirngHwStop(regs);
			rpirngHwStart(regs);
			stat->resets++;
			stat->emptyRun = 0;
		}
		return (0);
	}
	stat->emptyRun = 0;
	/* Not (count + 3) / 4: that wraps for a count near UINT_MAX. */
	words = count / sizeof(word) + (count % sizeof(word) != 0);
	if (words > avail)
		words = avail;
	for (done = 0; words > 0; words--) {
		word = regs[RPIRNG_FIFO_DATA];
		want = count - done;
		if (want > sizeof(word))
			want = sizeof(word);
		memcpy(out + done, &word, want);
		done += want;
	}
	stat->bytes += done;
	return (done);
}
