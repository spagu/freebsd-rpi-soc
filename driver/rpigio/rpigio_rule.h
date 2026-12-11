/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Rules of the Pi 5 GIO bank 0 that need no kernel: the layout check,
 * the data word of a store, the read-back check, which pins have which
 * capability, their names and the state text.  Host-tested
 * (tests/test_gio.c); rpigio.c and rpigio_pin.c apply them.
 *
 * Assumed layout, not public [U]: one data word and one direction word
 * (1 = input), no set or clear registers, so every store is a
 * read-modify-write of the whole data word.
 */

#ifndef _RPIGIO_RULE_H_
#define	_RPIGIO_RULE_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

#define	RPIGIO_NPINS		32	/* width of bank 0 */
#define	RPIGIO_PIN_PWR		20	/* PWR_GPIO, the power button: input */
#define	RPIGIO_PIN_WL_ON	28	/* WL_ON: settable output */
#define	RPIGIO_PIN_BT_ON	29	/* BT_ON: settable output */

/* Same values as GPIO_PIN_INPUT and GPIO_PIN_OUTPUT (sys/gpio.h). */
#define	RPIGIO_CAP_INPUT	0x00000001u
#define	RPIGIO_CAP_OUTPUT	0x00000002u

/* Room for the longest name, gpio.h's GPIOMAXNAME. */
#define	RPIGIO_NAME_LEN		64

/* Room for the longest state text. */
#define	RPIGIO_TEXT_LEN		96

enum rpigioState {
	RPIGIO_STATE_OK,	/* layout as expected, stores allowed */
	RPIGIO_STATE_CHECK,	/* layout as expected, check mode: stores EIO */
	RPIGIO_STATE_READONLY,	/* layout not as expected: stores EIO */
	RPIGIO_STATE_FAILED,	/* a read-back went wrong: stores EIO */
};

/*
 * True when the direction word `dir` fits the board: PWR_GPIO an input,
 * WL_ON an output.  BT_ON may be either: the firmware leaves it an input
 * until something makes it an output.  Other bits are not looked at.
 */
bool	rpigioLayoutOk(uint32_t dir);

/* `data` with `pin` set to `high`, every other bit as it is. */
uint32_t rpigioWord(uint32_t data, int pin, bool high);

/*
 * Whether a store of `pin` to `high` took: the pin reads back as
 * written and no other output moved.  `before` and `after` are the
 * data word around the store, `dir` the direction word; input bits are
 * left out because the power button changes on its own.
 */
bool	rpigioWriteOk(uint32_t before, uint32_t after, uint32_t dir,
	    int pin, bool high);

/*
 * `dir` with `pin` made an output (its bit cleared), every other bit as it
 * is.  Only BT_ON's direction is ever changed; for any other pin `dir` is
 * returned unchanged.
 */
uint32_t rpigioDirWord(uint32_t dir, int pin);

/*
 * Whether a direction store took: `after` is `before` with `pin` made an
 * output and no other bit changed.
 */
bool	rpigioDirOk(uint32_t before, uint32_t after, int pin);

/*
 * RPIGIO_CAP_* of `pin`: output for 28, input and output for 29, input
 * for 20, else 0.
 */
uint32_t rpigioPinCaps(uint32_t pin);

/*
 * Whether gpio(4) may be told `flags` for `pin`: 0 when it is exactly one
 * of the pin's capabilities, EINVAL otherwise.  Whether that needs a
 * write is for the caller (rpigio_pin.c) to see.
 */
int	rpigioSetFlags(uint32_t pin, uint32_t flags);

/* WL_ON, BT_ON, PWR_GPIO, else "gio<pin>". */
void	rpigioPinName(uint32_t pin, char *name, size_t len);

/*
 * The text of dev.gpio.<unit>.state; `word1` and `word2` are data and
 * direction at attach, or data before and after the failed store.
 */
void	rpigioStateText(char *buf, size_t len, enum rpigioState state,
	    uint32_t word1, uint32_t word2);

#endif /* _RPIGIO_RULE_H_ */
