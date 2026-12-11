/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Host tests for driver/rpibscs: rpibscs_ring.c, rpibscs_hw.c,
 * rpibscs_pin.c and rpibscs_ranges.c.
 */

#include <stdint.h>
#include <string.h>

#include "check.h"
#include "rpibscs_hw.h"
#include "rpibscs_pin.h"
#include "rpibscs_reg.h"
#include "rpibscs_ranges.h"
#include "rpibscs_ring.h"

#define	REGS_WORDS	16

static volatile uint32_t regs[REGS_WORDS];

static void
testRegisters(void)
{

	CHECK(RPIBSCS_DR == 0 && RPIBSCS_RSR == 1 && RPIBSCS_SLV == 2);
	CHECK(RPIBSCS_CR == 3 && RPIBSCS_FR == 4 && RPIBSCS_IMSC == 6);
	CHECK(RPIBSCS_CR_EN == 1u && RPIBSCS_CR_I2C == 4u);
	CHECK(RPIBSCS_CR_BRK == 0x80u && RPIBSCS_CR_TXE == 0x100u);
	CHECK(RPIBSCS_CR_RXE == 0x200u);
	CHECK(RPIBSCS_FR_RXFE == 2u && RPIBSCS_FR_TXFF == 4u);
	CHECK(RPIBSCS_FSEL_ALT3 == 7u);
	CHECK(RPIBSCS_GPIO_BUS == 0x7e200000u);
}

static void
testRing(void)
{
	struct rpibscsRing r;
	uint8_t store[4], out[8];
	const uint8_t in[6] = { 1, 2, 3, 4, 5, 6 };
	uint8_t b;

	rpibscsRingInit(&r, store, sizeof(store));
	CHECK(rpibscsRingUsed(&r) == 0 && rpibscsRingFree(&r) == 4);
	CHECK(!rpibscsRingGet(&r, &b));
	CHECK(rpibscsRingPut(&r, 9) && rpibscsRingGet(&r, &b) && b == 9);

	/* Fills, refuses, keeps order across the wrap. */
	CHECK(rpibscsRingPutMany(&r, in, 6) == 4);
	CHECK(rpibscsRingFree(&r) == 0 && !rpibscsRingPut(&r, 7));
	CHECK(rpibscsRingGetMany(&r, out, 2) == 2 && out[0] == 1 && out[1] == 2);
	CHECK(rpibscsRingPutMany(&r, &in[4], 2) == 2);	/* wraps */
	CHECK(rpibscsRingGetMany(&r, out, 8) == 4);
	CHECK(out[0] == 3 && out[1] == 4 && out[2] == 5 && out[3] == 6);
	CHECK(rpibscsRingUsed(&r) == 0);

	CHECK(rpibscsRingPutMany(&r, in, 3) == 3);
	rpibscsRingClear(&r);
	CHECK(rpibscsRingUsed(&r) == 0 && rpibscsRingFree(&r) == 4);
	CHECK(rpibscsRingGetMany(&r, out, 0) == 0);

	/* A ring of no storage holds nothing and divides by nothing. */
	rpibscsRingInit(&r, store, 0);
	CHECK(!rpibscsRingPut(&r, 1) && !rpibscsRingGet(&r, &b));
}

static void
testWords(void)
{
	struct rpibscsFlags f;

	CHECK(rpibscsCtrlWord() == 0x305u);
	CHECK(!rpibscsAddrValid(0) && !rpibscsAddrValid(0x07));
	CHECK(rpibscsAddrValid(0x08) && rpibscsAddrValid(0x42) &&
	    rpibscsAddrValid(0x77));
	CHECK(!rpibscsAddrValid(0x78) && !rpibscsAddrValid(0x80) &&
	    !rpibscsAddrValid(0x142));

	/* Reset value: both FIFOs empty. */
	rpibscsFlagsDecode(RPIBSCS_FR_RXFE | RPIBSCS_FR_TXFE, &f);
	CHECK(f.rxEmpty && f.txEmpty && !f.rxFull && !f.txFull);
	CHECK(!f.rxBusy && !f.txBusy && f.rxLevel == 0 && f.txLevel == 0);
	rpibscsFlagsDecode(RPIBSCS_FR_RXFF | RPIBSCS_FR_TXFF |
	    RPIBSCS_FR_RXBUSY | RPIBSCS_FR_TXBUSY | (16u << 11) | (5u << 6),
	    &f);
	CHECK(!f.rxEmpty && !f.txEmpty && f.rxFull && f.txFull);
	CHECK(f.rxBusy && f.txBusy && f.rxLevel == 16 && f.txLevel == 5);
	rpibscsFlagsDecode(0xffffffffu, &f);
	CHECK(f.rxLevel == 31 && f.txLevel == 31);
}

