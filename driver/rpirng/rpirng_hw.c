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

/* Replace the enable bits with `enable`, keeping the divider bits. */
static void
rpirngHwEnable(volatile uint32_t *regs, uint32_t enable)
{

	regs[RPIRNG_CTRL] = (regs[RPIRNG_CTRL] & ~RPIRNG_CTRL_RBGEN_MASK) |
	    (enable & RPIRNG_CTRL_RBGEN_MASK);
}

/* Set or clear the reset bit of one reset register. */
static void
rpirngHwResetBit(volatile uint32_t *regs, uint32_t reg, int set)
{
	uint32_t val;

	val = regs[reg];
	if (set)
		val |= RPIRNG_RESET_BIT;
	else
		val &= ~RPIRNG_RESET_BIT;
	regs[reg] = val;
}

uint32_t
rpirngHwCtrl(volatile uint32_t *regs)
{

	return (regs[RPIRNG_CTRL]);
}

void
rpirngHwInit(volatile uint32_t *regs)
{

	if ((regs[RPIRNG_CTRL] & RPIRNG_CTRL_RBGEN_MASK) != 0)
		return;
	regs[RPIRNG_BIT_COUNT_THRESHOLD] = RPIRNG_INIT_BIT_THRESHOLD;
	regs[RPIRNG_FIFO_COUNT] =
	    RPIRNG_INIT_FIFO_THRESHOLD << RPIRNG_FIFO_THRESHOLD_SHIFT;
	regs[RPIRNG_CTRL] = (RPIRNG_INIT_DIV << RPIRNG_CTRL_DIV_SHIFT) |
	    RPIRNG_CTRL_RBGEN_MASK;
}

void
rpirngHwRestore(volatile uint32_t *regs, uint32_t ctrl)
{

	regs[RPIRNG_CTRL] = ctrl;
}

int
rpirngHwFailed(volatile uint32_t *regs)
{

	return ((regs[RPIRNG_STATUS] & RPIRNG_STATUS_ERROR) != 0);
}

/*
 * Reset after an error and turn the generator back on with the enable
 * bits it had before (all of them after rpirngHwInit()), so a reset
 * does not leave the block in a narrower configuration than init.
 */
void
rpirngHwReset(volatile uint32_t *regs)
{
	uint32_t enable;

	enable = regs[RPIRNG_CTRL] & RPIRNG_CTRL_RBGEN_MASK;
	if (enable == 0)
		enable = RPIRNG_CTRL_RBGEN_MASK;
	rpirngHwEnable(regs, 0);
	regs[RPIRNG_STATUS] = 0xffffffffU;
	rpirngHwResetBit(regs, RPIRNG_RBG_RESET, 1);
	rpirngHwResetBit(regs, RPIRNG_RNG_RESET, 1);
	rpirngHwResetBit(regs, RPIRNG_RNG_RESET, 0);
	rpirngHwResetBit(regs, RPIRNG_RBG_RESET, 0);
	rpirngHwEnable(regs, enable);
}

unsigned int
rpirngHwRead(volatile uint32_t *regs, void *buf, unsigned int count,
    struct rpirngStat *stat)
{
	unsigned char *out = buf;
	unsigned int avail, done, want;
	uint32_t word;

	if (count == 0)
		return (0);
	if (rpirngHwFailed(regs)) {
		rpirngHwReset(regs);
		stat->resets++;
		return (0);
	}
	avail = regs[RPIRNG_FIFO_COUNT] & RPIRNG_FIFO_COUNT_MASK;
	if (regs[RPIRNG_BIT_COUNT] <= RPIRNG_WARMUP_BITS || avail == 0) {
		stat->empty++;
		return (0);
	}
	for (done = 0; done < count && avail > 0; avail--) {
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
