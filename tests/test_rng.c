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

/* A block with `ctrl` set, a running warm-up and `fifo` words ready. */
static void
setBlock(uint32_t ctrl, unsigned int fifo)
{

	memset((void *)regs, 0, sizeof(regs));
	regs[RPIRNG_CTRL] = ctrl;
	regs[RPIRNG_BIT_COUNT] = 0x1000;
	regs[RPIRNG_FIFO_COUNT] = fifo;
	regs[RPIRNG_FIFO_DATA] = DATA_WORD;
}

static void
testInit(void)
{
	uint32_t ctrl;

	/* Disabled block: threshold, FIFO threshold, divider, all bits. */
	setBlock(0, 0);
	rpirngHwInit(regs);
	CHECK(regs[RPIRNG_BIT_COUNT_THRESHOLD] == RPIRNG_INIT_BIT_THRESHOLD);
	CHECK(regs[RPIRNG_FIFO_COUNT] ==
	    (RPIRNG_INIT_FIFO_THRESHOLD << RPIRNG_FIFO_THRESHOLD_SHIFT));
	CHECK(regs[RPIRNG_CTRL] ==
	    ((RPIRNG_INIT_DIV << RPIRNG_CTRL_DIV_SHIFT) | 0x1fffU));
	CHECK(RPIRNG_CTRL_RBGEN_MASK == 0x1fffU);

	/* Enabled block: nothing is written. */
	setBlock(0x00000001U, 5);
	regs[RPIRNG_BIT_COUNT_THRESHOLD] = 0x77;
	rpirngHwInit(regs);
	CHECK(regs[RPIRNG_CTRL] == 0x00000001U);
	CHECK(regs[RPIRNG_BIT_COUNT_THRESHOLD] == 0x77);
	CHECK(regs[RPIRNG_FIFO_COUNT] == 5);

	/* Save and restore. */
	setBlock(0x2005U, 0);
	ctrl = rpirngHwCtrl(regs);
	CHECK(ctrl == 0x2005U);
	rpirngHwInit(regs);
	rpirngHwRestore(regs, ctrl);
	CHECK(regs[RPIRNG_CTRL] == 0x2005U);
}

static void
testFailed(void)
{

	setBlock(0, 0);
	CHECK(rpirngHwFailed(regs) == 0);
	regs[RPIRNG_STATUS] = RPIRNG_STATUS_LOCKOUT;
	CHECK(rpirngHwFailed(regs) == 1);
	regs[RPIRNG_STATUS] = RPIRNG_STATUS_NIST_FAIL;
	CHECK(rpirngHwFailed(regs) == 1);
	regs[RPIRNG_STATUS] = 0x00000010U;
	CHECK(rpirngHwFailed(regs) == 0);
}

static void
testReset(void)
{

	/* Enable bits and divider kept. */
	setBlock((3U << RPIRNG_CTRL_DIV_SHIFT) | 0x0155U, 0);
	regs[RPIRNG_STATUS] = RPIRNG_STATUS_LOCKOUT;
	regs[RPIRNG_RNG_RESET] = 0x10;
	regs[RPIRNG_RBG_RESET] = 0x20;
	rpirngHwReset(regs);
	CHECK(regs[RPIRNG_STATUS] == 0xffffffffU);
	CHECK((regs[RPIRNG_RNG_RESET] & RPIRNG_RESET_BIT) == 0);
	CHECK((regs[RPIRNG_RBG_RESET] & RPIRNG_RESET_BIT) == 0);
	CHECK(regs[RPIRNG_RNG_RESET] == 0x10);
	CHECK(regs[RPIRNG_RBG_RESET] == 0x20);
	CHECK(regs[RPIRNG_CTRL] == ((3U << RPIRNG_CTRL_DIV_SHIFT) | 0x0155U));

	/* No enable bits before: all 13 afterwards. */
	setBlock(2U << RPIRNG_CTRL_DIV_SHIFT, 0);
	rpirngHwReset(regs);
	CHECK(regs[RPIRNG_CTRL] == ((2U << RPIRNG_CTRL_DIV_SHIFT) | 0x1fffU));
}

