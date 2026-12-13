/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rpiauxspi/rpiauxspi_hw.c. */

#include <stdbool.h>
#include <string.h>

#include "check.h"
#include "rpiauxspi_hw.h"
#include "rpiauxspi_reg.h"

/* Window to controller; anything else is ENXIO. */
static void
testLocate(void)
{
	struct rpiauxspiLoc loc;

	CHECK(rpiauxspiLocate(0x7e215080ULL, 0x40, &loc) == 0);
	CHECK(loc.ctrl == 0 && loc.auxBase == 0x7e215000ULL &&
	    loc.enableBit == RPIAUXSPI_ENB_SPI1);
	CHECK(rpiauxspiLocate(0x7e2150c0ULL, 0x40, &loc) == 0);
	CHECK(loc.ctrl == 1 && loc.auxBase == 0x7e215000ULL &&
	    loc.enableBit == RPIAUXSPI_ENB_SPI2);
	/* Another page: the base follows. */
	CHECK(rpiauxspiLocate(0x3f215080ULL, 0x40, &loc) == 0);
	CHECK(loc.auxBase == 0x3f215000ULL);
	CHECK(rpiauxspiLocate(0x7e215040ULL, 0x40, &loc) == ENXIO);
	CHECK(rpiauxspiLocate(0x7e215080ULL, 0x20, &loc) == ENXIO);
	CHECK(rpiauxspiLocate(0x7e2150c0ULL, 0x80, &loc) == ENXIO);
}

/* The mini UART bit (and every other) is never touched. */
static void
testEnables(void)
{
	bool weSet;
	uint32_t w;

	w = rpiauxspiEnablesSet(RPIAUXSPI_ENB_UART, RPIAUXSPI_ENB_SPI1, &weSet);
	CHECK(w == (RPIAUXSPI_ENB_UART | RPIAUXSPI_ENB_SPI1) && weSet);
	w = rpiauxspiEnablesClear(w, RPIAUXSPI_ENB_SPI1, weSet);
	CHECK(w == RPIAUXSPI_ENB_UART);

	/* Already set by someone else: not ours, not cleared. */
	w = rpiauxspiEnablesSet(RPIAUXSPI_ENB_SPI2, RPIAUXSPI_ENB_SPI2, &weSet);
	CHECK(w == RPIAUXSPI_ENB_SPI2 && !weSet);
	w = rpiauxspiEnablesClear(w, RPIAUXSPI_ENB_SPI2, weSet);
	CHECK(w == RPIAUXSPI_ENB_SPI2);

	/* Bits outside the three are carried through. */
	w = rpiauxspiEnablesSet(0x80000000u, RPIAUXSPI_ENB_SPI1, &weSet);
	CHECK(w == (0x80000000u | RPIAUXSPI_ENB_SPI1));
	CHECK(rpiauxspiEnablesClear(w, RPIAUXSPI_ENB_SPI1, true) ==
	    0x80000000u);
}

/* speed = ceil(sys / (2 * want)) - 1, never faster than asked. */
static void
testDivider(void)
{
	uint32_t speed, got;

	CHECK(rpiauxspiDivider(250000000, 125000000, &speed, &got) == 0);
	CHECK(speed == 0 && got == 125000000);
	CHECK(rpiauxspiDivider(250000000, 1000000, &speed, &got) == 0);
	CHECK(speed == 124 && got == 1000000);
	/* Not exact: the next slower clock. */
	CHECK(rpiauxspiDivider(250000000, 1100000, &speed, &got) == 0);
	CHECK(speed == 113 && got == 1096491);
	/* Faster than possible: half the system clock. */
	CHECK(rpiauxspiDivider(250000000, 200000000, &speed, &got) == 0);
	CHECK(speed == 0 && got == 125000000);
	/* The slowest, 250 MHz / 8192 = 30.5 kHz [R: datasheet]. */
	CHECK(rpiauxspiDivider(250000000, 30518, &speed, &got) == 0);
	CHECK(speed == 4095 && got == 30517);
	CHECK(rpiauxspiDivider(250000000, 30517, &speed, &got) == ERANGE);
	CHECK(rpiauxspiDivider(0, 1000, &speed, &got) == EINVAL);
	CHECK(rpiauxspiDivider(1000, 0, &speed, &got) == EINVAL);
	/* Arithmetic stays in 64 bits. */
	CHECK(rpiauxspiDivider(0xffffffffu, 0xffffffffu, &speed, &got) == 0);
	CHECK(speed == 0 && got == 0x7fffffffu);
}

