/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rpiclk/rpiclk_calc.c and rpiclk_hw.c. */

#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include "check.h"
#include "rpiclk_calc.h"
#include "rpiclk_hw.h"

static const struct rpisocGpclkProfile zero = { 19200000u, 500000000u };
static const struct rpisocGpclkProfile pi4 = { 54000000u, 0 };

static struct rpiclkCfg
mk(uint32_t src, uint32_t mash, uint32_t divi, uint32_t divf, bool en)
{
	struct rpiclkCfg c = { src, mash, divi, divf, false, en };

	return (c);
}

static void
testWords(void)
{
	struct rpiclkCfg c = mk(6, 3, 0x123, 0x2ab, true), p;

	CHECK(rpiclkCtlOff(0) == 0x70 && rpiclkDivOff(0) == 0x74);
	CHECK(rpiclkCtlOff(1) == 0x78 && rpiclkDivOff(1) == 0x7c);
	CHECK(rpiclkCtlOff(2) == 0x80 && rpiclkDivOff(2) == 0x84);
	CHECK(rpiclkCtlOff(3) == 0 && rpiclkDivOff(3) == 0);
	CHECK(RPICLK_CTL_BASE + RPICLK_UNITS * RPICLK_UNIT_STRIDE ==
	    0x70 + RPICLK_WINDOW_LEN);

	CHECK(rpiclkCtlWord(&c, true) == (0x5a000000u | (3u << 9) | 0x10 | 6));
	CHECK(rpiclkCtlWord(&c, false) == (0x5a000000u | (3u << 9) | 6));
	c.flip = true;
	CHECK(rpiclkCtlWord(&c, false) == (0x5a000000u | 0x100 | (3u << 9) | 6));
	CHECK(rpiclkDivWord(&c) == (0x5a000000u | (0x123u << 12) | 0x2ab));
	/* Fields wider than their place are cut, the password stays. */
	c = mk(0x1f, 7, 0x1fff, 0x1fff, false);
	CHECK(rpiclkCtlWord(&c, false) == (0x5a000000u | (3u << 9) | 0xf));
	CHECK(rpiclkDivWord(&c) == (0x5a000000u | (0xfffu << 12) | 0xfff));

	rpiclkParse(0x5a000000u | 0x100 | (2u << 9) | 0x10 | 0x80 | 1,
	    (0x5au << 24) | (35u << 12) | 492, &p);
	CHECK(p.src == 1 && p.mash == 2 && p.flip && p.enable &&
	    p.divi == 35 && p.divf == 492);
	rpiclkParse(0, 0, &p);
	CHECK(p.src == 0 && p.mash == 0 && !p.flip && !p.enable &&
	    p.divi == 0 && p.divf == 0);
	CHECK(rpiclkBusy(0x80) && !rpiclkBusy(0x10));
}

static void
testSources(void)
{
	uint32_t s = 99;

	CHECK(strcmp(rpiclkSrcName(0), "gnd") == 0);
	CHECK(strcmp(rpiclkSrcName(1), "osc") == 0);
	CHECK(strcmp(rpiclkSrcName(4), "plla") == 0);
	CHECK(strcmp(rpiclkSrcName(5), "pllc") == 0);
	CHECK(strcmp(rpiclkSrcName(6), "plld") == 0);
	CHECK(strcmp(rpiclkSrcName(7), "hdmi") == 0);
	CHECK(strcmp(rpiclkSrcName(15), "gnd") == 0);
	CHECK(strcmp(rpiclkSrcName(16), "unknown") == 0);

	CHECK(rpiclkSrcParse("osc", &s) == 0 && s == 1);
	CHECK(rpiclkSrcParse("plld", &s) == 0 && s == 6);
	s = 99;
	CHECK(rpiclkSrcParse("plla", &s) == EINVAL && s == 99);
	CHECK(rpiclkSrcParse("", &s) == EINVAL);

	CHECK(rpiclkSrcHz(&zero, 1) == 19200000u);
	CHECK(rpiclkSrcHz(&zero, 6) == 500000000u);
	CHECK(rpiclkSrcHz(&pi4, 1) == 54000000u);
	CHECK(rpiclkSrcHz(&pi4, 6) == 0);
	CHECK(rpiclkSrcHz(&zero, 4) == 0 && rpiclkSrcHz(&zero, 7) == 0);
}

