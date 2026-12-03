/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Power-state value buffers.  See rpipower_prop.h.
 */

#include "rpipower_prop.h"

void
rpipowerPropGetState(uint32_t *val, uint32_t id)
{

	val[0] = id;
	val[1] = RPIPOWER_SENTINEL;
}

void
rpipowerPropSetState(uint32_t *val, uint32_t id, bool on, bool wait)
{

	val[0] = id;
	val[1] = (on ? RPIPOWER_STATE_ON : 0) |
	    (wait ? RPIPOWER_STATE_WAIT : 0);
}

void
rpipowerPropGetTiming(uint32_t *val, uint32_t id)
{

	val[0] = id;
	val[1] = RPIPOWER_SENTINEL;
}

int
rpipowerPropParseState(const uint32_t *val, uint32_t id, bool *on)
{

	if (val[0] != id || (val[1] & RPIPOWER_STATE_RESERVED) != 0)
		return (EPROTO);
	if ((val[1] & RPIPOWER_STATE_NOEXIST) != 0)
		return (ENODEV);
	*on = (val[1] & RPIPOWER_STATE_ON) != 0;
	return (0);
}

int
rpipowerPropParseTiming(const uint32_t *val, uint32_t id, uint32_t *us)
{

	if (val[0] != id || val[1] == RPIPOWER_SENTINEL)
		return (EPROTO);
	*us = val[1];
	return (0);
}
