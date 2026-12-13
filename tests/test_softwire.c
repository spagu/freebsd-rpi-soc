/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Host tests for tools/softwire: the pull sequences, the mirror loop, the
 * bit-banged I2C master against a simulated slave, the argument parsing
 * and the text buffer.
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "softwire_args.h"
#include "softwire_i2c.h"
#include "softwire_mirror.h"
#include "softwire_pull.h"
#include "softwire_text.h"

/* ---- text -------------------------------------------------------------- */

static void
testText(void)
{
	struct softwireText t;
	char big[32], small[6];

	softwireTextInit(&t, big, sizeof(big));
	softwireTextStr(&t, "n=");
	softwireTextNum(&t, 0);
	softwireTextStr(&t, ",");
	softwireTextNum(&t, 18446744073709551615ull);
	softwireTextStr(&t, ",");
	softwireTextHex(&t, 0xa5);
	CHECK(strcmp(big, "n=0,18446744073709551615,a5") == 0);

	softwireTextInit(&t, small, sizeof(small));
	softwireTextStr(&t, "abcdefgh");
	CHECK(strcmp(small, "abcde") == 0);
	softwireTextHex(&t, 0x12);
	softwireTextNum(&t, 42);
	CHECK(strcmp(small, "abcde") == 0);
}

/* ---- pull -------------------------------------------------------------- */

static uint32_t regs[64];
static unsigned int waitCalls;
static uint32_t snapPud[8], snapClk[8], snapFsel[8];
static uint32_t lastPud;	/* GPPUD at the second wait: the pull applied */
static uint32_t lastClk;

static void
fakeWait(void *arg)
{

	(void)arg;
	if (waitCalls < 8) {
		snapPud[waitCalls] = regs[SOFTWIRE_GPPUD];
		snapClk[waitCalls] = regs[SOFTWIRE_GPPUDCLK0];
		snapFsel[waitCalls] = regs[1];
	}
	if ((waitCalls & 1) == 1) {
		lastPud = regs[SOFTWIRE_GPPUD];
		lastClk = regs[SOFTWIRE_GPPUDCLK0];
	}
	waitCalls++;
}

static void
resetRegs(void)
{

	memset(regs, 0, sizeof(regs));
	waitCalls = 0;
	lastPud = 99;
	lastClk = 0;
}

static void
setFsel(unsigned int pin, unsigned int func)
{

	regs[pin / 10] &= ~(7u << ((pin % 10) * 3));
	regs[pin / 10] |= func << ((pin % 10) * 3);
}

static void
testBoards(void)
{
	const struct softwireBoard *b;

	b = softwireBoardFind(RPISOC_BOARD_PI4);
	CHECK(b != NULL && b->scheme == SOFTWIRE_SCHEME_BCM2711);
	CHECK(b != NULL && b->allowMask ==
	    (0xfull << 8 | 0xfull << 18));
	b = softwireBoardFind(RPISOC_BOARD_ZERO2W);
	CHECK(b != NULL && b->scheme == SOFTWIRE_SCHEME_BCM2835);
	CHECK(b != NULL && b->allowMask == 0xfull << 18);
	CHECK(softwireBoardFind(RPISOC_BOARD_PI3) != NULL);
	CHECK(softwireBoardFind(RPISOC_BOARD_PI2) != NULL);
	CHECK(softwireBoardFind(RPISOC_BOARD_PI5) == NULL);
	CHECK(softwireBoardFind((enum rpisocBoard)99) == NULL);
}

static void
testPinCheck(void)
{
	struct softwirePull p;

	resetRegs();
	softwirePullInit(&p, regs, softwireBoardFind(RPISOC_BOARD_ZERO2W),
	    fakeWait, NULL);
	CHECK(softwirePinCheck(&p, 19) == SOFTWIRE_OK);	/* input */
	setFsel(19, 3);					/* alt4 */
	CHECK(softwirePinCheck(&p, 19) == SOFTWIRE_OK);
	setFsel(19, 1);					/* output */
	CHECK(softwirePinCheck(&p, 19) == SOFTWIRE_E_OUTPUT);
	CHECK(softwirePinCheck(&p, 17) == SOFTWIRE_E_PIN);
	CHECK(softwirePinCheck(&p, 10) == SOFTWIRE_E_PIN);	/* Pi 4 only */
	CHECK(softwirePinCheck(&p, 22) == SOFTWIRE_E_PIN);
	CHECK(softwirePinCheck(&p, 64) == SOFTWIRE_E_PIN);
	CHECK(softwirePinCheck(&p, 200) == SOFTWIRE_E_PIN);
	softwirePullInit(&p, regs, softwireBoardFind(RPISOC_BOARD_PI4),
	    fakeWait, NULL);
	setFsel(10, 7);
	CHECK(softwirePinCheck(&p, 10) == SOFTWIRE_OK);
	CHECK(softwirePinCheck(&p, 12) == SOFTWIRE_E_PIN);
}

