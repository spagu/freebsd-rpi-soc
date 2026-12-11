/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Kernel-independent logic of rpiauxspi (host tests: tests/test_auxspi.c):
 * where the registers are, the clock divider, the control words, how a
 * transfer is cut into FIFO loads, the pins, and the read-modify-write
 * rules for the AUX_ENABLES word that the mini UART shares.
 *
 * The controller shifts in beats of 8 bits, in variable-width mode, most
 * significant bit first.  The hardware has independent clock-in edge,
 * clock-out edge and idle-level controls, so all four SPI modes exist
 * [R: datasheet 2.3.4, AUXSPI0/1_CNTL0].  Chip select is native and
 * active low only [R: CS pins are CEx_N, CNTL0 "pattern output ... when
 * active"]; SPIBUS_CS_HIGH is refused.
 */

#ifndef _RPIAUXSPI_HW_H_
#define	_RPIAUXSPI_HW_H_

#ifdef _KERNEL
#include <sys/types.h>
#include <sys/errno.h>
#else
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

#define	RPIAUXSPI_FIFO_DEPTH	4u		/* entries each way [R] */
#define	RPIAUXSPI_NCS		3u		/* chip selects [R] */
#define	RPIAUXSPI_CS_HIGH	(1u << 31)	/* SPIBUS_CS_HIGH, refused */
#define	RPIAUXSPI_BEAT_BITS	8u
#define	RPIAUXSPI_NO_CNTL0	0xffffffffu	/* cache value: unknown */

/* Where a controller is, from the DT window of its node. */
struct rpiauxspiLoc {
	uint32_t	ctrl;		/* 0: SPI1, 1: SPI2 */
	uint64_t	auxBase;	/* start of the auxiliary block */
	uint32_t	enableBit;	/* its bit in AUX_ENABLES */
};

/*
 * The controller whose window starts at `start` and is `count` bytes:
 * the offset inside the 4 KiB page is 0x80 (SPI1) or 0xc0 (SPI2) and the
 * length 0x40.  ENXIO otherwise.
 */
int	rpiauxspiLocate(uint64_t start, uint64_t count,
	    struct rpiauxspiLoc *loc);

/*
 * AUX_ENABLES after setting `bit`, nothing else changed.  *weSet tells
 * whether the bit was clear before, i.e. whether this module owns it.
 */
uint32_t rpiauxspiEnablesSet(uint32_t cur, uint32_t bit, bool *weSet);

/* AUX_ENABLES after clearing `bit` when weSet; unchanged otherwise. */
uint32_t rpiauxspiEnablesClear(uint32_t cur, uint32_t bit, bool weSet);

/*
 * The SPEED field and the clock it gives for the system clock `sysHz`
 * and a wanted clock of at most `wantHz`: sysHz / (2 * (speed + 1))
 * [R: datasheet 2.3.1].  EINVAL for a zero argument, ERANGE when even
 * the slowest setting (speed 0xfff) is faster than `wantHz`.  A request
 * above sysHz / 2 gets sysHz / 2.
 */
int	rpiauxspiDivider(uint32_t sysHz, uint32_t wantHz, uint32_t *speed,
	    uint32_t *gotHz);

/* The chip select number in a spibus cs word; EINVAL for CS_HIGH or > 2. */
int	rpiauxspiCsIndex(uint32_t csField, uint32_t *cs);

/*
 * CNTL0 for a transfer: enabled, variable width, MSB first, the CS
 * pattern with only line `cs` low, the idle level and edges of SPI mode
 * `mode` (0..3, CPOL = bit 1, CPHA = bit 0).  EINVAL when speed, mode or
 * cs is out of range.  The FIFO-clear bit is not set.
 */
int	rpiauxspiCntl0(uint32_t speed, uint32_t mode, uint32_t cs,
	    uint32_t *word);

/* The FIFO word for one byte: 8-bit beat, left aligned in 24 bits. */
uint32_t rpiauxspiTxWord(uint8_t byte);

/* The byte in a receive FIFO word (the beat shifted in at the bottom). */
uint8_t	rpiauxspiRxByte(uint32_t word);

/*
 * Data register for a byte: TXHOLD keeps CS asserted afterwards, IO
 * releases it.  CS is released after the last byte unless keepCs.
 */
uint32_t rpiauxspiIoReg(bool last, bool keepCs);

/* How many bytes go into the FIFO next: min(remaining, FIFO depth). */
uint32_t rpiauxspiChunk(uint32_t remaining);

/* Fields of STAT. */
uint32_t rpiauxspiStatTxLevel(uint32_t stat);
uint32_t rpiauxspiStatRxLevel(uint32_t stat);
bool	rpiauxspiStatBusy(uint32_t stat);

/*
 * Microseconds to wait for `beats` beats at `hz`: twelve bit times per
 * beat and four more for chip select set-up and hold, twice over, and
 * a millisecond; at most ten seconds.  hz 0 gives the ten seconds.
 */
uint32_t rpiauxspiTimeoutUs(uint32_t hz, uint32_t beats);

/* The command and data parts of one spibus transfer, as given to it. */
struct rpiauxspiBuf {
	const uint8_t	*txCmd;
	uint8_t		*rxCmd;
	uint32_t	txCmdSz;
	uint32_t	rxCmdSz;
	const uint8_t	*txData;
	uint8_t		*rxData;
	uint32_t	txDataSz;
	uint32_t	rxDataSz;
};

/*
 * EINVAL unless the transmit and receive sizes of each part agree, a
 * transmit buffer exists where its size is not zero, and the total fits
 * in 32 bits.  A missing receive buffer is allowed: the bytes are dropped.
 */
int	rpiauxspiBufCheck(const struct rpiauxspiBuf *b);

/* Bytes in command and data together (after rpiauxspiBufCheck()). */
uint32_t rpiauxspiBufTotal(const struct rpiauxspiBuf *b);

/* Transmit byte number `i` of the command part followed by the data. */
uint8_t	rpiauxspiBufTx(const struct rpiauxspiBuf *b, uint32_t i);

/* Store receive byte number `i`; dropped when that part has no buffer. */
void	rpiauxspiBufRx(const struct rpiauxspiBuf *b, uint32_t i,
	    uint8_t byte);

enum rpiauxspiPinRole {
	RPIAUXSPI_PIN_SCLK,
	RPIAUXSPI_PIN_MOSI,
	RPIAUXSPI_PIN_MISO,
	RPIAUXSPI_PIN_CS,		/* `cs` selects which */
};

/*
 * The GPIO number of a controller's pin [R: datasheet table 6-31, ALT4]:
 * SPI1 on 16 to 21, SPI2 on 40 to 45.  -1 for an unknown controller or
 * chip select.
 */
int	rpiauxspiPin(uint32_t ctrl, enum rpiauxspiPinRole role, uint32_t cs);

/* "dev.gpio.0.pin.<pin>.function" into buf; ENOSPC when it does not fit. */
int	rpiauxspiPinSysctl(char *buf, size_t len, uint32_t pin);

/* True when the function string of the gpio driver is "alt4". */
bool	rpiauxspiPinFuncOk(const char *func);

/*
 * The clock rate in a GET_CLOCK_RATE reply (id, rate): EPROTO when the
 * id differs from `id` or the rate is 0.
 */
int	rpiauxspiClockParse(const uint32_t *val, uint32_t id, uint32_t *hz);

#endif /* _RPIAUXSPI_HW_H_ */