/*
 * The datasheet's Table 6-33 rows: 650 MHz, target 18.32 MHz, DIVI 35;
 * DIVF 1968 is 0.48 in 1/4096 (the table's 492 is a 1/1024 figure).
 */
static void
testMaths(void)
{
	struct rpiclkCfg c = mk(6, 0, 35, 1968, true);

	CHECK(rpiclkMinDivi(0) == 1 && rpiclkMinDivi(1) == 2 &&
	    rpiclkMinDivi(2) == 3 && rpiclkMinDivi(3) == 5);
	CHECK(rpiclkMinDivi(4) == 0);

	CHECK(rpiclkAvgHz(650000000u, &c) == 18571428u);	/* 18.57 */
	CHECK(rpiclkMaxHz(650000000u, &c) == 18571428u);
	c.mash = 1;
	CHECK(rpiclkAvgHz(650000000u, &c) > 18310000u &&
	    rpiclkAvgHz(650000000u, &c) < 18330000u);	/* 18.32 */
	CHECK(rpiclkMaxHz(650000000u, &c) == 18571428u);
	c.mash = 2;
	CHECK(rpiclkMaxHz(650000000u, &c) == 19117647u);	/* 19.12 */
	c.mash = 3;
	CHECK(rpiclkMaxHz(650000000u, &c) == 20312500u);	/* 20.31 */
	/* 200 MHz, DIVI 10, MASH 3: 28.57 MHz, the table's "error" row. */
	c = mk(6, 3, 10, 939, true);
	CHECK(rpiclkMaxHz(200000000u, &c) == 28571428u);
	c.mash = 2;
	CHECK(rpiclkMaxHz(200000000u, &c) == 22222222u);
	/* A divisor at or below the drop, or DIVI 0, has no maximum. */
	c = mk(6, 3, 3, 0, true);
	CHECK(rpiclkMaxHz(200000000u, &c) == 0);
	c = mk(6, 0, 0, 0, true);
	CHECK(rpiclkMaxHz(200000000u, &c) == 0 && rpiclkAvgHz(1000, &c) == 0);
	c = mk(6, 9, 4, 0, true);
	CHECK(rpiclkMaxHz(200000000u, &c) == 50000000u);	/* count ignored */
}

static void
testCheck(void)
{
	struct rpiclkCfg c;

	c = mk(1, 0, 1, 0, true);
	CHECK(rpiclkCheck(19200000u, &c) == 0);	/* integer: no 25 MHz rule */
	c = mk(1, 0, 0, 0, true);
	CHECK(rpiclkCheck(19200000u, &c) == EINVAL);
	c = mk(1, 0, 4096, 0, true);
	CHECK(rpiclkCheck(19200000u, &c) == ERANGE);
	c = mk(1, 0, 4095, 0, true);
	CHECK(rpiclkCheck(19200000u, &c) == 0);
	c = mk(1, 1, 1, 0, true);
	CHECK(rpiclkCheck(19200000u, &c) == EINVAL);	/* min DIVI 2 */
	c = mk(1, 2, 2, 0, true);
	CHECK(rpiclkCheck(19200000u, &c) == EINVAL);
	c = mk(1, 3, 4, 0, true);
	CHECK(rpiclkCheck(19200000u, &c) == EINVAL);
	c = mk(1, 3, 5, 0, true);
	CHECK(rpiclkCheck(19200000u, &c) == 0);	/* 19.2 / 2 = 9.6 MHz */
	c = mk(1, 1, 2, 4096, true);
	CHECK(rpiclkCheck(19200000u, &c) == EINVAL);	/* DIVF over 4095 */
	c = mk(1, 1, 2, 4095, true);
	CHECK(rpiclkCheck(19200000u, &c) == 0);
	c = mk(1, 4, 5, 0, true);
	CHECK(rpiclkCheck(19200000u, &c) == EINVAL);
	c = mk(1, 1, 5, 0, true);
	CHECK(rpiclkCheck(0, &c) == EINVAL);
	/* PLLD 500 MHz, MASH 1, DIVI 20: max 25 MHz exactly, accepted. */
	c = mk(6, 1, 20, 0, true);
	CHECK(rpiclkCheck(500000000u, &c) == 0);
	c = mk(6, 1, 19, 0, true);
	CHECK(rpiclkCheck(500000000u, &c) == ERANGE);
	/* MASH 3 at DIVI 23: spreads up to 500/20 = 25 MHz, accepted. */
	c = mk(6, 3, 23, 0, true);
	CHECK(rpiclkCheck(500000000u, &c) == 0);
	c = mk(6, 3, 22, 0, true);
	CHECK(rpiclkCheck(500000000u, &c) == ERANGE);
	/* Integer mode from PLLD at DIVI 4: 125 MHz, the datasheet's top. */
	c = mk(6, 0, 4, 0, true);
	CHECK(rpiclkCheck(500000000u, &c) == 0);

	/* A change while off: only the source and the count are checked. */
	c = mk(1, 3, 0, 0, false);
	CHECK(rpiclkCheckChange(19200000u, &c) == 0);
	CHECK(rpiclkCheckChange(0, &c) == EINVAL);
	c.mash = 4;
	CHECK(rpiclkCheckChange(19200000u, &c) == EINVAL);
	/* While running the whole check applies. */
	c = mk(1, 3, 0, 0, true);
	CHECK(rpiclkCheckChange(19200000u, &c) == EINVAL);
	c = mk(1, 3, 5, 0, true);
	CHECK(rpiclkCheckChange(19200000u, &c) == 0);
}