/* The pin is an output while its pull changes, then alt3 again. */
static void
testDrive(void)
{
	struct softwirePull p;

	resetRegs();
	softwirePullInit(&p, regs, softwireBoardFind(RPISOC_BOARD_PI3),
	    fakeWait, NULL);
	setFsel(18, 7);
	setFsel(19, 7);
	softwireDrive(&p, 19, 1);
	CHECK(regs[SOFTWIRE_GPSET0] == 1u << 19);
	CHECK(regs[SOFTWIRE_GPCLR0] == 0);
	CHECK(snapFsel[0] == (7u << 24 | 1u << 27));
	CHECK(snapFsel[1] == snapFsel[0] && snapPud[1] == 2);
	CHECK(regs[1] == (7u << 24 | 7u << 27));
	softwireDrive(&p, 19, 0);
	CHECK(regs[SOFTWIRE_GPCLR0] == 1u << 19);
	CHECK(snapFsel[2] == (7u << 24 | 1u << 27) && snapPud[3] == 1);
	CHECK(regs[1] == (7u << 24 | 7u << 27));
	CHECK(p.used == 1ull << 19);
}

static void
testPull2835(void)
{
	struct softwirePull p;

	resetRegs();
	softwirePullInit(&p, regs, softwireBoardFind(RPISOC_BOARD_PI3),
	    fakeWait, NULL);
	CHECK(p.used == 0 && p.saved[0] == 0);
	softwirePullSet(&p, 19, SOFTWIRE_PULL_UP);
	/* GPPUD written, wait, clock bit written, wait, both cleared. */
	CHECK(waitCalls == 2);
	CHECK(snapPud[0] == 2 && snapClk[0] == 0);
	CHECK(snapPud[1] == 2 && snapClk[1] == (1u << 19));
	CHECK(regs[SOFTWIRE_GPPUD] == 0 && regs[SOFTWIRE_GPPUDCLK0] == 0);
	CHECK(p.used == (1ull << 19));
	softwirePullSet(&p, 20, SOFTWIRE_PULL_DOWN);
	CHECK(snapPud[3] == 1 && snapClk[3] == (1u << 20));
	CHECK(p.used == ((1ull << 19) | (1ull << 20)));
	softwirePullRelease(&p);
	CHECK(waitCalls == 8);
	CHECK(snapPud[5] == 0 && snapClk[5] == (1u << 19));
	CHECK(snapPud[7] == 0 && snapClk[7] == (1u << 20));
	CHECK(p.used == 0);
	softwirePullRelease(&p);	/* twice: nothing more */
	CHECK(waitCalls == 8);
}

static void
testPull2711(void)
{
	struct softwirePull p;

	resetRegs();
	regs[SOFTWIRE_PUP0 + 1] = 0xffffffffu;	/* pins 16 to 31: all 3 */
	regs[SOFTWIRE_PUP0 + 0] = 0x00200000u;	/* pin 10: down (2) */
	softwirePullInit(&p, regs, softwireBoardFind(RPISOC_BOARD_PI4),
	    fakeWait, NULL);
	CHECK(p.saved[1] == 0xffffffffu && p.saved[0] == 0x00200000u);
	softwirePullSet(&p, 19, SOFTWIRE_PULL_UP);
	CHECK(((regs[SOFTWIRE_PUP0 + 1] >> 6) & 3) == 1);
	CHECK(regs[SOFTWIRE_PUP0 + 1] == (0xffffffffu & ~(3u << 6)) + (1u << 6));
	softwirePullSet(&p, 19, SOFTWIRE_PULL_DOWN);
	CHECK(((regs[SOFTWIRE_PUP0 + 1] >> 6) & 3) == 2);
	softwirePullSet(&p, 10, SOFTWIRE_PULL_OFF);
	CHECK(((regs[SOFTWIRE_PUP0 + 0] >> 20) & 3) == 0);
	CHECK(waitCalls == 0);
	/* Someone else changes pin 8; release leaves it alone. */
	regs[SOFTWIRE_PUP0 + 0] |= 1u << 16;
	softwirePullRelease(&p);
	CHECK(((regs[SOFTWIRE_PUP0 + 1] >> 6) & 3) == 3);
	CHECK(((regs[SOFTWIRE_PUP0 + 0] >> 20) & 3) == 2);
	CHECK(((regs[SOFTWIRE_PUP0 + 0] >> 16) & 3) == 1);
	CHECK(p.used == 0);
}

