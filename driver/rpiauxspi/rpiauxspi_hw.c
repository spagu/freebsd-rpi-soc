/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Kernel-independent logic of rpiauxspi; see rpiauxspi_hw.h. */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <stdio.h>
#include <string.h>
#endif

#include "rpiauxspi_hw.h"
#include "rpiauxspi_reg.h"

#define	RPIAUXSPI_PAGE_MASK	0xfffu
#define	RPIAUXSPI_TIMEOUT_MAX_US 10000000u

int
rpiauxspiLocate(uint64_t start, uint64_t count, struct rpiauxspiLoc *loc)
{
	uint32_t off = (uint32_t)(start & RPIAUXSPI_PAGE_MASK);

	if (count != RPIAUXSPI_WINDOW)
		return (ENXIO);
	if (off == RPIAUXSPI_SPI1_OFF) {
		loc->ctrl = 0;
		loc->enableBit = RPIAUXSPI_ENB_SPI1;
	} else if (off == RPIAUXSPI_SPI2_OFF) {
		loc->ctrl = 1;
		loc->enableBit = RPIAUXSPI_ENB_SPI2;
	} else
		return (ENXIO);
	loc->auxBase = start - off;
	return (0);
}

uint32_t
rpiauxspiEnablesSet(uint32_t cur, uint32_t bit, bool *weSet)
{

	*weSet = (cur & bit) == 0;
	return (cur | bit);
}

uint32_t
rpiauxspiEnablesClear(uint32_t cur, uint32_t bit, bool weSet)
{

	return (weSet ? (cur & ~bit) : cur);
}

int
rpiauxspiDivider(uint32_t sysHz, uint32_t wantHz, uint32_t *speed,
    uint32_t *gotHz)
{
	uint64_t twice, steps;

	if (sysHz == 0 || wantHz == 0)
		return (EINVAL);
	twice = 2 * (uint64_t)wantHz;
	steps = ((uint64_t)sysHz + twice - 1) / twice;	/* >= 1 */
	if (steps - 1 > RPIAUXSPI_CNTL0_SPEED_MAX)
		return (ERANGE);
	*speed = (uint32_t)(steps - 1);
	*gotHz = (uint32_t)(sysHz / (2 * steps));
	return (0);
}

int
rpiauxspiCsIndex(uint32_t csField, uint32_t *cs)
{

	if ((csField & RPIAUXSPI_CS_HIGH) != 0 || csField >= RPIAUXSPI_NCS)
		return (EINVAL);
	*cs = csField;
	return (0);
}

/*
 * The longest extra hold time that still leaves at least as much setup
 * time before the next sampling edge, one SPI clock of 2 * (speed + 1)
 * system clocks later.
 */
static uint32_t
rpiauxspiHold(uint32_t speed)
{

	if (speed >= 6)
		return (RPIAUXSPI_CNTL0_HOLD_7);
	if (speed >= 3)
		return (RPIAUXSPI_CNTL0_HOLD_4);
	return (RPIAUXSPI_CNTL0_HOLD_1);
}

int
rpiauxspiCntl0(uint32_t speed, uint32_t mode, uint32_t cs, uint32_t *word)
{
	uint32_t cpol, cpha, w;

	if (speed > RPIAUXSPI_CNTL0_SPEED_MAX || mode > 3 ||
	    cs >= RPIAUXSPI_NCS)
		return (EINVAL);
	cpol = (mode >> 1) & 1;
	cpha = mode & 1;
	w = RPIAUXSPI_CNTL0_ENABLE | RPIAUXSPI_CNTL0_VARWIDTH |
	    RPIAUXSPI_CNTL0_MSBOUT | (speed << RPIAUXSPI_CNTL0_SPEED_SHIFT) |
	    ((~(1u << cs) & 7u) << RPIAUXSPI_CNTL0_CS_SHIFT);
	if (cpol != 0)
		w |= RPIAUXSPI_CNTL0_INVCLK;
	/*
	 * Both edge bits name edges of the clock on the pin, after the
	 * inversion [M].  Data is sampled on the rising edge in modes 0 and 3.
	 * The block puts the first bit out with the chip select, before any
	 * clock edge [M].  With CPHA 0 the next bit follows half a clock after
	 * the sampling edge.  With CPHA 1 the leading edge comes before the
	 * first sample, and changing there would drop the first bit; so data
	 * changes on the sampling edge itself, held a little longer.
	 */
	if (cpol == cpha)
		w |= RPIAUXSPI_CNTL0_INRISING;
	if (cpol != 0)
		w |= RPIAUXSPI_CNTL0_OUTRISING;
	if (cpha != 0)
		w |= rpiauxspiHold(speed) << RPIAUXSPI_CNTL0_HOLD_SHIFT;
	*word = w;
	return (0);
}