static void
testCsIndex(void)
{
	uint32_t cs;

	CHECK(rpiauxspiCsIndex(0, &cs) == 0 && cs == 0);
	CHECK(rpiauxspiCsIndex(2, &cs) == 0 && cs == 2);
	CHECK(rpiauxspiCsIndex(3, &cs) == EINVAL);
	CHECK(rpiauxspiCsIndex(RPIAUXSPI_CS_HIGH | 1, &cs) == EINVAL);
}

/* The control word: speed, CS pattern, edges per mode. */
static void
testCntl0(void)
{
	const uint32_t base = RPIAUXSPI_CNTL0_ENABLE |
	    RPIAUXSPI_CNTL0_VARWIDTH | RPIAUXSPI_CNTL0_MSBOUT;
	uint32_t w;

	/* Mode 0: idle low, out on the falling edge, in on the rising. */
	CHECK(rpiauxspiCntl0(124, 0, 0, &w) == 0);
	CHECK(w == (base | (124u << 20) | (6u << 17) |
	    RPIAUXSPI_CNTL0_INRISING));
	/* Mode 1: in and out on the falling edge, out held longer. */
	CHECK(rpiauxspiCntl0(124, 1, 1, &w) == 0);
	CHECK(w == (base | (124u << 20) | (5u << 17) |
	    (3u << 12)));
	/* Mode 2: idle high, in on the falling edge, out on the rising. */
	CHECK(rpiauxspiCntl0(0, 2, 2, &w) == 0);
	CHECK(w == (base | (3u << 17) | RPIAUXSPI_CNTL0_INVCLK |
	    RPIAUXSPI_CNTL0_OUTRISING));
	/* Mode 3: idle high, in and out on the rising edge, out held. */
	CHECK(rpiauxspiCntl0(4095, 3, 0, &w) == 0);
	CHECK(w == (base | (4095u << 20) | (6u << 17) |
	    RPIAUXSPI_CNTL0_INVCLK | RPIAUXSPI_CNTL0_INRISING |
	    RPIAUXSPI_CNTL0_OUTRISING | (3u << 12)));
	/* Extra hold with CPHA 1, at most half of the SPI clock. */
	CHECK(rpiauxspiCntl0(0, 1, 0, &w) == 0 && ((w >> 12) & 3) == 1);
	CHECK(rpiauxspiCntl0(2, 1, 0, &w) == 0 && ((w >> 12) & 3) == 1);
	CHECK(rpiauxspiCntl0(3, 1, 0, &w) == 0 && ((w >> 12) & 3) == 2);
	CHECK(rpiauxspiCntl0(5, 3, 0, &w) == 0 && ((w >> 12) & 3) == 2);
	CHECK(rpiauxspiCntl0(6, 3, 0, &w) == 0 && ((w >> 12) & 3) == 3);
	CHECK(rpiauxspiCntl0(6, 2, 0, &w) == 0 && ((w >> 12) & 3) == 0);
	/* The FIFO-clear bit is the caller's. */
	CHECK((w & RPIAUXSPI_CNTL0_CLEARFIFOS) == 0);
	CHECK(rpiauxspiCntl0(4096, 0, 0, &w) == EINVAL);
	CHECK(rpiauxspiCntl0(0, 4, 0, &w) == EINVAL);
	CHECK(rpiauxspiCntl0(0, 0, 3, &w) == EINVAL);
}

static void
testWords(void)
{
	CHECK(rpiauxspiTxWord(0x00) == 0x08000000u);
	CHECK(rpiauxspiTxWord(0xa5) == 0x08a50000u);
	CHECK(rpiauxspiRxByte(0x000000a5u) == 0xa5);
	CHECK(rpiauxspiRxByte(0xffffff5au) == 0x5a);	/* only the beat */
	CHECK(rpiauxspiIoReg(false, false) == RPIAUXSPI_TXHOLD);
	CHECK(rpiauxspiIoReg(false, true) == RPIAUXSPI_TXHOLD);
	CHECK(rpiauxspiIoReg(true, false) == RPIAUXSPI_IO);
	CHECK(rpiauxspiIoReg(true, true) == RPIAUXSPI_TXHOLD);
	CHECK(rpiauxspiChunk(0) == 0);
	CHECK(rpiauxspiChunk(3) == 3);
	CHECK(rpiauxspiChunk(4) == 4);
	CHECK(rpiauxspiChunk(5) == 4);
	CHECK(rpiauxspiChunk(1000000) == 4);
}