static void
testLevel(void)
{
	struct softwirePull p;

	resetRegs();
	softwirePullInit(&p, regs, softwireBoardFind(RPISOC_BOARD_PI3),
	    fakeWait, NULL);
	regs[SOFTWIRE_GPLEV0] = 1u << 19;
	CHECK(softwireLevel(&p, 19) == 1);
	CHECK(softwireLevel(&p, 20) == 0);
	regs[SOFTWIRE_GPLEV0 + 1] = 1u << 1;	/* pin 33 */
	CHECK(softwireLevel(&p, 33) == 1);
}

/* ---- mirror ------------------------------------------------------------ */

struct mirrorSim {
	uint64_t	t;		/* ns, advances 100 per now() */
	unsigned int	calls;
	unsigned int	flipAt[4];	/* now() call numbers that flip src */
	unsigned int	nFlips, next;
	unsigned int	stopAfter;	/* stop() answers 1 from this call on */
	unsigned int	stopCalls;
	unsigned int	readyCalls;
	unsigned int	src;
	uint64_t	extraAt, extraNs;	/* a slow pass: call, ns */
};

static uint64_t
simNow(void *arg)
{
	struct mirrorSim *m = arg;

	m->calls++;
	m->t += 100;
	if (m->calls == m->extraAt)
		m->t += m->extraNs;
	if (m->next < m->nFlips && m->calls == m->flipAt[m->next]) {
		regs[SOFTWIRE_GPLEV0] ^= 1u << m->src;
		m->next++;
	}
	return (m->t);
}

static int
simStop(void *arg)
{
	struct mirrorSim *m = arg;

	m->stopCalls++;
	return (m->stopAfter != 0 && m->stopCalls >= m->stopAfter);
}

static void
simReady(void *arg)
{
	struct mirrorSim *m = arg;

	m->readyCalls++;
}

