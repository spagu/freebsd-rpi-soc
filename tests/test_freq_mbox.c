/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Host tests for driver/rpifreq/rpifreq_mbox_hw.c.  The registers are a
 * plain array; the injected delay callback plays the firmware: it
 * clears FULL, clears EMPTY or queues a reply word as time passes.
 */

#include <stddef.h>
#include <stdint.h>

#include "check.h"
#include "rpifreq_mbox_hw.h"

#define	CHAN	RPIFREQ_MBOX_CHAN_PROP
#define	ADDR	0x3e001230u

enum mode { MODE_NONE, MODE_UNFULL, MODE_REPLY };

static volatile uint32_t regs[16];
static struct rpifreqMboxHw hw;
static enum mode mode;
static uint32_t delayCalls;
static uint32_t delayAfter;	/* act on this call of delayUs */
static uint32_t replyWord;
static uint32_t lastArg;

static void
delayFw(void *arg, uint32_t us)
{

	CHECK(us == RPIFREQ_MBOX_POLL_US);
	lastArg = *(uint32_t *)arg;
	if (++delayCalls < delayAfter)
		return;
	if (mode == MODE_UNFULL)
		regs[RPIFREQ_MBOX_MAIL0_STA] &= ~RPIFREQ_MBOX_FULL;
	else if (mode == MODE_REPLY) {
		regs[RPIFREQ_MBOX_MAIL0_STA] = 0;
		regs[RPIFREQ_MBOX_MAIL0_RD] = replyWord;
	}
}

static uint32_t argValue = 0x1234;

static void
setup(enum mode m, uint32_t after)
{

	regs[RPIFREQ_MBOX_MAIL0_RD] = 0;
	regs[RPIFREQ_MBOX_MAIL0_STA] = RPIFREQ_MBOX_EMPTY;
	regs[RPIFREQ_MBOX_MAIL1_WRT] = 0;
	hw.regs = regs;
	hw.pollLimit = 5;
	hw.delayUs = delayFw;
	hw.delayArg = &argValue;
	mode = m;
	delayCalls = 0;
	delayAfter = after;
	lastArg = 0;
	replyWord = 0;
}

static void
testSend(void)
{

	/* Not full: written at once, no delay. */
	setup(MODE_NONE, 1);
	CHECK(rpifreqMboxSend(&hw, CHAN, ADDR) == 0);
	CHECK(regs[RPIFREQ_MBOX_MAIL1_WRT] == (ADDR | CHAN));
	CHECK(delayCalls == 0);

	/* Full, then cleared by the second delay: written. */
	setup(MODE_UNFULL, 2);
	regs[RPIFREQ_MBOX_MAIL0_STA] = RPIFREQ_MBOX_FULL | RPIFREQ_MBOX_EMPTY;
	CHECK(rpifreqMboxSend(&hw, CHAN, ADDR) == 0);
	CHECK(delayCalls == 2 && lastArg == 0x1234);
	CHECK(regs[RPIFREQ_MBOX_MAIL1_WRT] == (ADDR | CHAN));

	/* Full for good: timeout after pollLimit pauses, nothing written. */
	setup(MODE_NONE, 1);
	regs[RPIFREQ_MBOX_MAIL0_STA] = RPIFREQ_MBOX_FULL | RPIFREQ_MBOX_EMPTY;
	CHECK(rpifreqMboxSend(&hw, CHAN, ADDR) == ETIMEDOUT);
	CHECK(delayCalls == 5 && regs[RPIFREQ_MBOX_MAIL1_WRT] == 0);

	/* Same without a delay callback. */
	setup(MODE_NONE, 1);
	hw.delayUs = NULL;
	regs[RPIFREQ_MBOX_MAIL0_STA] = RPIFREQ_MBOX_FULL | RPIFREQ_MBOX_EMPTY;
	CHECK(rpifreqMboxSend(&hw, CHAN, ADDR) == ETIMEDOUT);
	CHECK(delayCalls == 0);

	/* pollLimit 0: no read at all. */
	setup(MODE_NONE, 1);
	hw.pollLimit = 0;
	CHECK(rpifreqMboxSend(&hw, CHAN, ADDR) == ETIMEDOUT);

	/* Invalid channel and misaligned address. */
	setup(MODE_NONE, 1);
	CHECK(rpifreqMboxSend(&hw, 16, ADDR) == EINVAL);
	CHECK(rpifreqMboxSend(&hw, CHAN, ADDR | 1) == EINVAL);
	CHECK(rpifreqMboxSend(&hw, CHAN, ADDR | 8) == EINVAL);
	CHECK(regs[RPIFREQ_MBOX_MAIL1_WRT] == 0);
	/* Channel 15 is the highest valid one. */
	CHECK(rpifreqMboxSend(&hw, 15, ADDR) == 0);
	CHECK(regs[RPIFREQ_MBOX_MAIL1_WRT] == (ADDR | 15));
}

