/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* RNG register sequences.  See rpirng_hw.h. */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <string.h>
#endif

#include "rpirng_hw.h"
#include "rpirng_reg.h"

const struct rpirngLayout rpirngRng200 = {
	.count = RPIRNG_FIFO_COUNT,
	.data = RPIRNG_FIFO_DATA,
	.stallCount = RPIRNG_STALL_COUNT,
};

const struct rpirngLayout rpirngBcm2835 = {
	.count = RPIRNG_2835_STATUS,
	.countShift = RPIRNG_2835_COUNT_SHIFT,
	.data = RPIRNG_2835_DATA,
	.intrMask = RPIRNG_2835_INTR_MASK,
	.intrOff = RPIRNG_2835_INTR_OFF,
	.warmup = RPIRNG_2835_WARMUP,
	.stallCount = RPIRNG_2835_STALL_COUNT,
};

/* Clear RBGEN, keep the other control bits (bcm2835_rng_stop). */
static void
rpirngHwStop(volatile uint32_t *regs)
{

	regs[RPIRNG_CTRL] &= ~RPIRNG_CTRL_RBGEN;
}

void
rpirngHwSave(volatile uint32_t *regs, const struct rpirngLayout *lay,
    struct rpirngSaved *saved)
{

	saved->ctrl = regs[RPIRNG_CTRL];
	saved->intrMask = lay->intrMask != 0 ? regs[lay->intrMask] : 0;
}

/* The order of bcm2835_rng_start(). */
void
rpirngHwStart(volatile uint32_t *regs, const struct rpirngLayout *lay)
{

	if (lay->intrMask != 0)
		regs[lay->intrMask] |= lay->intrOff;
	if (lay->warmup != 0)
		regs[lay->count] = lay->warmup;
	regs[RPIRNG_CTRL] |= RPIRNG_CTRL_RBGEN;
}

void
rpirngHwRestore(volatile uint32_t *regs, const struct rpirngLayout *lay,
    const struct rpirngSaved *saved)
{

	regs[RPIRNG_CTRL] = saved->ctrl;
	if (lay->intrMask != 0)
		regs[lay->intrMask] = saved->intrMask;
}

unsigned int
rpirngHwRead(volatile uint32_t *regs, const struct rpirngLayout *lay,
    void *buf, unsigned int count, struct rpirngStat *stat)
{
	unsigned char *out = buf;
	unsigned int avail, done, want, words;
	uint32_t word;

	if (count == 0)
		return (0);
	avail = (regs[lay->count] >> lay->countShift) & RPIRNG_FIFO_COUNT_MASK;
	if (avail == 0) {
		stat->empty++;
		if (++stat->emptyRun >= lay->stallCount) {
			rpirngHwStop(regs);
			rpirngHwStart(regs, lay);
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
		word = regs[lay->data];
		want = count - done;
		if (want > sizeof(word))
			want = sizeof(word);
		memcpy(out + done, &word, want);
		done += want;
	}
	stat->bytes += done;
	return (done);
}