static void
testMirror(void)
{
	struct softwirePull p;
	struct softwireMirrorStat st;
	struct mirrorSim m;
	struct softwireClock clk = { simNow, simStop, simReady, &m };
	char text[128];

	/* Source starts high; two edges; run ends by the stop callback. */
	resetRegs();
	regs[SOFTWIRE_GPLEV0] = 1u << 20;
	softwirePullInit(&p, regs, softwireBoardFind(RPISOC_BOARD_ZERO2W),
	    fakeWait, NULL);
	memset(&m, 0, sizeof(m));
	m.src = 20;
	m.flipAt[0] = 5;
	m.flipAt[1] = 9;
	m.nFlips = 2;
	m.stopAfter = 14;
	m.extraAt = 7;
	m.extraNs = 1000;
	softwireMirrorRun(&p, 20, 19, 1000000, &clk, &st);
	CHECK(m.readyCalls == 1);
	CHECK(st.changes == 2);
	CHECK(st.loops == 13);
	CHECK(st.changeWorstNs == 1100);
	CHECK(st.worstNs == 1100);
	CHECK(st.sumNs == 13 * 100 + 1000);
	/* The source started high and flipped twice: the last pull is up. */
	CHECK(lastPud == 2 && lastClk == (1u << 19));
	CHECK(waitCalls == 6);		/* initial + two changes */
	CHECK(p.used == (1ull << 19));
	softwireMirrorFormat(&st, text, sizeof(text));
	CHECK(strcmp(text, "changes=2 loops=13 worstNs=1100 meanNs=176 "
	    "changeWorstNs=1100") == 0);

	/* A slow pass that moved the pull is reported as the change worst. */
	resetRegs();
	softwirePullInit(&p, regs, softwireBoardFind(RPISOC_BOARD_ZERO2W),
	    fakeWait, NULL);
	memset(&m, 0, sizeof(m));
	m.src = 20;
	m.flipAt[0] = 4;
	m.nFlips = 1;
	m.stopAfter = 8;
	m.extraAt = 5;		/* between the two now() of the changing pass */
	m.extraNs = 700;
	softwireMirrorRun(&p, 20, 19, 1000000, &clk, &st);
	CHECK(st.changes == 1);
	CHECK(st.changeWorstNs == 800 && st.worstNs == 800);
	CHECK(lastPud == 2);		/* source went high: pull up */

	/* Ends by the duration. */
	resetRegs();
	softwirePullInit(&p, regs, softwireBoardFind(RPISOC_BOARD_ZERO2W),
	    fakeWait, NULL);
	memset(&m, 0, sizeof(m));
	softwireMirrorRun(&p, 20, 19, 1000, &clk, &st);
	CHECK(st.loops > 0 && st.loops < 10 && st.changes == 0);
	CHECK(m.stopCalls == st.loops + 1);

	/* Mean of no loops is 0: stopped before the first pass. */
	resetRegs();
	softwirePullInit(&p, regs, softwireBoardFind(RPISOC_BOARD_ZERO2W),
	    fakeWait, NULL);
	memset(&m, 0, sizeof(m));
	m.stopAfter = 1;
	softwireMirrorRun(&p, 20, 19, 1000, &clk, &st);
	CHECK(st.loops == 0);
	softwireMirrorFormat(&st, text, sizeof(text));
	CHECK(strstr(text, "loops=0 worstNs=0 meanNs=0 ") != NULL);
}

/* ---- I2C against a simulated slave ------------------------------------- */

enum { PH_IDLE, PH_ADDR, PH_WDATA, PH_RDATA };

struct slaveSim {
	/* configuration */
	unsigned int	addr;
	uint8_t		tx[16];		/* bytes the master reads, in turn */
	int		nackWriteAt;	/* NACK this written byte, -1 never */
	int		nackReadAddr;	/* ack W, NACK R */
	int		sdaHeld;	/* slave holds SDA low from the start */
	unsigned int	stretchAtRise;	/* SCL stuck low from this release */
	/* master side */
	int		mScl, mSda;
	/* slave state */
	int		out;		/* 1 released, 0 pulling low */
	int		phase, bits;
	unsigned int	shift;
	int		pScl, pSda;
	int		nextPhase;
	unsigned int	txIdx;
	unsigned int	txByte;
	int		stretching;
	/* results */
	uint8_t		rx[16];
	unsigned int	nRx;
	unsigned int	sclReleases;
	unsigned int	starts, stops;
	unsigned int	fights;		/* master pulled down against the slave */
	unsigned int	masterNacks;
};

static int
busScl(struct slaveSim *s)
{

	return (s->mScl != 0 && s->stretching == 0);
}

static int
busSda(struct slaveSim *s)
{

	return (s->mSda != 0 && s->out != 0 && s->sdaHeld == 0);
}

static void
slaveRise(struct slaveSim *s)
{

	if (s->phase == PH_RDATA) {
		if (s->bits == 8) {
			if (busSda(s) != 0)
				s->masterNacks++;
			s->nextPhase = busSda(s) == 0 ? PH_RDATA : PH_IDLE;
		}
		s->bits++;
		return;
	}
	if (s->phase == PH_IDLE || s->bits >= 8) {
		s->bits++;
		return;
	}
	s->shift = (s->shift << 1) | (unsigned int)busSda(s);
	s->bits++;
}

static void
slaveLoadBit(struct slaveSim *s)
{

	s->out = (s->txByte >> (7 - s->bits)) & 1;
}

