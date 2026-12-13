/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * RNG registers, offsets from the block base (profile rngBase).  Source:
 * the bcm2838 ("brcm,bcm2711-rng200") and bcm2835 configurations of
 * FreeBSD bcm2835_rng.c [R]; only what that driver uses is listed.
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

/*
 * The BCM2835 block: RNG_CTRL as above, the word count in bits 31:24 of
 * the status register, which also takes the warm-up count, and an
 * interrupt mask whose bit 0 turns the interrupt off.
 */
#define	RPIRNG_2835_STATUS		RPIRNG_W(0x04)
#define	RPIRNG_2835_COUNT_SHIFT		24
#define	RPIRNG_2835_WARMUP		0x00040000U
#define	RPIRNG_2835_DATA		RPIRNG_W(0x08)
#define	RPIRNG_2835_INTR_MASK		RPIRNG_W(0x10)
#define	RPIRNG_2835_INTR_OFF		0x00000001U

/*
 * Empty reads in a row that mean a stall.  RNG200: the driver's
 * RNG_STALL_COUNT_DEFAULT [R].  The BCM2835 block is empty for about 33
 * reads of random(4) (2 s) while it warms up [M], and a restart warms it up
 * again; the driver, one read in four seconds, waits 40 s [R], which is 400
 * reads at random(4)'s ten a second.
 */
#define	RPIRNG_STALL_COUNT		10U
#define	RPIRNG_2835_STALL_COUNT		400U

#endif /* _RPIRNG_REG_H_ */
