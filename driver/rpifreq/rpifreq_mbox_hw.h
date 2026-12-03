/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Polling client of the VideoCore mailbox registers.  Works on a
 * `volatile uint32_t *` so host tests can run it on an array; delay and
 * poll limit are injected so tests can simulate FULL, EMPTY, timeouts
 * and replies on the wrong channel.  Kernel-independent.
 *
 * Registers, byte offsets from the block base [R: Linux
 * drivers/mailbox/bcm2835-mailbox.c]: MAIL0_RD 0x00 (firmware to ARM),
 * MAIL0_STA 0x18, MAIL1_WRT 0x20 (ARM to firmware), MAIL1_STA 0x38.
 * Status bit 31 is FULL, bit 30 is EMPTY.  A word carries the data in
 * bits 31:4 (a 16-byte aligned bus address) and the channel in 3:0.
 */

#ifndef _RPIFREQ_MBOX_HW_H_
#define	_RPIFREQ_MBOX_HW_H_

#ifdef _KERNEL
#include <sys/types.h>
#include <sys/errno.h>
#else
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#endif

#define	RPIFREQ_MBOX_MAIL0_RD	(0x00 / 4)
#define	RPIFREQ_MBOX_MAIL0_STA	(0x18 / 4)
#define	RPIFREQ_MBOX_MAIL1_WRT	(0x20 / 4)
#define	RPIFREQ_MBOX_MAIL1_STA	(0x38 / 4)

#define	RPIFREQ_MBOX_FULL	0x80000000u
#define	RPIFREQ_MBOX_EMPTY	0x40000000u
#define	RPIFREQ_MBOX_CHAN_MASK	0x0000000fu
#define	RPIFREQ_MBOX_CHAN_PROP	8u	/* property tags, ARM to VC */

#define	RPIFREQ_MBOX_POLL_US	1u	/* delay between two status reads */

struct rpifreqMboxHw {
	volatile uint32_t	*regs;		/* block base, as words */
	uint32_t		pollLimit;	/* status reads before ETIMEDOUT */
	void			(*delayUs)(void *arg, uint32_t us);
	void			*delayArg;
};

/*
 * Write `addr | chan` once MAIL1 is not full.  EINVAL when chan > 15 or
 * the low 4 bits of addr are set; ETIMEDOUT after pollLimit reads of a
 * full mailbox (nothing written).
 */
int rpifreqMboxSend(const struct rpifreqMboxHw *hw, uint32_t chan,
	    uint32_t addr);

/*
 * Read words from MAIL0 until one carries `chan`; words of other
 * channels are read and dropped.  *addr gets the data bits (low 4
 * cleared).  Every status read counts against pollLimit, so a stream of
 * wrong-channel words also ends: ETIMEDOUT.  EINVAL when chan > 15.
 */
int rpifreqMboxRecv(const struct rpifreqMboxHw *hw, uint32_t chan,
	    uint32_t *addr);

/* Read and drop stale MAIL0 words, at most pollLimit of them. */
void rpifreqMboxDrain(const struct rpifreqMboxHw *hw);

/*
 * Drain, send `addr | chan`, receive on `chan`.  EIO when the reply
 * does not echo addr.  Errors of Send and Recv otherwise.
 */
int rpifreqMboxCall(const struct rpifreqMboxHw *hw, uint32_t chan,
	    uint32_t addr);

#endif /* _RPIFREQ_MBOX_HW_H_ */