static void
slaveFall(struct slaveSim *s)
{

	if (s->phase == PH_RDATA) {
		if (s->bits < 8) {
			slaveLoadBit(s);
		} else if (s->bits == 8) {
			s->out = 1;		/* master's ack slot */
		} else {
			s->phase = s->nextPhase;
			s->bits = 0;
			if (s->phase == PH_RDATA) {
				s->txByte = s->tx[s->txIdx++ % 16];
				slaveLoadBit(s);
			} else
				s->out = 1;
		}
		return;
	}
	if (s->phase == PH_IDLE)
		return;
	if (s->bits == 8) {			/* a byte is in: answer */
		if (s->phase == PH_ADDR) {
			if ((s->shift >> 1) != s->addr) {
				s->out = 1;
				s->nextPhase = PH_IDLE;
			} else if ((s->shift & 1) != 0 && s->nackReadAddr) {
				s->out = 1;
				s->nextPhase = PH_IDLE;
			} else {
				s->out = 0;
				s->nextPhase = (s->shift & 1) != 0 ?
				    PH_RDATA : PH_WDATA;
			}
		} else {
			s->rx[s->nRx % 16] = (uint8_t)s->shift;
			s->out = (int)s->nRx == s->nackWriteAt ? 1 : 0;
			s->nRx++;
			s->nextPhase = s->out == 0 ? PH_WDATA : PH_IDLE;
		}
		return;
	}
	if (s->bits == 9) {			/* ack slot over */
		s->out = 1;
		s->phase = s->nextPhase;
		s->bits = 0;
		if (s->phase == PH_RDATA) {
			s->txByte = s->tx[s->txIdx++ % 16];
			slaveLoadBit(s);
		}
	}
}

/* The master moved a line: find the edge and run the slave. */
static void
busChanged(struct slaveSim *s)
{
	int scl = busScl(s), sda = busSda(s);

	if (scl == s->pScl && sda != s->pSda && scl != 0) {
		if (sda == 0) {
			s->starts++;
			s->phase = PH_ADDR;
			s->bits = 0;
			s->shift = 0;
			s->out = 1;
		} else {
			s->stops++;
			s->phase = PH_IDLE;
			s->out = 1;
		}
	} else if (scl != s->pScl && scl != 0) {
		slaveRise(s);
	} else if (scl != s->pScl) {
		slaveFall(s);
	}
	s->pScl = busScl(s);
	s->pSda = busSda(s);
}

static void
simSclSet(void *arg, int level)
{
	struct slaveSim *s = arg;

	s->mScl = level;
	if (level != 0 && ++s->sclReleases == s->stretchAtRise)
		s->stretching = 1;
	busChanged(s);
}

static void
simSdaSet(void *arg, int level)
{
	struct slaveSim *s = arg;

	if (level == 0 && s->out == 0 && s->phase == PH_RDATA && s->bits < 8)
		s->fights++;
	if (level == 0 && s->out == 0 && s->phase == PH_WDATA)
		s->fights++;
	s->mSda = level;
	busChanged(s);
}

static int
simSclGet(void *arg)
{

	return (busScl(arg));
}

static int
simSdaGet(void *arg)
{

	return (busSda(arg));
}

static void
simHalf(void *arg)
{

	(void)arg;
}

static void
slaveInit(struct slaveSim *s, unsigned int addr)
{
	unsigned int i;

	memset(s, 0, sizeof(*s));
	s->addr = addr;
	s->nackWriteAt = -1;
	s->mScl = s->mSda = 1;
	s->out = 1;
	s->pScl = s->pSda = 1;
	for (i = 0; i < 16; i++)
		s->tx[i] = (uint8_t)(0x30 + i * 3);
}

static const struct softwireLine simLine = {
	simSclSet, simSdaSet, simSclGet, simSdaGet, simHalf, NULL
};

/* Run `x` against `s`; the line's arg is the slave. */
static void
runI2c(struct slaveSim *s, struct softwireXfer *x)
{
	struct softwireLine line = simLine;

	line.arg = s;
	softwireI2cRun(&line, x);
}

static void
fill(struct softwireXfer *x, unsigned int addr, int hasWrite,
    const char *bytes, unsigned int nRead)
{
	unsigned int i, n = 0;

	memset(x, 0, sizeof(*x));
	x->addr = addr;
	x->hasWrite = (unsigned int)hasWrite;
	for (i = 0; bytes != NULL && bytes[i] != '\0'; i++)
		x->wr[n++] = (uint8_t)bytes[i];
	x->nWrite = n;
	x->hasRead = nRead != 0;
	x->nRead = nRead;
}