static void
testStartStop(void)
{
	struct rpibscsSaved saved;

	memset((void *)regs, 0, sizeof(regs));
	regs[RPIBSCS_CR] = 0x40;
	regs[RPIBSCS_SLV] = 0x11;
	CHECK(rpibscsHwFree(regs));
	rpibscsHwSave(regs, &saved);
	CHECK(saved.cr == 0x40 && saved.slv == 0x11);

	regs[RPIBSCS_RSR] = 3;
	regs[RPIBSCS_IMSC] = 0xf;
	rpibscsHwStart(regs, 0x42);
	CHECK(regs[RPIBSCS_CR] == 0x305u && regs[RPIBSCS_SLV] == 0x42);
	CHECK(regs[RPIBSCS_RSR] == 0 && regs[RPIBSCS_IMSC] == 0);
	CHECK(!rpibscsHwFree(regs));

	rpibscsHwSetAddr(regs, 0x1ff);	/* only 7 bits reach the register */
	CHECK(regs[RPIBSCS_SLV] == 0x7f);
	rpibscsHwSetAddr(regs, 0x50);
	CHECK(regs[RPIBSCS_SLV] == 0x50);

	rpibscsHwStop(regs, &saved);
	CHECK(regs[RPIBSCS_CR] == 0x40 && regs[RPIBSCS_SLV] == 0x11);
	CHECK(rpibscsHwFree(regs));

	/* An enable bit in the saved word never comes back. */
	saved.cr = 0x305;
	rpibscsHwStop(regs, &saved);
	CHECK(regs[RPIBSCS_CR] == 0x304u);
}

static void
setPoll(uint32_t fr, uint32_t rsr)
{

	memset((void *)regs, 0, sizeof(regs));
	regs[RPIBSCS_FR] = fr;
	regs[RPIBSCS_RSR] = rsr;
	regs[RPIBSCS_DR] = 0x1a5;	/* bits above 7 are status */
}