static void
testRecv(void)
{
	uint32_t addr = 0;

	/* A word waiting on the right channel. */
	setup(MODE_NONE, 1);
	regs[RPIFREQ_MBOX_MAIL0_STA] = 0;
	regs[RPIFREQ_MBOX_MAIL0_RD] = ADDR | CHAN;
	CHECK(rpifreqMboxRecv(&hw, CHAN, &addr) == 0);
	CHECK(addr == ADDR && delayCalls == 0);

	/* Empty at first, the reply arrives on the third pause. */
	setup(MODE_REPLY, 3);
	replyWord = ADDR | CHAN;
	addr = 0;
	CHECK(rpifreqMboxRecv(&hw, CHAN, &addr) == 0);
	CHECK(addr == ADDR && delayCalls == 3);

	/* A word of another channel is dropped; a stream of them ends. */
	setup(MODE_NONE, 1);
	regs[RPIFREQ_MBOX_MAIL0_STA] = 0;
	regs[RPIFREQ_MBOX_MAIL0_RD] = ADDR | 1;
	addr = 0xffffffffu;
	CHECK(rpifreqMboxRecv(&hw, CHAN, &addr) == ETIMEDOUT);
	CHECK(addr == 0xffffffffu && delayCalls == 0);

	/* Empty for good: timeout, with and without a delay callback. */
	setup(MODE_NONE, 1);
	CHECK(rpifreqMboxRecv(&hw, CHAN, &addr) == ETIMEDOUT);
	CHECK(delayCalls == 5);
	hw.delayUs = NULL;
	CHECK(rpifreqMboxRecv(&hw, CHAN, &addr) == ETIMEDOUT);
	CHECK(delayCalls == 5);

	/* Invalid channel. */
	CHECK(rpifreqMboxRecv(&hw, 16, &addr) == EINVAL);
}

static void
testDrain(void)
{

	/* Already empty: nothing happens. */
	setup(MODE_NONE, 1);
	rpifreqMboxDrain(&hw);
	CHECK(regs[RPIFREQ_MBOX_MAIL0_STA] == RPIFREQ_MBOX_EMPTY);

	/* Never empty: bounded by pollLimit. */
	setup(MODE_NONE, 1);
	regs[RPIFREQ_MBOX_MAIL0_STA] = 0;
	rpifreqMboxDrain(&hw);
	CHECK(delayCalls == 0);

	/* pollLimit 0: returns without reading. */
	hw.pollLimit = 0;
	rpifreqMboxDrain(&hw);
}

static void
testCall(void)
{

	/* Matching reply. */
	setup(MODE_REPLY, 1);
	replyWord = ADDR | CHAN;
	CHECK(rpifreqMboxCall(&hw, CHAN, ADDR) == 0);
	CHECK(regs[RPIFREQ_MBOX_MAIL1_WRT] == (ADDR | CHAN));

	/* The reply echoes another address: EIO. */
	setup(MODE_REPLY, 1);
	replyWord = (ADDR + 16) | CHAN;
	CHECK(rpifreqMboxCall(&hw, CHAN, ADDR) == EIO);

	/* Send fails: mailbox stays full. */
	setup(MODE_NONE, 1);
	regs[RPIFREQ_MBOX_MAIL0_STA] = RPIFREQ_MBOX_FULL | RPIFREQ_MBOX_EMPTY;
	CHECK(rpifreqMboxCall(&hw, CHAN, ADDR) == ETIMEDOUT);

	/* Recv fails: no reply ever. */
	setup(MODE_NONE, 1);
	CHECK(rpifreqMboxCall(&hw, CHAN, ADDR) == ETIMEDOUT);
	CHECK(regs[RPIFREQ_MBOX_MAIL1_WRT] == (ADDR | CHAN));

	/* Invalid arguments reach the caller. */
	setup(MODE_NONE, 1);
	CHECK(rpifreqMboxCall(&hw, 16, ADDR) == EINVAL);
}

int
main(void)
{

	testSend();
	testRecv();
	testDrain();
	testCall();
	return (CHECK_DONE("test_freq_mbox"));
}
