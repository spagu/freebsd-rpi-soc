/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* The rules of rpigio_rule.h. */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <errno.h>
#include <stdio.h>
#endif

#include "rpigio_rule.h"

#define	PIN_BIT(pin)	(1u << (pin))

bool
rpigioLayoutOk(uint32_t dir)
{

	return ((dir & PIN_BIT(RPIGIO_PIN_PWR)) != 0 &&
	    (dir & PIN_BIT(RPIGIO_PIN_WL_ON)) == 0);
}

uint32_t
rpigioDirWord(uint32_t dir, int pin)
{

	return (pin == RPIGIO_PIN_BT_ON ? dir & ~PIN_BIT(pin) : dir);
}

bool
rpigioDirOk(uint32_t before, uint32_t after, int pin)
{

	return (after == rpigioDirWord(before, pin) &&
	    (after & PIN_BIT(pin)) == 0);
}

uint32_t
rpigioWord(uint32_t data, int pin, bool high)
{

	return (high ? data | PIN_BIT(pin) : data & ~PIN_BIT(pin));
}

bool
rpigioWriteOk(uint32_t before, uint32_t after, uint32_t dir, int pin,
    bool high)
{
	uint32_t outputs = ~dir & ~PIN_BIT(pin);

	if (((after & PIN_BIT(pin)) != 0) != high)
		return (false);
	return (((before ^ after) & outputs) == 0);
}

uint32_t
rpigioPinCaps(uint32_t pin)
{

	switch (pin) {
	case RPIGIO_PIN_WL_ON:
		return (RPIGIO_CAP_OUTPUT);
	case RPIGIO_PIN_BT_ON:
		return (RPIGIO_CAP_INPUT | RPIGIO_CAP_OUTPUT);
	case RPIGIO_PIN_PWR:
		return (RPIGIO_CAP_INPUT);
	default:
		return (0);
	}
}

int
rpigioSetFlags(uint32_t pin, uint32_t flags)
{
	uint32_t caps = rpigioPinCaps(pin);

	return ((flags == RPIGIO_CAP_INPUT || flags == RPIGIO_CAP_OUTPUT) &&
	    (flags & caps) != 0 ? 0 : EINVAL);
}

void
rpigioPinName(uint32_t pin, char *name, size_t len)
{

	switch (pin) {
	case RPIGIO_PIN_WL_ON:
		snprintf(name, len, "WL_ON");
		break;
	case RPIGIO_PIN_BT_ON:
		snprintf(name, len, "BT_ON");
		break;
	case RPIGIO_PIN_PWR:
		snprintf(name, len, "PWR_GPIO");
		break;
	default:
		snprintf(name, len, "gio%u", (unsigned)pin);
		break;
	}
}

void
rpigioStateText(char *buf, size_t len, enum rpigioState state,
    uint32_t word1, uint32_t word2)
{

	switch (state) {
	case RPIGIO_STATE_OK:
		snprintf(buf, len, "attached: data 0x%08x dir 0x%08x",
		    (unsigned)word1, (unsigned)word2);
		break;
	case RPIGIO_STATE_CHECK:
		snprintf(buf, len, "check mode, nothing written: "
		    "data 0x%08x dir 0x%08x", (unsigned)word1,
		    (unsigned)word2);
		break;
	case RPIGIO_STATE_READONLY:
		snprintf(buf, len, "read-only, layout not as expected: "
		    "data 0x%08x dir 0x%08x", (unsigned)word1,
		    (unsigned)word2);
		break;
	default:
		snprintf(buf, len, "failed: before 0x%08x after 0x%08x",
		    (unsigned)word1, (unsigned)word2);
		break;
	}
}