uint32_t
rpiauxspiTxWord(uint8_t byte)
{

	return ((RPIAUXSPI_BEAT_BITS << RPIAUXSPI_TX_LEN_SHIFT) |
	    ((uint32_t)byte << (RPIAUXSPI_TX_DATA_BITS - RPIAUXSPI_BEAT_BITS)));
}

uint8_t
rpiauxspiRxByte(uint32_t word)
{

	return ((uint8_t)(word & 0xffu));
}

uint32_t
rpiauxspiIoReg(bool last, bool keepCs)
{

	return ((last && !keepCs) ? RPIAUXSPI_IO : RPIAUXSPI_TXHOLD);
}

uint32_t
rpiauxspiChunk(uint32_t remaining)
{

	return (remaining < RPIAUXSPI_FIFO_DEPTH ? remaining :
	    RPIAUXSPI_FIFO_DEPTH);
}

uint32_t
rpiauxspiStatTxLevel(uint32_t stat)
{

	return ((stat >> RPIAUXSPI_STAT_TXLEVEL_SHIFT) &
	    RPIAUXSPI_STAT_LEVEL_MASK);
}

uint32_t
rpiauxspiStatRxLevel(uint32_t stat)
{

	return ((stat >> RPIAUXSPI_STAT_RXLEVEL_SHIFT) &
	    RPIAUXSPI_STAT_LEVEL_MASK);
}

bool
rpiauxspiStatBusy(uint32_t stat)
{

	return ((stat & RPIAUXSPI_STAT_BUSY) != 0);
}

uint32_t
rpiauxspiTimeoutUs(uint32_t hz, uint32_t beats)
{
	uint64_t bits, us;

	if (hz == 0)
		return (RPIAUXSPI_TIMEOUT_MAX_US);
	bits = (uint64_t)beats * 12 + 4;
	us = (bits * 1000000 + hz - 1) / hz;
	us = 2 * us + 1000;
	return (us > RPIAUXSPI_TIMEOUT_MAX_US ? RPIAUXSPI_TIMEOUT_MAX_US :
	    (uint32_t)us);
}

int
rpiauxspiBufCheck(const struct rpiauxspiBuf *b)
{

	if (b->txCmdSz != b->rxCmdSz || b->txDataSz != b->rxDataSz)
		return (EINVAL);
	if ((b->txCmdSz != 0 && b->txCmd == NULL) ||
	    (b->txDataSz != 0 && b->txData == NULL))
		return (EINVAL);
	if ((uint64_t)b->txCmdSz + b->txDataSz > UINT32_MAX)
		return (EINVAL);
	return (0);
}

uint32_t
rpiauxspiBufTotal(const struct rpiauxspiBuf *b)
{

	return (b->txCmdSz + b->txDataSz);
}

uint8_t
rpiauxspiBufTx(const struct rpiauxspiBuf *b, uint32_t i)
{

	return (i < b->txCmdSz ? b->txCmd[i] : b->txData[i - b->txCmdSz]);
}

void
rpiauxspiBufRx(const struct rpiauxspiBuf *b, uint32_t i, uint8_t byte)
{

	if (i < b->rxCmdSz) {
		if (b->rxCmd != NULL)
			b->rxCmd[i] = byte;
	} else if (b->rxData != NULL)
		b->rxData[i - b->rxCmdSz] = byte;
}

int
rpiauxspiPin(uint32_t ctrl, enum rpiauxspiPinRole role, uint32_t cs)
{
	/* SPI1 on GPIO16..21, SPI2 on GPIO40..45, ALT4 [R]. */
	static const int sclk[2] = { 21, 42 };
	static const int mosi[2] = { 20, 41 };
	static const int miso[2] = { 19, 40 };
	static const int csPin[2][RPIAUXSPI_NCS] = {
		{ 18, 17, 16 },
		{ 43, 44, 45 },
	};

	if (ctrl > 1)
		return (-1);
	switch (role) {
	case RPIAUXSPI_PIN_SCLK:
		return (sclk[ctrl]);
	case RPIAUXSPI_PIN_MOSI:
		return (mosi[ctrl]);
	case RPIAUXSPI_PIN_MISO:
		return (miso[ctrl]);
	case RPIAUXSPI_PIN_CS:
		return (cs < RPIAUXSPI_NCS ? csPin[ctrl][cs] : -1);
	}
	return (-1);
}

int
rpiauxspiPinSysctl(char *buf, size_t len, uint32_t pin)
{
	int n;

	n = snprintf(buf, len, "dev.gpio.0.pin.%u.function", pin);
	return (((size_t)n >= len) ? ENOSPC : 0);
}

bool
rpiauxspiPinFuncOk(const char *func)
{

	return (func != NULL && strcmp(func, "alt4") == 0);
}

int
rpiauxspiClockParse(const uint32_t *val, uint32_t id, uint32_t *hz)
{

	if (val[0] != id || val[1] == 0)
		return (EPROTO);
	*hz = val[1];
	return (0);
}