static void
testCalc(void)
{
	struct rpiclkCfg c;
	uint64_t i;

	/* 1 MHz from 19.2 MHz, integer: 19.2 rounds to 19. */
	c = mk(1, 0, 0, 7, true);
	CHECK(rpiclkCalc(19200000u, 1000000u, &c) == 0);
	CHECK(c.divi == 19 && c.divf == 0 && c.src == 1 && c.enable);
	/* Rounds up: 19.2 MHz / 7 MHz = 2.74 -> 3. */
	CHECK(rpiclkCalc(19200000u, 7000000u, &c) == 0 && c.divi == 3);
	/* 1 MHz with MASH 1: 19.2 = 19 + 819/4096 (19.19995). */
	c = mk(1, 1, 0, 0, false);
	CHECK(rpiclkCalc(19200000u, 1000000u, &c) == 0);
	CHECK(c.divi == 19 && c.divf == 819);
	CHECK(rpiclkAvgHz(19200000u, &c) > 999900u &&
	    rpiclkAvgHz(19200000u, &c) < 1000100u);
	/*
	 * 650 MHz to 18.32 MHz: DIVI 35, DIVF 1968 in 1/4096 (the
	 * datasheet's table 6-33 gives 492, a 1/1024 figure).
	 */
	c = mk(6, 3, 0, 0, false);
	CHECK(rpiclkCalc(650000000u, 18320000u, &c) == 0);
	CHECK(c.divi == 35 && c.divf == 1968);
	/* The Pi 3 B firmware's GP2: osc / (585 + 3840/4096) = 32768 Hz [M]. */
	c = mk(1, 1, 585, 3840, true);
	CHECK(rpiclkAvgHz(19200000u, &c) == 32768u);
	CHECK(rpiclkCheck(19200000u, &c) == 0);
	/* The target is 0, the source unknown, the count bad. */
	CHECK(rpiclkCalc(19200000u, 0, &c) == EINVAL);
	CHECK(rpiclkCalc(0, 1000, &c) == EINVAL);
	c.mash = 4;
	CHECK(rpiclkCalc(19200000u, 1000, &c) == EINVAL);
	/* Too fast for the MASH minimum; too slow for 12 bits; over 25 MHz. */
	c = mk(1, 3, 0, 0, false);
	CHECK(rpiclkCalc(19200000u, 10000000u, &c) == EINVAL);
	c = mk(1, 0, 0, 0, false);
	CHECK(rpiclkCalc(19200000u, 4000u, &c) == ERANGE);
	c = mk(1, 0, 0, 0, false);
	CHECK(rpiclkCalc(19200000u, 40000000u, &c) == EINVAL);
	c = mk(6, 1, 0, 0, false);
	CHECK(rpiclkCalc(500000000u, 25000000u, &c) == 0);
	CHECK(c.divi == 20 && c.divf == 0);
	CHECK(rpiclkCalc(500000000u, 26000000u, &c) == ERANGE);
	/* The rate stays within half a divider step over a sweep. */
	for (i = 100000; i < 9600000; i += 99991) {
		c = mk(1, 1, 0, 0, false);
		CHECK(rpiclkCalc(19200000u, (uint32_t)i, &c) == 0);
		CHECK(rpiclkAvgHz(19200000u, &c) >= i - i / 500 &&
		    rpiclkAvgHz(19200000u, &c) <= i + i / 500);
	}
}

