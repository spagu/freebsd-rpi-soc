/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * RNG200 registers, offsets from the block base (profile rngBase).
 * Source: the bcm2838 configuration of FreeBSD bcm2835_rng.c [R]
 * ("brcm,bcm2711-rng200"); only what that driver uses is listed.
 */

#ifndef _RPIRNG_REG_H_
#define	_RPIRNG_REG_H_

/* Word index of a byte offset. */
#define	RPIRNG_W(off)			((off) / 4)

/* RNG_CTRL, offset 0x00 [R] FreeBSD bcm2835_rng.c. */
#define	RPIRNG_CTRL			RPIRNG_W(0x00)
/* RNG_RBGEN_BIT, bit 0: enable the generator [R] FreeBSD bcm2835_rng.c. */
#define	RPIRNG_CTRL_RBGEN		0x00000001U

/* BCM2838_RNG_DATA, offset 0x20: one FIFO word [R] FreeBSD bcm2835_rng.c. */
#define	RPIRNG_FIFO_DATA		RPIRNG_W(0x20)

/* BCM2838_RNG_COUNT, offset 0x24: words available [R] FreeBSD bcm2835_rng.c. */
#define	RPIRNG_FIFO_COUNT		RPIRNG_W(0x24)
/* BCM2838_COUNT_VAL_MASK, shift 0 [R] FreeBSD bcm2835_rng.c. */
#define	RPIRNG_FIFO_COUNT_MASK		0x000000ffU

/* RNG_STALL_COUNT_DEFAULT: empty reads in a row that mean a stall [R]. */
#define	RPIRNG_STALL_COUNT		10U

#endif /* _RPIRNG_REG_H_ */
