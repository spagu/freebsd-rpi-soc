/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * RNG200 registers, offsets from the block base (profile rngBase).
 * Source: Linux drivers/char/hw_random/iproc-rng200.c [R]; the names
 * are the same, the values were checked against the bcm2838 setup of
 * FreeBSD bcm2835_rng.c (control 0x00, status 0x18, data 0x20,
 * count 0x24) [R].
 */

#ifndef _RPIRNG_REG_H_
#define	_RPIRNG_REG_H_

/* Word index of a byte offset. */
#define	RPIRNG_W(off)			((off) / 4)

#define	RPIRNG_CTRL			RPIRNG_W(0x00)
#define	RPIRNG_CTRL_RBGEN_MASK		0x00001fffU	/* enable bits */
#define	RPIRNG_CTRL_DIV_SHIFT		13

#define	RPIRNG_RNG_RESET		RPIRNG_W(0x04)
#define	RPIRNG_RBG_RESET		RPIRNG_W(0x08)
#define	RPIRNG_RESET_BIT		0x00000001U

#define	RPIRNG_BIT_COUNT		RPIRNG_W(0x0c)	/* warm-up progress */
#define	RPIRNG_BIT_COUNT_THRESHOLD	RPIRNG_W(0x10)

#define	RPIRNG_STATUS			RPIRNG_W(0x18)	/* write 1s to clear */
#define	RPIRNG_STATUS_LOCKOUT		0x80000000U	/* master fail */
#define	RPIRNG_STATUS_NIST_FAIL		0x00000020U
#define	RPIRNG_STATUS_ERROR		\
	(RPIRNG_STATUS_LOCKOUT | RPIRNG_STATUS_NIST_FAIL)

#define	RPIRNG_FIFO_DATA		RPIRNG_W(0x20)
#define	RPIRNG_FIFO_COUNT		RPIRNG_W(0x24)
#define	RPIRNG_FIFO_COUNT_MASK		0x000000ffU	/* words in the FIFO */
#define	RPIRNG_FIFO_THRESHOLD_SHIFT	8

/* Values the bcm2711 setup of Linux writes [R]. */
#define	RPIRNG_INIT_BIT_THRESHOLD	0x00040000U	/* discard first bits */
#define	RPIRNG_INIT_FIFO_THRESHOLD	2U
#define	RPIRNG_INIT_DIV			0x3U		/* 1 MHz sampling */

/* Reads wait for this many bits generated since enabling [R]. */
#define	RPIRNG_WARMUP_BITS		16U

#endif /* _RPIRNG_REG_H_ */