static void
testRules(void)
{
	struct rpiclkCfg a = mk(1, 0, 19, 0, true), b = a;

	{
		struct rpiclkCfg off = { .enable = false }, on = { .enable = true };

		CHECK(rpiclkCheckControl(0, &off) == EPERM);
		CHECK(rpiclkCheckControl(0, &on) == EPERM);
		CHECK(rpiclkCheckControl(1, &off) == 0);
		/* A clock the firmware runs (Pi 3 B GP1, GP2) stays read only. */
		CHECK(rpiclkCheckControl(1, &on) == EBUSY);
	}
	CHECK(!rpiclkNeedsRestore(false, &a, &b));
	CHECK(!rpiclkNeedsRestore(true, &a, &b));
	b.src = 6;
	CHECK(rpiclkNeedsRestore(true, &a, &b) && !rpiclkNeedsRestore(false, &a, &b));
	b = a; b.mash = 1;
	CHECK(rpiclkNeedsRestore(true, &a, &b));
	b = a; b.divi = 20;
	CHECK(rpiclkNeedsRestore(true, &a, &b));
	b = a; b.divf = 1;
	CHECK(rpiclkNeedsRestore(true, &a, &b));
	b = a; b.flip = true;
	CHECK(rpiclkNeedsRestore(true, &a, &b));
	b = a; b.enable = false;
	CHECK(rpiclkNeedsRestore(true, &a, &b));
}

static void
testTranslate(void)
{
	uint64_t p = 0;
	/* BCM2835 family: 0x7e000000 -> 0x3f000000, 16 MiB; local block. */
	const uint32_t r35[] = { 0x7e000000, 0x3f000000, 0x01000000,
	    0x40000000, 0x40000000, 0x00040000 };
	/* BCM2711: 1 child cell, 2 parent cells, 1 size cell. */
	const uint32_t r11[] = { 0x7e000000, 0x0, 0xfe000000, 0x01800000 };
	/* Two cells each, high bits set. */
	const uint32_t r22[] = { 0x0, 0x7e000000, 0x10, 0x0, 0x0, 0x01000000 };

	CHECK(rpiclkTranslate(0x7e101070, 0x7e000000, 0x3f000000, 0x1000000, &p) &&
	    p == 0x3f101070);
	p = 5;
	CHECK(!rpiclkTranslate(0x7d000000, 0x7e000000, 0x3f000000, 0x1000000, &p));
	CHECK(!rpiclkTranslate(0x7f000000, 0x7e000000, 0x3f000000, 0x1000000, &p));
	CHECK(p == 5);

	CHECK(rpiclkRangesTranslate(r35, 6, 1, 1, 1, 0x7e101070, &p) &&
	    p == 0x3f101070);
	CHECK(rpiclkRangesTranslate(r35, 6, 1, 1, 1, 0x40000010, &p) &&
	    p == 0x40000010);
	CHECK(!rpiclkRangesTranslate(r35, 6, 1, 1, 1, 0x50000000, &p));
	CHECK(rpiclkRangesTranslate(r11, 4, 1, 2, 1, 0x7e101070, &p) &&
	    p == 0xfe101070);
	CHECK(rpiclkRangesTranslate(r22, 6, 2, 2, 2, 0x7e000020, &p) &&
	    p == 0x10 * 0x100000000ULL + 0x20);
	/* Empty ranges: identity.  Bad counts or a short property: no. */
	CHECK(rpiclkRangesTranslate(NULL, 0, 1, 1, 1, 0x1234, &p) && p == 0x1234);
	CHECK(!rpiclkRangesTranslate(r35, 5, 1, 1, 1, 0x7e101070, &p));
	CHECK(!rpiclkRangesTranslate(r35, 6, 0, 1, 1, 0x7e101070, &p));
	CHECK(!rpiclkRangesTranslate(r35, 6, 3, 1, 1, 0x7e101070, &p));
	CHECK(!rpiclkRangesTranslate(r35, 6, 1, 0, 1, 0x7e101070, &p));
	CHECK(!rpiclkRangesTranslate(r35, 6, 1, 3, 1, 0x7e101070, &p));
	CHECK(!rpiclkRangesTranslate(r35, 6, 1, 1, 0, 0x7e101070, &p));
	CHECK(!rpiclkRangesTranslate(r35, 6, 1, 1, 3, 0x7e101070, &p));
}

