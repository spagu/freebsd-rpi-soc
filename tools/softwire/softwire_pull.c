/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Pull register sequences and pin checks; see softwire_pull.h. */

#include "rpibscs_pin.h"
#include "softwire_pull.h"

#define	SOFTWIRE_FSEL_OUTPUT	1u	/* GPFSEL value [R: bcm2835_gpio.c] */

#define	PINS(a, b, c, d)	((1ull << (a)) | (1ull << (b)) | \
	(1ull << (c)) | (1ull << (d)))

/*
 * Pins that may be touched: GPIO18 to 21 on every board (PCM, SPI1, BSC
 * slave in alt3 on the boards with it), GPIO8 to 11 as well on the Pi 4
 * (SPI0, BSC slave there).  The Pi 5 has a different GPIO block.
 */
static const struct softwireBoard softwireBoards[] = {
	{ RPISOC_BOARD_PI4, SOFTWIRE_SCHEME_BCM2711,
	    PINS(18, 19, 20, 21) | PINS(8, 9, 10, 11) },
	{ RPISOC_BOARD_ZERO2W, SOFTWIRE_SCHEME_BCM2835, PINS(18, 19, 20, 21) },
	{ RPISOC_BOARD_PI3, SOFTWIRE_SCHEME_BCM2835, PINS(18, 19, 20, 21) },
	{ RPISOC_BOARD_PI2, SOFTWIRE_SCHEME_BCM2835, PINS(18, 19, 20, 21) },
};

const struct softwireBoard *
softwireBoardFind(enum rpisocBoard board)
{
	unsigned int i;

	for (i = 0; i < sizeof(softwireBoards) / sizeof(softwireBoards[0]); i++)
		if (softwireBoards[i].board == board)
			return (&softwireBoards[i]);
	return (NULL);
}

void
softwirePullInit(struct softwirePull *p, volatile uint32_t *gpio,
    const struct softwireBoard *board, void (*wait)(void *), void *arg)
{
	unsigned int i;

	p->gpio = gpio;
	p->board = board;
	p->wait = wait;
	p->arg = arg;
	p->used = 0;
	for (i = 0; i < SOFTWIRE_PUP_WORDS; i++)
		p->saved[i] = 0;
	if (board->scheme == SOFTWIRE_SCHEME_BCM2711)
		for (i = 0; i < SOFTWIRE_PUP_WORDS; i++)
			p->saved[i] = gpio[SOFTWIRE_PUP0 + i];
}

int
softwirePinCheck(const struct softwirePull *p, unsigned int pin)
{

	if (pin >= 64 || ((p->board->allowMask >> pin) & 1) == 0)
		return (SOFTWIRE_E_PIN);
	if (rpibscsPinFunc(p->gpio, pin) == SOFTWIRE_FSEL_OUTPUT)
		return (SOFTWIRE_E_OUTPUT);
	return (SOFTWIRE_OK);
}

/* BCM2711: two bits of one word; 1 is up and 2 is down there. */
static void
softwirePullSet2711(struct softwirePull *p, unsigned int pin,
    unsigned int bits)
{
	volatile uint32_t *reg = &p->gpio[SOFTWIRE_PUP0 + pin / 16];
	unsigned int shift = (pin % 16) * 2;

	*reg = (*reg & ~(3u << shift)) | (bits << shift);
}

/* BCM2835: GPPUD, wait, clock the pin, wait, clear both. */
static void
softwirePullSet2835(struct softwirePull *p, unsigned int pin,
    unsigned int value)
{
	volatile uint32_t *clk = &p->gpio[SOFTWIRE_GPPUDCLK0 + pin / 32];

	p->gpio[SOFTWIRE_GPPUD] = value;
	p->wait(p->arg);
	*clk = 1u << (pin % 32);
	p->wait(p->arg);
	p->gpio[SOFTWIRE_GPPUD] = 0;
	*clk = 0;
}

void
softwirePullSet(struct softwirePull *p, unsigned int pin,
    enum softwirePullKind kind)
{
	/* Index by kind: off, down, up. */
	static const unsigned int bits2835[] = { 0, 1, 2 };
	static const unsigned int bits2711[] = { 0, 2, 1 };

	p->used |= 1ull << pin;
	if (p->board->scheme == SOFTWIRE_SCHEME_BCM2711)
		softwirePullSet2711(p, pin, bits2711[kind]);
	else
		softwirePullSet2835(p, pin, bits2835[kind]);
}

/* Write the GPFSEL field of `pin`. */
static void
softwireFuncSet(struct softwirePull *p, unsigned int pin, unsigned int func)
{
	volatile uint32_t *reg = &p->gpio[pin / 10];
	unsigned int shift = (pin % 10) * 3;

	*reg = (*reg & ~(7u << shift)) | (func << shift);
}

void
softwireDrive(struct softwirePull *p, unsigned int pin, unsigned int level)
{
	unsigned int func = rpibscsPinFunc(p->gpio, pin);

	p->gpio[(level != 0 ? SOFTWIRE_GPSET0 : SOFTWIRE_GPCLR0) + pin / 32] =
	    1u << (pin % 32);
	softwireFuncSet(p, pin, SOFTWIRE_FSEL_OUTPUT);
	softwirePullSet(p, pin,
	    level != 0 ? SOFTWIRE_PULL_UP : SOFTWIRE_PULL_DOWN);
	softwireFuncSet(p, pin, func);
}

unsigned int
softwireLevel(const struct softwirePull *p, unsigned int pin)
{

	return ((p->gpio[SOFTWIRE_GPLEV0 + pin / 32] >> (pin % 32)) & 1);
}

void
softwirePullRelease(struct softwirePull *p)
{
	unsigned int pin, shift;

	for (pin = 0; pin < 64; pin++) {
		if (((p->used >> pin) & 1) == 0)
			continue;
		if (p->board->scheme == SOFTWIRE_SCHEME_BCM2711) {
			shift = (pin % 16) * 2;
			softwirePullSet2711(p, pin,
			    (p->saved[pin / 16] >> shift) & 3);
		} else
			softwirePullSet2835(p, pin, 0);
	}
	p->used = 0;
}