static void
testI2cWrite(void)
{
	struct slaveSim s;
	struct softwireXfer x;
	char text[160];

	slaveInit(&s, 0x42);
	fill(&x, 0x42, 1, "abc", 0);
	runI2c(&s, &x);
	CHECK(x.status == SOFTWIRE_I2C_OK && x.wAddrAck == 1 &&
	    x.nWrSent == 3);
	CHECK(s.nRx == 3 && memcmp(s.rx, "abc", 3) == 0);
	CHECK(s.starts == 1 && s.stops == 1 && s.fights == 0);
	CHECK(s.mScl == 1 && s.mSda == 1);
	softwireI2cFormat(&x, text, sizeof(text));
	CHECK(strcmp(text, "status=ok wAddr=ACK wData=ACK,ACK,ACK") == 0);

	/* The largest write. */
	slaveInit(&s, 0x42);
	memset(&x, 0, sizeof(x));
	x.addr = 0x42;
	x.hasWrite = 1;
	x.nWrite = SOFTWIRE_I2C_MAX;
	runI2c(&s, &x);
	CHECK(x.status == SOFTWIRE_I2C_OK && x.nWrSent == SOFTWIRE_I2C_MAX);
}

static void
testI2cRead(void)
{
	struct slaveSim s;
	struct softwireXfer x;
	char text[160];

	slaveInit(&s, 0x42);
	fill(&x, 0x42, 0, NULL, 4);
	runI2c(&s, &x);
	CHECK(x.status == SOFTWIRE_I2C_OK && x.rAddrAck == 1 &&
	    x.wAddrAck == -1 && x.nRdGot == 4);
	CHECK(x.rd[0] == 0x30 && x.rd[1] == 0x33 && x.rd[2] == 0x36 &&
	    x.rd[3] == 0x39);
	CHECK(s.masterNacks == 1 && s.fights == 0 && s.stops == 1);
	softwireI2cFormat(&x, text, sizeof(text));
	CHECK(strcmp(text, "status=ok rAddr=ACK rData=30,33,36,39") == 0);

	slaveInit(&s, 0x42);
	fill(&x, 0x42, 0, NULL, 1);
	runI2c(&s, &x);
	CHECK(x.nRdGot == 1 && s.masterNacks == 1);
}

static void
testI2cWriteThenRead(void)
{
	struct slaveSim s;
	struct softwireXfer x;
	char text[160];

	slaveInit(&s, 0x42);
	fill(&x, 0x42, 1, "\x05", 2);
	runI2c(&s, &x);
	CHECK(x.status == SOFTWIRE_I2C_OK && s.starts == 2 && s.stops == 1);
	CHECK(s.nRx == 1 && s.rx[0] == 5 && x.nRdGot == 2 && s.fights == 0);
	softwireI2cFormat(&x, text, sizeof(text));
	CHECK(strcmp(text, "status=ok wAddr=ACK wData=ACK rAddr=ACK "
	    "rData=30,33") == 0);
}

static void
testI2cNack(void)
{
	struct slaveSim s;
	struct softwireXfer x;
	char text[160];

	/* Wrong address, write. */
	slaveInit(&s, 0x42);
	fill(&x, 0x43, 1, "ab", 0);
	runI2c(&s, &x);
	CHECK(x.status == SOFTWIRE_I2C_NACK && x.wAddrAck == 0 &&
	    x.nWrSent == 0 && s.nRx == 0 && s.stops == 1);
	softwireI2cFormat(&x, text, sizeof(text));
	CHECK(strcmp(text, "status=nack wAddr=NACK") == 0);

	/* Wrong address, read only. */
	slaveInit(&s, 0x42);
	fill(&x, 0x10, 0, NULL, 2);
	runI2c(&s, &x);
	CHECK(x.status == SOFTWIRE_I2C_NACK && x.rAddrAck == 0 &&
	    x.nRdGot == 0);
	softwireI2cFormat(&x, text, sizeof(text));
	CHECK(strcmp(text, "status=nack rAddr=NACK") == 0);

	/* A probe of the right address. */
	slaveInit(&s, 0x42);
	fill(&x, 0x42, 1, NULL, 0);
	runI2c(&s, &x);
	CHECK(x.status == SOFTWIRE_I2C_OK && x.wAddrAck == 1 &&
	    x.nWrSent == 0);
	softwireI2cFormat(&x, text, sizeof(text));
	CHECK(strcmp(text, "status=ok wAddr=ACK") == 0);

	/* The second written byte is not acked. */
	slaveInit(&s, 0x42);
	s.nackWriteAt = 1;
	fill(&x, 0x42, 1, "xyz", 0);
	runI2c(&s, &x);
	CHECK(x.status == SOFTWIRE_I2C_NACK && x.nWrSent == 2 &&
	    x.wrAck[0] == 1 && x.wrAck[1] == 0);
	softwireI2cFormat(&x, text, sizeof(text));
	CHECK(strcmp(text, "status=nack wAddr=ACK wData=ACK,NACK") == 0);

	/* Write acked, the read address after the repeated start is not. */
	slaveInit(&s, 0x42);
	s.nackReadAddr = 1;
	fill(&x, 0x42, 1, "q", 3);
	runI2c(&s, &x);
	CHECK(x.status == SOFTWIRE_I2C_NACK && x.wAddrAck == 1 &&
	    x.rAddrAck == 0);
	softwireI2cFormat(&x, text, sizeof(text));
	CHECK(strcmp(text, "status=nack wAddr=ACK wData=ACK rAddr=NACK") == 0);
}