/* A model of the three clock generators and what was written to them. */
struct model {
	uint32_t	ctl[3], div[3];
	uint32_t	busyAfter;	/* polls before BUSY follows ENAB */
	bool		stuck;		/* BUSY never drops */
	bool		never;		/* BUSY never rises */
	uint32_t	wait[3];
	unsigned	delays;
	/* Log of writes: offset and value. */
	uint32_t	logOff[32], logVal[32];
	bool		logBusy[32];	/* BUSY at the time of the write */
	int		nLog;
	bool		wrongPasswd;
	int		nRead;
};

static uint32_t
mRead(void *ctx, uint32_t off)
{
	struct model *m = ctx;
	uint32_t u = (off - 0x70) / 8;

	m->nRead++;
	return ((off & 4) ? m->div[u] : m->ctl[u]);
}

static void
mWrite(void *ctx, uint32_t off, uint32_t val)
{
	struct model *m = ctx;
	uint32_t u = (off - 0x70) / 8, keep;

	if (m->nLog < 32) {
		m->logOff[m->nLog] = off;
		m->logVal[m->nLog] = val;
		m->logBusy[m->nLog++] = (m->ctl[u] & 0x80) != 0;
	}
	if ((val >> 24) != 0x5a) {
		m->wrongPasswd = true;
		return;
	}
	if (off & 4) {
		m->div[u] = val & 0xffffff;
		return;
	}
	keep = m->ctl[u] & 0x80;			/* BUSY is read-only */
	m->ctl[u] = (val & 0x71f) | keep;
	m->wait[u] = m->busyAfter;
}

/* Time passes: BUSY follows ENAB after `busyAfter` delays. */
static void
mDelay(void *ctx, unsigned us)
{
	struct model *m = ctx;
	uint32_t u;

	(void)us;
	m->delays++;
	for (u = 0; u < 3; u++) {
		bool enab = (m->ctl[u] & 0x10) != 0;
		bool busy = (m->ctl[u] & 0x80) != 0;

		if (enab == busy)
			continue;
		if (m->wait[u] > 0) {
			m->wait[u]--;
			continue;
		}
		if (enab && !m->never)
			m->ctl[u] |= 0x80;
		else if (!enab && !m->stuck)
			m->ctl[u] &= ~0x80u;
	}
}

static void
mInit(struct model *m, struct rpiclkOps *ops)
{

	memset(m, 0, sizeof(*m));
	ops->read = mRead;
	ops->write = mWrite;
	ops->delayUs = mDelay;
	ops->ctx = m;
}

static void
testHwRead(void)
{
	struct model m;
	struct rpiclkOps ops;
	struct rpiclkCfg c;
	bool busy = false;

	mInit(&m, &ops);
	m.ctl[1] = 0x80 | 0x10 | (2u << 9) | 6;
	m.div[1] = (35u << 12) | 492;
	CHECK(rpiclkHwRead(&ops, 1, &c, &busy) == 0 && busy);
	CHECK(c.src == 6 && c.mash == 2 && c.enable && c.divi == 35 &&
	    c.divf == 492);
	CHECK(rpiclkHwRead(&ops, 0, &c, NULL) == 0 && !c.enable);
	CHECK(rpiclkHwRead(&ops, 3, &c, &busy) == EINVAL);
	CHECK(rpiclkHwStop(&ops, 3) == EINVAL);
}

static void
testHwStop(void)
{
	struct model m;
	struct rpiclkOps ops;

	/* Already stopped: nothing written, one read to look. */
	mInit(&m, &ops);
	m.ctl[0] = 1;
	CHECK(rpiclkHwStop(&ops, 0) == 0 && m.nLog == 0);
	/* Running: ENAB cleared, SRC, MASH and FLIP kept, BUSY awaited. */
	mInit(&m, &ops);
	m.ctl[0] = 0x80 | 0x10 | 0x100 | (1u << 9) | 6;
	m.busyAfter = 3;
	CHECK(rpiclkHwStop(&ops, 0) == 0);
	CHECK(m.nLog == 1 && m.logOff[0] == 0x70 &&
	    m.logVal[0] == (0x5a000000u | 0x100 | (1u << 9) | 6));
	CHECK((m.ctl[0] & 0x80) == 0 && m.delays == 4);
	/* Stopping but still BUSY, ENAB already clear: written once, waited. */
	mInit(&m, &ops);
	m.ctl[2] = 0x80 | 1;
	CHECK(rpiclkHwStop(&ops, 2) == 0 && m.nLog == 1);
	/* BUSY that never drops: bounded, and no KILL (bit 5) is written. */
	mInit(&m, &ops);
	m.ctl[0] = 0x80 | 0x10 | 1;
	m.stuck = true;
	CHECK(rpiclkHwStop(&ops, 0) == ETIMEDOUT);
	CHECK(m.delays == RPICLK_POLLS && m.nLog == 1 &&
	    (m.logVal[0] & 0x20) == 0);
}