static void
testRead(void)
{
	struct rpirngStat st;
	unsigned char buf[16];
	unsigned char want[4];
	unsigned int n, i;
	static const unsigned int sizes[] = { 1, 2, 3, 5, 7 };
	uint32_t word = DATA_WORD;

	memcpy(want, &word, sizeof(want));

	/* Count 0 touches nothing, even a failed block. */
	setBlock(0x1fffU, 4);
	regs[RPIRNG_STATUS] = RPIRNG_STATUS_LOCKOUT;
	memset(&st, 0, sizeof(st));
	CHECK(rpirngHwRead(regs, buf, 0, &st) == 0);
	CHECK(st.bytes == 0 && st.resets == 0 && st.empty == 0);
	CHECK(regs[RPIRNG_STATUS] == RPIRNG_STATUS_LOCKOUT);

	/* Failed status: reset and count. */
	CHECK(rpirngHwRead(regs, buf, 4, &st) == 0);
	CHECK(st.resets == 1 && st.empty == 0 && st.bytes == 0);
	CHECK(regs[RPIRNG_STATUS] == 0xffffffffU);

	/* Warm-up not done: at the limit and below. */
	setBlock(0x1fffU, 4);
	memset(&st, 0, sizeof(st));
	regs[RPIRNG_BIT_COUNT] = RPIRNG_WARMUP_BITS;
	CHECK(rpirngHwRead(regs, buf, 4, &st) == 0);
	regs[RPIRNG_BIT_COUNT] = 0;
	CHECK(rpirngHwRead(regs, buf, 4, &st) == 0);
	CHECK(st.empty == 2 && st.bytes == 0);

	/* One bit past the limit delivers. */
	regs[RPIRNG_BIT_COUNT] = RPIRNG_WARMUP_BITS + 1;
	CHECK(rpirngHwRead(regs, buf, 4, &st) == 4);
	CHECK(memcmp(buf, want, 4) == 0);

	/* FIFO empty. */
	setBlock(0x1fffU, 0);
	memset(&st, 0, sizeof(st));
	CHECK(rpirngHwRead(regs, buf, 4, &st) == 0);
	CHECK(st.empty == 1 && st.bytes == 0);

	/* Limited by the FIFO count; upper bits are the threshold. */
	setBlock(0x1fffU, (2U << RPIRNG_FIFO_THRESHOLD_SHIFT) | 2U);
	memset(&st, 0, sizeof(st));
	memset(buf, 0xaa, sizeof(buf));
	CHECK(rpirngHwRead(regs, buf, 16, &st) == 8);
	CHECK(memcmp(buf, want, 4) == 0 && memcmp(buf + 4, want, 4) == 0);
	CHECK(buf[8] == 0xaa);
	CHECK(st.bytes == 8);

	/* Limited by the requested bytes. */
	setBlock(0x1fffU, 10);
	memset(&st, 0, sizeof(st));
	CHECK(rpirngHwRead(regs, buf, 8, &st) == 8);
	CHECK(st.bytes == 8);

	/* Partial last word: only the bytes asked for, guard intact. */
	for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
		n = sizes[i];
		setBlock(0x1fffU, 10);
		memset(&st, 0, sizeof(st));
		memset(buf, 0xaa, sizeof(buf));
		CHECK(rpirngHwRead(regs, buf, n, &st) == n);
		CHECK(memcmp(buf, want, n < 4 ? n : 4) == 0);
		CHECK(n < 5 || memcmp(buf + 4, want, n - 4) == 0);
		CHECK(buf[n] == 0xaa);
		CHECK(st.bytes == n);
	}

	/* Bytes accumulate over reads. */
	setBlock(0x1fffU, 10);
	memset(&st, 0, sizeof(st));
	CHECK(rpirngHwRead(regs, buf, 3, &st) == 3);
	CHECK(rpirngHwRead(regs, buf, 4, &st) == 4);
	CHECK(st.bytes == 7);
}

int
main(void)
{

	testInit();
	testFailed();
	testReset();
	testRead();
	return (CHECK_DONE("test_rng"));
}
