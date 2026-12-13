/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Auxiliary block registers: SPI1 and SPI2 and the enable word they
 * share with the mini UART.  Source: the BCM2835 ARM Peripherals
 * datasheet, chapter 2 [R].  Offsets are bytes from the start of the
 * auxiliary block (bus address 0x7e215000); controller registers from
 * the controller's own window.
 *
 * The datasheet contradicts itself on the data registers: the register
 * map at the head of the chapter lists IO at 0x90 and PEEK at 0x94 of
 * SPI1, the register descriptions give PEEK at 0x8c, IO at 0xa0..0xac
 * and TXHOLD at 0xb0..0xbc (and +0x40 for SPI2).  This code follows the
 * descriptions, which a board confirmed: data leaves the pins when written
 * to 0xa0 and 0xb0 and the receive level falls on a read of 0xa0 [M].  The
 * STAT description overlaps itself (bit count 5:0 and the flags), and the
 * level fields it gives are not where the block has them; the layout below
 * is the measured one.
 */

#ifndef _RPIAUXSPI_REG_H_
#define	_RPIAUXSPI_REG_H_

/* AUXENB [R]: bit 0 mini UART, bit 1 SPI1, bit 2 SPI2. */
#define	RPIAUXSPI_ENABLES_OFF		0x04u
#define	RPIAUXSPI_ENB_UART		0x01u
#define	RPIAUXSPI_ENB_SPI1		0x02u
#define	RPIAUXSPI_ENB_SPI2		0x04u

/* Controller windows [R]: SPI1 at 0x80, SPI2 at 0xc0, 0x40 bytes each. */
#define	RPIAUXSPI_SPI1_OFF		0x80u
#define	RPIAUXSPI_SPI2_OFF		0xc0u
#define	RPIAUXSPI_WINDOW		0x40u

/* Registers, from the controller's window [R]. */
#define	RPIAUXSPI_CNTL0			0x00u
#define	RPIAUXSPI_CNTL1			0x04u
#define	RPIAUXSPI_STAT			0x08u
#define	RPIAUXSPI_PEEK			0x0cu
#define	RPIAUXSPI_IO			0x20u	/* write: CS released after */
#define	RPIAUXSPI_TXHOLD		0x30u	/* write: CS kept asserted */

/* CNTL0 [R]. */
#define	RPIAUXSPI_CNTL0_SPEED_SHIFT	20
#define	RPIAUXSPI_CNTL0_SPEED_MAX	0xfffu
#define	RPIAUXSPI_CNTL0_CS_SHIFT	17	/* pattern while active */
#define	RPIAUXSPI_CNTL0_VARWIDTH	(1u << 14)
#define	RPIAUXSPI_CNTL0_HOLD_SHIFT	12	/* extra MOSI hold time */
#define	RPIAUXSPI_CNTL0_HOLD_1		1u	/* system clocks */
#define	RPIAUXSPI_CNTL0_HOLD_4		2u
#define	RPIAUXSPI_CNTL0_HOLD_7		3u
#define	RPIAUXSPI_CNTL0_ENABLE		(1u << 11)
#define	RPIAUXSPI_CNTL0_INRISING	(1u << 10)
#define	RPIAUXSPI_CNTL0_CLEARFIFOS	(1u << 9)
#define	RPIAUXSPI_CNTL0_OUTRISING	(1u << 8)
#define	RPIAUXSPI_CNTL0_INVCLK		(1u << 7)
#define	RPIAUXSPI_CNTL0_MSBOUT		(1u << 6)

/* CNTL1 [R]: shift in MS bit first; no interrupts, no extra CS time. */
#define	RPIAUXSPI_CNTL1_MSBIN		(1u << 1)

/*
 * STAT [M]: read on a Zero 2 W during and after transfers of one and four
 * bytes.  Bits 5:0 count the bits left in the beat.
 */
#define	RPIAUXSPI_STAT_TXLEVEL_SHIFT	28
#define	RPIAUXSPI_STAT_RXLEVEL_SHIFT	20
#define	RPIAUXSPI_STAT_LEVEL_MASK	0x7u	/* 0 to 4 entries */
#define	RPIAUXSPI_STAT_TXEMPTY		(1u << 9)
#define	RPIAUXSPI_STAT_RXFULL		(1u << 8)
#define	RPIAUXSPI_STAT_RXEMPTY		(1u << 7)
#define	RPIAUXSPI_STAT_BUSY		(1u << 6)

/* TX word in variable-width mode [R]: bits 28:24 length, 23:0 data. */
#define	RPIAUXSPI_TX_LEN_SHIFT		24
#define	RPIAUXSPI_TX_DATA_BITS		24

#endif /* _RPIAUXSPI_REG_H_ */