static void
testPoll(void)
{
	struct rpibscsRing rx, tx;
	struct rpibscsStat st;
	uint8_t rxStore[64], txStore[64], b;

	rpibscsRingInit(&rx, rxStore, sizeof(rxStore));
	rpibscsRingInit(&tx, txStore, sizeof(txStore));

	/* Idle: RX empty, nothing queued. */
	memset(&st, 0, sizeof(st));
	setPoll(RPIBSCS_FR_RXFE | RPIBSCS_FR_TXFE, 0);
	rpibscsHwPoll(regs, &rx, &tx, &st);
	CHECK(rpibscsRingUsed(&rx) == 0 && st.rxBytes == 0 && st.txBytes == 0);
	CHECK(st.overruns == 0 && st.underruns == 0 && st.rxStalls == 0);
	CHECK(regs[RPIBSCS_DR] == 0x1a5);	/* DR untouched: a read pops */

	/* RX not empty: a burst, data masked to 8 bits. */
	setPoll(RPIBSCS_FR_TXFF, 0);
	rpibscsHwPoll(regs, &rx, &tx, &st);
	CHECK(st.rxBytes == RPIBSCS_BURST && rpibscsRingUsed(&rx) == 32);
	CHECK(rpibscsRingGet(&rx, &b) && b == 0xa5);
	rpibscsRingClear(&rx);

	/* RX ring full: bytes stay in the FIFO and are counted. */
	memset(&st, 0, sizeof(st));
	rpibscsRingInit(&rx, rxStore, 2);
	setPoll(RPIBSCS_FR_TXFF, 0);
	rpibscsHwPoll(regs, &rx, &tx, &st);
	CHECK(st.rxBytes == 2 && st.rxStalls == 1 && rpibscsRingUsed(&rx) == 2);
	rpibscsRingInit(&rx, rxStore, sizeof(rxStore));

	/* TX: queued bytes go out while the FIFO is not full. */
	memset(&st, 0, sizeof(st));
	rpibscsRingPutMany(&tx, (const uint8_t *)"abc", 3);
	setPoll(RPIBSCS_FR_RXFE | RPIBSCS_FR_TXFE, 0);
	rpibscsHwPoll(regs, &rx, &tx, &st);
	CHECK(st.txBytes == 3 && rpibscsRingUsed(&tx) == 0);
	CHECK(regs[RPIBSCS_DR] == 'c');

	/* TX FIFO full: nothing leaves the ring. */
	rpibscsRingPutMany(&tx, (const uint8_t *)"xyz", 3);
	setPoll(RPIBSCS_FR_RXFE | RPIBSCS_FR_TXFF, 0);
	rpibscsHwPoll(regs, &rx, &tx, &st);
	CHECK(st.txBytes == 3 && rpibscsRingUsed(&tx) == 3);

	/* More queued than one burst moves. */
	rpibscsRingClear(&tx);
	memset(txStore, 'q', sizeof(txStore));
	rpibscsRingPutMany(&tx, txStore, 40);
	setPoll(RPIBSCS_FR_RXFE, 0);
	rpibscsHwPoll(regs, &rx, &tx, &st);
	CHECK(rpibscsRingUsed(&tx) == 8);
	rpibscsRingClear(&tx);

	/* Errors are counted and cleared, each flag by itself and both. */
	memset(&st, 0, sizeof(st));
	setPoll(RPIBSCS_FR_RXFE, RPIBSCS_RSR_OE);
	rpibscsHwPoll(regs, &rx, &tx, &st);
	CHECK(st.overruns == 1 && st.underruns == 0 && regs[RPIBSCS_RSR] == 0);
	setPoll(RPIBSCS_FR_RXFE, RPIBSCS_RSR_UE);
	rpibscsHwPoll(regs, &rx, &tx, &st);
	CHECK(st.overruns == 1 && st.underruns == 1 && regs[RPIBSCS_RSR] == 0);
	setPoll(RPIBSCS_FR_RXFE, RPIBSCS_RSR_UE | RPIBSCS_RSR_OE);
	rpibscsHwPoll(regs, &rx, &tx, &st);
	CHECK(st.overruns == 2 && st.underruns == 2 && regs[RPIBSCS_RSR] == 0);
}

static void
testPins(void)
{
	static const uint8_t sda[2] = { 18, 19 };
	static const uint8_t pi4[4] = { 10, 11, 9, 8 };
	volatile uint32_t sel[6];
	unsigned int got = 99;

	memset((void *)sel, 0, sizeof(sel));
	/* GPIO18 is in word 1 at bits 24..26, GPIO19 at 27..29. */
	CHECK(rpibscsPinFunc(sel, 18) == 0);
	sel[1] = (7u << 24) | (7u << 27);
	CHECK(rpibscsPinFunc(sel, 18) == 7 && rpibscsPinFunc(sel, 19) == 7);
	CHECK(rpibscsPinFunc(sel, 17) == 0 && rpibscsPinFunc(sel, 20) == 0);
	CHECK(rpibscsPinsCheck(sel, sda, 2, 7, &got) == -1 && got == 99);

	/* PCM: alt0 is 4. */
	sel[1] = (4u << 24) | (7u << 27);
	CHECK(rpibscsPinsCheck(sel, sda, 2, 7, &got) == 0 && got == 4);
	sel[1] = (7u << 24) | (4u << 27);
	CHECK(rpibscsPinsCheck(sel, sda, 2, 7, &got) == 1 && got == 4);
	CHECK(rpibscsPinsCheck(sel, sda, 0, 7, &got) == -1);

	/* Pi 4: GPIO10 is word 1 bits 0..2, GPIO8 word 0 bits 24..26. */
	memset((void *)sel, 0, sizeof(sel));
	sel[1] = 7u | (7u << 3);
	sel[0] = (7u << 27);
	CHECK(rpibscsPinsCheck(sel, pi4, 3, 7, &got) == -1);
	CHECK(rpibscsPinsCheck(sel, pi4, 4, 7, &got) == 3 && got == 0);

	CHECK(strcmp(rpibscsFuncName(0), "input") == 0);
	CHECK(strcmp(rpibscsFuncName(1), "output") == 0);
	CHECK(strcmp(rpibscsFuncName(4), "alt0") == 0);
	CHECK(strcmp(rpibscsFuncName(5), "alt1") == 0);
	CHECK(strcmp(rpibscsFuncName(6), "alt2") == 0);
	CHECK(strcmp(rpibscsFuncName(7), "alt3") == 0);
	CHECK(strcmp(rpibscsFuncName(3), "alt4") == 0);
	CHECK(strcmp(rpibscsFuncName(2), "alt5") == 0);
	CHECK(strcmp(rpibscsFuncName(8), "?") == 0);
}

