/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Registers of the BSC/SPI slave block, from the BCM2835 ARM Peripherals
 * chapter 11 [R].  Offsets are word indexes into the mapped block (byte
 * offset / 4).  The chapter has errata and unclear spots; what rests on
 * it alone is marked [U] in docs/modules.md and rpibscs.4.
 */

#ifndef _RPIBSCS_REG_H_
#define	_RPIBSCS_REG_H_

/* Bus address of the GPIO block, for the read-only pin function check. */
#define	RPIBSCS_GPIO_BUS	0x7e200000u

/* Registers (word index). */
#define	RPIBSCS_DR	0	/* data: read pops RX FIFO, write pushes TX FIFO */
#define	RPIBSCS_RSR	1	/* error flags */
#define	RPIBSCS_SLV	2	/* I2C slave address */
#define	RPIBSCS_CR	3	/* control */
#define	RPIBSCS_FR	4	/* flags */
#define	RPIBSCS_IFLS	5
#define	RPIBSCS_IMSC	6	/* interrupt mask: left 0, the module polls */

#define	RPIBSCS_DR_DATA		0xffu

/* RSR: error flags, cleared by writing 0 to them [U: or by writing 1]. */
#define	RPIBSCS_RSR_OE		(1u << 0)	/* RX overrun */
#define	RPIBSCS_RSR_UE		(1u << 1)	/* TX underrun */

#define	RPIBSCS_SLV_ADDR	0x7fu

/* CR. */
#define	RPIBSCS_CR_EN		(1u << 0)
#define	RPIBSCS_CR_SPI		(1u << 1)	/* not used */
#define	RPIBSCS_CR_I2C		(1u << 2)
#define	RPIBSCS_CR_BRK		(1u << 7)	/* stop and clear the FIFOs */
#define	RPIBSCS_CR_TXE		(1u << 8)
#define	RPIBSCS_CR_RXE		(1u << 9)

/* FR. */
#define	RPIBSCS_FR_TXBUSY	(1u << 0)
#define	RPIBSCS_FR_RXFE		(1u << 1)
#define	RPIBSCS_FR_TXFF		(1u << 2)
#define	RPIBSCS_FR_RXFF		(1u << 3)
#define	RPIBSCS_FR_TXFE		(1u << 4)
#define	RPIBSCS_FR_RXBUSY	(1u << 5)
#define	RPIBSCS_FR_TXLEVEL_SHIFT	6
#define	RPIBSCS_FR_RXLEVEL_SHIFT	11
#define	RPIBSCS_FR_LEVEL_MASK	0x1fu

/* GPFSEL: 3 bits per pin, 10 pins per word; alt3 is 7 [R]. */
#define	RPIBSCS_FSEL_ALT3	7u

#endif /* _RPIBSCS_REG_H_ */