static void
testStat(void)
{
	/* Words read on a Zero 2 W: four bytes under way, then all received. */
	uint32_t stat = 0x20200040, full = 0x00400300;

	CHECK(rpiauxspiStatTxLevel(stat) == 2);
	CHECK(rpiauxspiStatRxLevel(stat) == 2);
	CHECK(rpiauxspiStatBusy(stat));
	CHECK(rpiauxspiStatTxLevel(full) == 0);
	CHECK(rpiauxspiStatRxLevel(full) == RPIAUXSPI_FIFO_DEPTH);
	CHECK(!rpiauxspiStatBusy(full));
	CHECK(!rpiauxspiStatBusy(0));
	CHECK(rpiauxspiStatTxLevel(0) == 0 && rpiauxspiStatRxLevel(0) == 0);
}

static void
testTimeout(void)
{
	/* 4 beats at 1 MHz: 52 bit times = 52 us, doubled, plus 1 ms. */
	CHECK(rpiauxspiTimeoutUs(1000000, 4) == 1104);
	CHECK(rpiauxspiTimeoutUs(1000000, 1) == 1032);
	/* Rounded up: 16 bit times at 3 Hz. */
	CHECK(rpiauxspiTimeoutUs(3, 1) == 10000000u);	/* capped */
	CHECK(rpiauxspiTimeoutUs(0, 1) == 10000000u);
	CHECK(rpiauxspiTimeoutUs(30517, 4) ==
	    2 * ((52u * 1000000u + 30516u) / 30517u) + 1000);
}

/* Command then data as one byte stream; missing buffers. */
static void
testBuf(void)
{
	const uint8_t txc[2] = { 1, 2 }, txd[3] = { 3, 4, 5 };
	uint8_t rxc[2] = { 0 }, rxd[3] = { 0 };
	struct rpiauxspiBuf b = { txc, rxc, 2, 2, txd, rxd, 3, 3 };
	uint32_t i;

	CHECK(rpiauxspiBufCheck(&b) == 0);
	CHECK(rpiauxspiBufTotal(&b) == 5);
	for (i = 0; i < 5; i++) {
		CHECK(rpiauxspiBufTx(&b, i) == i + 1);
		rpiauxspiBufRx(&b, i, (uint8_t)(0x10 + i));
	}
	CHECK(rxc[0] == 0x10 && rxc[1] == 0x11);
	CHECK(rxd[0] == 0x12 && rxd[2] == 0x14);

	/* No receive buffers: dropped.  No command part at all. */
	b.rxCmd = NULL;
	b.rxData = NULL;
	CHECK(rpiauxspiBufCheck(&b) == 0);
	rpiauxspiBufRx(&b, 0, 0x77);
	rpiauxspiBufRx(&b, 4, 0x77);
	CHECK(rxc[0] == 0x10 && rxd[2] == 0x14);
	b.txCmd = NULL;
	b.txCmdSz = 0;
	b.rxCmdSz = 0;
	CHECK(rpiauxspiBufCheck(&b) == 0);
	CHECK(rpiauxspiBufTotal(&b) == 3 && rpiauxspiBufTx(&b, 0) == 3);

	/* A command and no data. */
	b.txCmd = txc;
	b.rxCmd = rxc;
	b.txCmdSz = 2;
	b.rxCmdSz = 2;
	b.txData = NULL;
	b.rxData = NULL;
	b.txDataSz = 0;
	b.rxDataSz = 0;
	CHECK(rpiauxspiBufCheck(&b) == 0 && rpiauxspiBufTotal(&b) == 2);
	b.txCmd = NULL;
	b.txCmdSz = 0;
	b.rxCmdSz = 0;
	b.txData = txd;
	b.rxData = rxd;
	b.txDataSz = 3;
	b.rxDataSz = 3;

	/* Mismatched sizes, missing transmit buffers, overflow. */
	b.rxDataSz = 2;
	CHECK(rpiauxspiBufCheck(&b) == EINVAL);
	b.rxDataSz = 3;
	b.rxCmdSz = 1;
	CHECK(rpiauxspiBufCheck(&b) == EINVAL);
	b.rxCmdSz = 0;
	b.txData = NULL;
	CHECK(rpiauxspiBufCheck(&b) == EINVAL);
	b.txData = txd;
	b.txCmd = NULL;
	b.txCmdSz = 2;
	b.rxCmdSz = 2;
	CHECK(rpiauxspiBufCheck(&b) == EINVAL);
	b.txCmd = txc;
	b.txCmdSz = 0xffffffffu;
	b.rxCmdSz = 0xffffffffu;
	CHECK(rpiauxspiBufCheck(&b) == EINVAL);
	b.txCmdSz = 0xfffffffeu;
	b.rxCmdSz = 0xfffffffeu;
	b.txDataSz = 1;
	b.rxDataSz = 1;
	CHECK(rpiauxspiBufCheck(&b) == 0);
	CHECK(rpiauxspiBufTotal(&b) == 0xffffffffu);
	b.txDataSz = 2;
	b.rxDataSz = 2;
	CHECK(rpiauxspiBufCheck(&b) == EINVAL);
}

