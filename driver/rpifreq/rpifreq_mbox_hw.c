/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Mailbox register protocol.  See rpifreq_mbox_hw.h.
 */

#include "rpifreq_mbox_hw.h"

static void
rpifreqMboxPause(const struct rpifreqMboxHw *hw)
{

	if (hw->delayUs != NULL)
		hw->delayUs(hw->delayArg, RPIFREQ_MBOX_POLL_US);
}

int
rpifreqMboxSend(const struct rpifreqMboxHw *hw, uint32_t chan, uint32_t addr)
{
	uint32_t i;

	if (chan > RPIFREQ_MBOX_CHAN_MASK ||
	    (addr & RPIFREQ_MBOX_CHAN_MASK) != 0)
		return (EINVAL);

	for (i = 0; i < hw->pollLimit; i++) {
		if ((hw->regs[RPIFREQ_MBOX_MAIL1_STA] &
		    RPIFREQ_MBOX_FULL) == 0) {
			hw->regs[RPIFREQ_MBOX_MAIL1_WRT] = addr | chan;
			return (0);
		}
		rpifreqMboxPause(hw);
	}
	return (ETIMEDOUT);
}

int
rpifreqMboxRecv(const struct rpifreqMboxHw *hw, uint32_t chan, uint32_t *addr)
{
	uint32_t i, word;

	if (chan > RPIFREQ_MBOX_CHAN_MASK)
		return (EINVAL);

	for (i = 0; i < hw->pollLimit; i++) {
		if ((hw->regs[RPIFREQ_MBOX_MAIL0_STA] &
		    RPIFREQ_MBOX_EMPTY) == 0) {
			word = hw->regs[RPIFREQ_MBOX_MAIL0_RD];
			if ((word & RPIFREQ_MBOX_CHAN_MASK) == chan) {
				*addr = word & ~RPIFREQ_MBOX_CHAN_MASK;
				return (0);
			}
			continue;
		}
		rpifreqMboxPause(hw);
	}
	return (ETIMEDOUT);
}

void
rpifreqMboxDrain(const struct rpifreqMboxHw *hw)
{
	uint32_t i;

	for (i = 0; i < hw->pollLimit; i++) {
		if ((hw->regs[RPIFREQ_MBOX_MAIL0_STA] &
		    RPIFREQ_MBOX_EMPTY) != 0)
			return;
		(void)hw->regs[RPIFREQ_MBOX_MAIL0_RD];
	}
}

int
rpifreqMboxCall(const struct rpifreqMboxHw *hw, uint32_t chan, uint32_t addr)
{
	uint32_t reply;
	int error;

	rpifreqMboxDrain(hw);
	error = rpifreqMboxSend(hw, chan, addr);
	if (error != 0)
		return (error);
	error = rpifreqMboxRecv(hw, chan, &reply);
	if (error != 0)
		return (error);
	return (reply == addr ? 0 : EIO);
}