static void
testRanges(void)
{
	/* Pi 4 shape: 1 child cell, 2 parent cells, 1 size cell. */
	static const uint32_t r4[] = {
		0x7e000000, 0x0, 0xfe000000, 0x01800000,
		0x7c000000, 0x0, 0xfc000000, 0x02000000,
	};
	/* Pi 3 shape: all one cell. */
	static const uint32_t r3[] = { 0x7e000000, 0x3f000000, 0x01000000 };
	/* Two cells everywhere, a high parent address. */
	static const uint32_t r2[] = {
		0x0, 0x7e000000, 0x4, 0x7e000000, 0x01800000,
	};
	uint64_t phys = 0;

	CHECK(rpibscsRangesTranslate(r4, 8, 1, 2, 1, 0x7e214000u, &phys));
	CHECK(phys == 0xfe214000ULL);
	CHECK(rpibscsRangesTranslate(r4, 8, 1, 2, 1, 0x7c000010u, &phys));
	CHECK(phys == 0xfc000010ULL);
	CHECK(rpibscsRangesTranslate(r3, 3, 1, 1, 1, 0x7e200000u, &phys));
	CHECK(phys == 0x3f200000ULL);
	CHECK(rpibscsRangesTranslate(r2, 5, 2, 2, 1, 0x7e214000u, &phys));
	CHECK(phys == 0x47e214000ULL);

	/* Edges: the first and the last byte, then one past. */
	CHECK(rpibscsRangesTranslate(r3, 3, 1, 1, 1, 0x7e000000u, &phys) &&
	    phys == 0x3f000000ULL);
	CHECK(rpibscsRangesTranslate(r3, 3, 1, 1, 1, 0x7effffffu, &phys) &&
	    phys == 0x3fffffffULL);
	phys = 5;
	CHECK(!rpibscsRangesTranslate(r3, 3, 1, 1, 1, 0x7f000000u, &phys));
	CHECK(!rpibscsRangesTranslate(r3, 3, 1, 1, 1, 0x7dffffffu, &phys));
	CHECK(phys == 5);

	/* No entry, a truncated entry, bad cell counts. */
	CHECK(!rpibscsRangesTranslate(r3, 0, 1, 1, 1, 0x7e214000u, &phys));
	CHECK(!rpibscsRangesTranslate(r3, 2, 1, 1, 1, 0x7e214000u, &phys));
	CHECK(!rpibscsRangesTranslate(r3, 3, 0, 1, 1, 0x7e214000u, &phys));
	CHECK(!rpibscsRangesTranslate(r3, 3, 1, 3, 1, 0x7e214000u, &phys));
	CHECK(!rpibscsRangesTranslate(r3, 3, 1, 1, 0, 0x7e214000u, &phys));
}

int
main(void)
{

	testRegisters();
	testRing();
	testWords();
	testStartStop();
	testPoll();
	testPins();
	testRanges();
	return (CHECK_DONE("test_bscs"));
}
