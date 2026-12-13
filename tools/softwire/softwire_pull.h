/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The SoC's internal pull resistors as a software wire: a pin that keeps
 * its alternate function sees the level its pull gives, so setting the
 * pull replaces a jumper.  This file holds what does not need the kernel:
 * the register sequences of both pull schemes, the board table with the
 * pins that may be touched, and the pin checks.
 *
 * Registers, as word indexes into the GPIO block (byte offset / 4):
 *   BCM2835 family (Pi 2 B, Pi 3 B, Zero 2 W): GPLEV0 0x34, GPPUD 0x94,
 *	GPPUDCLK0 0x98 [R: BCM2835 ARM Peripherals, GPIO chapter].  The
 *	sequence there: write GPPUD, wait 150 cycles, write the clock bit,
 *	wait 150 cycles, clear GPPUD and the clock.  The pull state is not
 *	readable.
 *   BCM2711 (Pi 4): GPIO_PUP_PDN_CNTRL_REG0.. from 0xe4, two bits per pin,
 *	sixteen pins per word, no wait [R: sys/arm/broadcom/bcm2835/
 *	bcm2835_gpio.c].  Encoding there: 0 none, 1 up, 2 down.  The state
 *	is readable, so it is saved at load and put back at unload.
 * The tree's gpio driver writes the same registers; a gpioctl on a pin
 * at the same moment is the only way the two can race.
 */

#ifndef _SOFTWIRE_PULL_H_
#define	_SOFTWIRE_PULL_H_

#ifdef _KERNEL
#include <sys/param.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

#include "rpisoc_board.h"

/* Results of the pin checks. */
#define	SOFTWIRE_OK		0
#define	SOFTWIRE_E_PIN		1	/* pin not in the board's allow-list */
#define	SOFTWIRE_E_OUTPUT	2	/* the pin is driven (function output) */

/* Word indexes in the GPIO block. */
#define	SOFTWIRE_GPSET0		7	/* 0x1c */
#define	SOFTWIRE_GPCLR0		10	/* 0x28 */
#define	SOFTWIRE_GPLEV0		13	/* 0x34 */
#define	SOFTWIRE_GPPUD		37	/* 0x94 */
#define	SOFTWIRE_GPPUDCLK0	38	/* 0x98, 0x9c for pins 32 to 57 */
#define	SOFTWIRE_PUP0		57	/* 0xe4 */
#define	SOFTWIRE_PUP_WORDS	4	/* 0xe4 to 0xf0: pins 0 to 57 */

enum softwireScheme {
	SOFTWIRE_SCHEME_BCM2835 = 1,
	SOFTWIRE_SCHEME_BCM2711
};

enum softwirePullKind {
	SOFTWIRE_PULL_OFF = 0,
	SOFTWIRE_PULL_DOWN,
	SOFTWIRE_PULL_UP
};

/* What differs between the boards: the scheme and the pins allowed. */
struct softwireBoard {
	enum rpisocBoard	board;
	enum softwireScheme	scheme;
	uint64_t		allowMask;	/* bit = GPIO number */
};

/* The board's entry, NULL for a board without one (Pi 5, unknown). */
const struct softwireBoard *softwireBoardFind(enum rpisocBoard board);

struct softwirePull {
	volatile uint32_t	*gpio;		/* mapped GPIO block */
	const struct softwireBoard *board;
	void			(*wait)(void *arg);	/* >= 150 GPIO clock cycles */
	void			*arg;
	uint32_t		saved[SOFTWIRE_PUP_WORDS];	/* BCM2711 */
	uint64_t		used;		/* pins pulled since init */
};

/* Fill `p`; on a BCM2711 the pull words are saved here. */
void	softwirePullInit(struct softwirePull *p, volatile uint32_t *gpio,
	    const struct softwireBoard *board, void (*wait)(void *),
	    void *arg);

/*
 * SOFTWIRE_OK when `pin` may be pulled: in the allow-list and not an
 * output.  The pin function is read from GPFSEL each time.
 */
int	softwirePinCheck(const struct softwirePull *p, unsigned int pin);

/* Set the pull of a checked pin. */
void	softwirePullSet(struct softwirePull *p, unsigned int pin,
	    enum softwirePullKind kind);

/*
 * Put `pin` on `level` with a steep edge: the pin is an output for the time
 * its pull takes to change, then has its function again and the pull holds
 * the level.  An edge made by a pull alone is slow enough that a clock
 * input can count it twice [M].  Only for a line nothing else drives.
 */
void	softwireDrive(struct softwirePull *p, unsigned int pin,
	    unsigned int level);

/* GPLEV of `pin`, 0 or 1. */
unsigned int	softwireLevel(const struct softwirePull *p, unsigned int pin);

/*
 * Undo every pull set since init: no pull on a BCM2835 (the earlier state
 * is not readable, the firmware's default is not restored), the saved
 * bits of the used pins on a BCM2711.  Safe to call twice.
 */
void	softwirePullRelease(struct softwirePull *p);

#endif /* _SOFTWIRE_PULL_H_ */