static void
testI2cBus(void)
{
	struct slaveSim s;
	struct softwireXfer x;
	char text[160];
	unsigned int clean, n;

	/* SDA held low by someone at the start. */
	slaveInit(&s, 0x42);
	s.sdaHeld = 1;
	fill(&x, 0x42, 1, "a", 0);
	runI2c(&s, &x);
	CHECK(x.status == SOFTWIRE_I2C_BUS && x.wAddrAck == -1);
	softwireI2cFormat(&x, text, sizeof(text));
	CHECK(strcmp(text, "status=bus") == 0);

	/* SCL stuck low from the first release on. */
	slaveInit(&s, 0x42);
	s.stretchAtRise = 1;
	fill(&x, 0x42, 1, "a", 0);
	runI2c(&s, &x);
	CHECK(x.status == SOFTWIRE_I2C_BUS);

	/* Count the releases of SCL in a clean write-then-read. */
	slaveInit(&s, 0x42);
	fill(&x, 0x42, 1, "ab", 2);
	runI2c(&s, &x);
	CHECK(x.status == SOFTWIRE_I2C_OK);
	clean = s.sclReleases;
	/* SCL sticks low at each release in turn (the last is the STOP's). */
	for (n = 1; n < clean; n++) {
		slaveInit(&s, 0x42);
		s.stretchAtRise = n;
		fill(&x, 0x42, 1, "ab", 2);
		runI2c(&s, &x);
		CHECK(x.status == SOFTWIRE_I2C_BUS);
	}
	/* The same for a read alone, to reach its own failure points. */
	slaveInit(&s, 0x42);
	fill(&x, 0x42, 0, NULL, 2);
	runI2c(&s, &x);
	clean = s.sclReleases;
	for (n = 1; n < clean; n++) {
		slaveInit(&s, 0x42);
		s.stretchAtRise = n;
		fill(&x, 0x42, 0, NULL, 2);
		runI2c(&s, &x);
		CHECK(x.status == SOFTWIRE_I2C_BUS);
	}
}

static void
testI2cFormatTruncated(void)
{
	struct slaveSim s;
	struct softwireXfer x;
	char text[12];

	slaveInit(&s, 0x42);
	fill(&x, 0x42, 1, "abc", 2);
	runI2c(&s, &x);
	softwireI2cFormat(&x, text, sizeof(text));
	CHECK(strcmp(text, "status=ok wA") == 0 || strlen(text) == 11);
}

/* ---- arguments --------------------------------------------------------- */