static void
testHwApply(void)
{
	struct model m;
	struct rpiclkOps ops;
	struct rpiclkCfg c, r;
	int i;

	/* From off: DIV, then CTL without ENAB, then CTL with ENAB. */
	mInit(&m, &ops);
	m.busyAfter = 2;
	c = mk(1, 1, 19, 205, true);
	CHECK(rpiclkHwApply(&ops, 0, &c) == 0);
	CHECK(m.nLog == 3 && m.logOff[0] == 0x74 && m.logOff[1] == 0x70 &&
	    m.logOff[2] == 0x70);
	CHECK((m.logVal[1] & 0x10) == 0 && (m.logVal[2] & 0x10) != 0);
	CHECK(m.logVal[1] == (m.logVal[2] & ~0x10u));
	CHECK(!m.wrongPasswd);
	CHECK(rpiclkHwRead(&ops, 0, &r, NULL) == 0 && r.enable &&
	    r.src == 1 && r.mash == 1 && r.divi == 19 && r.divf == 205);
	CHECK((m.ctl[0] & 0x80) != 0);

	/* A running clock is stopped first; nothing but ENAB moves while BUSY. */
	m.nLog = 0;
	c = mk(6, 0, 125, 0, true);
	CHECK(rpiclkHwApply(&ops, 0, &c) == 0);
	CHECK(m.nLog == 4 && m.logVal[0] == (0x5a000000u | (1u << 9) | 1));
	for (i = 1; i < m.nLog; i++)
		CHECK(!m.logBusy[i]);	/* DIV and SRC/MASH written idle */
	CHECK(!m.wrongPasswd && m.div[0] == ((125u << 12)));

	/* Off: the registers are set, the clock stays stopped. */
	m.nLog = 0;
	c = mk(1, 0, 10, 0, false);
	CHECK(rpiclkHwApply(&ops, 0, &c) == 0);
	CHECK(m.nLog == 3 && (m.ctl[0] & 0x90) == 0 && (m.ctl[0] & 0xf) == 1);

	/* The other units are never written. */
	CHECK(m.ctl[1] == 0 && m.ctl[2] == 0 && m.div[1] == 0 && m.div[2] == 0);
	for (i = 0; i < m.nLog; i++)
		CHECK(m.logOff[i] == 0x70 || m.logOff[i] == 0x74);

	/* Unit 2 uses 0x80 and 0x84. */
	mInit(&m, &ops);
	c = mk(1, 0, 4, 0, true);
	CHECK(rpiclkHwApply(&ops, 2, &c) == 0 && m.logOff[0] == 0x84 &&
	    m.logOff[1] == 0x80);
	CHECK(rpiclkHwApply(&ops, 3, &c) == EINVAL);

	/* A stop that does not finish stops the apply before any write of DIV. */
	mInit(&m, &ops);
	m.ctl[0] = 0x80 | 0x10 | 1;
	m.stuck = true;
	CHECK(rpiclkHwApply(&ops, 0, &c) == ETIMEDOUT);
	CHECK(m.nLog == 1 && m.logOff[0] == 0x70);

	/* BUSY that never rises: ETIMEDOUT, registers left as written. */
	mInit(&m, &ops);
	m.never = true;
	CHECK(rpiclkHwApply(&ops, 0, &c) == ETIMEDOUT);
	CHECK(m.nLog == 3 && (m.ctl[0] & 0x10) != 0);
}

int
main(void)
{

	testWords();
	testSources();
	testMaths();
	testCheck();
	testCalc();
	testRules();
	testTranslate();
	testHwRead();
	testHwStop();
	testHwApply();
	return (CHECK_DONE("test_clk"));
}