static void
testPins(void)
{
	char name[40];

	CHECK(rpiauxspiPin(0, RPIAUXSPI_PIN_SCLK, 0) == 21);
	CHECK(rpiauxspiPin(0, RPIAUXSPI_PIN_MOSI, 0) == 20);
	CHECK(rpiauxspiPin(0, RPIAUXSPI_PIN_MISO, 0) == 19);
	CHECK(rpiauxspiPin(0, RPIAUXSPI_PIN_CS, 0) == 18);
	CHECK(rpiauxspiPin(0, RPIAUXSPI_PIN_CS, 1) == 17);
	CHECK(rpiauxspiPin(0, RPIAUXSPI_PIN_CS, 2) == 16);
	CHECK(rpiauxspiPin(1, RPIAUXSPI_PIN_SCLK, 0) == 42);
	CHECK(rpiauxspiPin(1, RPIAUXSPI_PIN_MOSI, 0) == 41);
	CHECK(rpiauxspiPin(1, RPIAUXSPI_PIN_MISO, 0) == 40);
	CHECK(rpiauxspiPin(1, RPIAUXSPI_PIN_CS, 0) == 43);
	CHECK(rpiauxspiPin(1, RPIAUXSPI_PIN_CS, 1) == 44);
	CHECK(rpiauxspiPin(1, RPIAUXSPI_PIN_CS, 2) == 45);
	CHECK(rpiauxspiPin(2, RPIAUXSPI_PIN_SCLK, 0) == -1);
	CHECK(rpiauxspiPin(0, RPIAUXSPI_PIN_CS, 3) == -1);
	CHECK(rpiauxspiPin(0, (enum rpiauxspiPinRole)9, 0) == -1);

	CHECK(rpiauxspiPinSysctl(name, sizeof(name), 18) == 0);
	CHECK(strcmp(name, "dev.gpio.0.pin.18.function") == 0);
	CHECK(rpiauxspiPinSysctl(name, 10, 18) == ENOSPC);
	CHECK(rpiauxspiPinFuncOk("alt4"));
	CHECK(!rpiauxspiPinFuncOk("alt0"));
	CHECK(!rpiauxspiPinFuncOk("input"));
	CHECK(!rpiauxspiPinFuncOk(NULL));
}

static void
testClockParse(void)
{
	uint32_t hz = 7;
	const uint32_t good[2] = { 4, 500000000u };
	const uint32_t wrongId[2] = { 3, 500000000u };
	const uint32_t zero[2] = { 4, 0 };

	CHECK(rpiauxspiClockParse(good, 4, &hz) == 0 && hz == 500000000u);
	hz = 7;
	CHECK(rpiauxspiClockParse(wrongId, 4, &hz) == EPROTO && hz == 7);
	CHECK(rpiauxspiClockParse(zero, 4, &hz) == EPROTO && hz == 7);
}

int
main(void)
{

	testLocate();
	testEnables();
	testDivider();
	testCsIndex();
	testCntl0();
	testWords();
	testStat();
	testTimeout();
	testBuf();
	testPins();
	testClockParse();
	return (CHECK_DONE("test_auxspi"));
}