static void
testParseMirror(void)
{
	struct softwireMirrorArgs a;

	memset(&a, 0, sizeof(a));
	CHECK(softwireParseMirror("20 19 1500", &a) == SOFTWIRE_CMD_START);
	CHECK(a.src == 20 && a.dst == 19 && a.ms == 1500);
	CHECK(softwireParseMirror("  20\t19  5000\n", &a) == SOFTWIRE_CMD_START);
	CHECK(a.ms == 5000);
	CHECK(softwireParseMirror("20 19 1", &a) == SOFTWIRE_CMD_START);
	CHECK(softwireParseMirror("stop", &a) == SOFTWIRE_CMD_STOP);
	CHECK(softwireParseMirror(" stop \n", &a) == SOFTWIRE_CMD_STOP);
	CHECK(softwireParseMirror("stopx", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("stop 1", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("sto", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("st", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("sx", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("20", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("20 19", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("20 19 0", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("20 19 5001", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("20 19 50000", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("20 20 100", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("64 19 100", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("20 64 100", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("20 19 100 7", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("20 19 10x", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("a 19 100", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("20 b 100", &a) == SOFTWIRE_CMD_BAD);
	CHECK(softwireParseMirror("20 19 c", &a) == SOFTWIRE_CMD_BAD);
}

static void
testParseI2c(void)
{
	struct softwireXfer x;

	CHECK(softwireParseI2c("42 w a1b2c3", &x) == 0);
	CHECK(x.addr == 0x42 && x.hasWrite && x.nWrite == 3 && !x.hasRead);
	CHECK(x.wr[0] == 0xa1 && x.wr[1] == 0xb2 && x.wr[2] == 0xc3);
	CHECK(softwireParseI2c("0x42 w A1 B2 c3", &x) == 0);
	CHECK(x.addr == 0x42 && x.nWrite == 3 && x.wr[1] == 0xb2);
	CHECK(softwireParseI2c("0X42 r 1", &x) == 0 && x.addr == 0x42);
	CHECK(softwireParseI2c("0g r 1", &x) != 0);
	CHECK(softwireParseI2c("42 r 4", &x) == 0);
	CHECK(!x.hasWrite && x.hasRead && x.nRead == 4);
	CHECK(softwireParseI2c(" 42 w 05 r 2 ", &x) == 0);
	CHECK(x.hasWrite && x.nWrite == 1 && x.hasRead && x.nRead == 2);
	CHECK(softwireParseI2c("42 w", &x) == 0);
	CHECK(x.hasWrite && x.nWrite == 0);
	CHECK(softwireParseI2c("7f r 64", &x) == 0 && x.nRead == 64);
	CHECK(softwireParseI2c("42wr 1", &x) != 0);
	CHECK(softwireParseI2c("42 wr 1", &x) == 0);

	CHECK(softwireParseI2c("", &x) != 0);
	CHECK(softwireParseI2c("42", &x) != 0);
	CHECK(softwireParseI2c("80 r 1", &x) != 0);
	CHECK(softwireParseI2c("xx r 1", &x) != 0);
	CHECK(softwireParseI2c("12345 r 1", &x) != 0);
	CHECK(softwireParseI2c("42 w a", &x) != 0);
	CHECK(softwireParseI2c("42 w a1b", &x) != 0);
	CHECK(softwireParseI2c("42 w zz", &x) != 0);
	CHECK(softwireParseI2c("42 r", &x) != 0);
	CHECK(softwireParseI2c("42 r 0", &x) != 0);
	CHECK(softwireParseI2c("42 r 65", &x) != 0);
	CHECK(softwireParseI2c("42 r x", &x) != 0);
	CHECK(softwireParseI2c("42 r 2 w 01", &x) != 0);
	CHECK(softwireParseI2c("42 r 2 3", &x) != 0);
	CHECK(softwireParseI2c("42 x", &x) != 0);
	CHECK(softwireParseI2c("42 w 01 r 2 r 1", &x) != 0);
}

static void
testParseI2cTooLong(void)
{
	struct softwireXfer x;
	char text[512];
	unsigned int i;

	strcpy(text, "42 w");
	for (i = 0; i < SOFTWIRE_I2C_MAX; i++)
		strcat(text, " 00");
	CHECK(softwireParseI2c(text, &x) == 0 && x.nWrite == SOFTWIRE_I2C_MAX);
	strcat(text, " 00");
	CHECK(softwireParseI2c(text, &x) != 0);
}

int
main(void)
{

	testText();
	testBoards();
	testPinCheck();
	testPull2835();
	testDrive();
	testPull2711();
	testLevel();
	testMirror();
	testI2cWrite();
	testI2cRead();
	testI2cWriteThenRead();
	testI2cNack();
	testI2cBus();
	testI2cFormatTruncated();
	testParseMirror();
	testParseI2c();
	testParseI2cTooLong();
	return (CHECK_DONE("test_softwire"));
}
