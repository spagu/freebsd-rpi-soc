/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rpirng/rpirng_hw.c. */

#include <stdint.h>
#include <string.h>

#include "check.h"
#include "rpirng_hw.h"
#include "rpirng_reg.h"

#define	REGS_WORDS	16
#define	DATA_WORD	0x44332211U

static volatile uint32_t regs[REGS_WORDS];

/* A block with `ctrl` set and `fifo` words ready. */
static void
setBlock(uint32_t ctrl, unsigned int fifo)
{

	memset((void *)regs, 0, sizeof(regs));
	regs[RPIRNG_CTRL] = ctrl;
	regs[RPIRNG_FIFO_COUNT] = fifo;
	regs[RPIRNG_FIFO_DATA] = DATA_WORD;
}

static void
testRegisters(void)
{

	CHECK(RPIRNG_CTRL == 0);
	CHECK(RPIRNG_FIFO_DATA == 8);
	CHECK(RPIRNG_FIFO_COUNT == 9);
	CHECK(RPIRNG_CTRL_RBGEN == 1U);
	CHECK(RPIRNG_FIFO_COUNT_MASK == 0xffU);
	CHECK(RPIRNG_STALL_COUNT == 10U);
}

static void
testStartRestore(void)
{
	uint32_t ctrl;

	setBlock(0xa0000002U, 0);
	ctrl = rpirngHwCtrl(regs);
	CHECK(ctrl == 0xa0000002U);
	rpirngHwStart(regs);
	CHECK(regs[RPIRNG_CTRL] == 0xa0000003U);
	rpirngHwStart(regs);
	CHECK(regs[RPIRNG_CTRL] == 0xa0000003U);
	rpirngHwRestore(regs, ctrl);
	CHECK(regs[RPIRNG_CTRL] == 0xa0000002U);
	CHECK(regs[RPIRNG_FIFO_COUNT] == 0);
}

static void
testCountZero(void)
{
	struct rpirngStat stat;
	unsigned char buf[4] = { 1, 2, 3, 4 };

	setBlock(3, 5);
	memset(&stat, 0, sizeof(stat));
	stat.emptyRun = 4;
	CHECK(rpirngHwRead(regs, buf, 0, &stat) == 0);
	CHECK(stat.bytes == 0 && stat.empty == 0 && stat.resets == 0);
	CHECK(stat.emptyRun == 4);
	CHECK(regs[RPIRNG_CTRL] == 3 && buf[0] == 1);
}

static void
testRead(void)
{
	struct rpirngStat stat;
	unsigned char buf[16];

	/* Whole words, FIFO holds more than asked. */
	setBlock(1, 9);
	memset(&stat, 0, sizeof(stat));
	stat.emptyRun = 3;
	CHECK(rpirngHwRead(regs, buf, 8, &stat) == 8);
	CHECK(stat.bytes == 8 && stat.emptyRun == 0);
	CHECK(memcmp(buf, "\x11\x22\x33\x44\x11\x22\x33\x44", 8) == 0);

	/* Partial last word: only the bytes needed. */
	memset(buf, 0xee, sizeof(buf));
	CHECK(rpirngHwRead(regs, buf, 6, &stat) == 6);
	CHECK(stat.bytes == 14);
	CHECK(memcmp(buf, "\x11\x22\x33\x44\x11\x22", 6) == 0);
	CHECK(buf[6] == 0xee);

	/* FIFO holds less than asked. */
	setBlock(1, 2);
	CHECK(rpirngHwRead(regs, buf, 16, &stat) == 8);
	CHECK(stat.bytes == 22);

	/* Count bits above the mask are ignored. */
	setBlock(1, 0x100U | 1U);
	CHECK(rpirngHwRead(regs, buf, 16, &stat) == 4);
	CHECK(stat.empty == 0 && stat.resets == 0);
}

static void
testStall(void)
{
	struct rpirngStat stat;
	unsigned char buf[4];
	unsigned int i;

	setBlock(0x101U, 0);
	memset(&stat, 0, sizeof(stat));
	for (i = 1; i < RPIRNG_STALL_COUNT; i++) {
		CHECK(rpirngHwRead(regs, buf, 4, &stat) == 0);
		CHECK(stat.emptyRun == i && stat.resets == 0);
	}
	regs[RPIRNG_CTRL] = 0x100U;	/* RBGEN dropped by hand */
	CHECK(rpirngHwRead(regs, buf, 4, &stat) == 0);
	CHECK(stat.resets == 1 && stat.emptyRun == 0);
	CHECK(stat.empty == RPIRNG_STALL_COUNT);
	CHECK(regs[RPIRNG_CTRL] == 0x101U);	/* stopped, started */

	/* A good read breaks the run. */
	for (i = 0; i < RPIRNG_STALL_COUNT - 1; i++)
		(void)rpirngHwRead(regs, buf, 4, &stat);
	regs[RPIRNG_FIFO_COUNT] = 1;
	CHECK(rpirngHwRead(regs, buf, 4, &stat) == 4);
	regs[RPIRNG_FIFO_COUNT] = 0;
	(void)rpirngHwRead(regs, buf, 4, &stat);
	CHECK(stat.resets == 1 && stat.emptyRun == 1);
}

int
main(void)
{

	testRegisters();
	testStartRestore();
	testCountZero();
	testRead();
	testStall();
	return (CHECK_DONE("test_rng"));
}
