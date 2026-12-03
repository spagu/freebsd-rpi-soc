/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The power tags through the tree's firmware device.  Only the tree's
 * bcm2835_firmware is used (no own mailbox client): the module needs it
 * attached, as it is on the Pi 4 and the Zero 2 W.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>

#include <arm/broadcom/bcm2835/bcm2835_firmware.h>

#include "rpipower_prop.h"
#include "rpipower_var.h"

/* The tree's firmware device, if attached; NULL otherwise. */
device_t
rpipowerFwFind(void)
{
	devclass_t dc;
	device_t fwDev;

	dc = devclass_find("bcm2835_firmware");
	if (dc == NULL)
		return (NULL);
	fwDev = devclass_get_device(dc, 0);
	if (fwDev == NULL || !device_is_attached(fwDev))
		return (NULL);
	return (fwDev);
}

static int
rpipowerFwCall(device_t fw, uint32_t tag, uint32_t *val)
{

	return (bcm2835_firmware_property(fw, tag, val,
	    RPIPOWER_VAL_WORDS * sizeof(uint32_t)));
}

int
rpipowerFwGetState(device_t fw, uint32_t id, bool *on)
{
	uint32_t val[RPIPOWER_VAL_WORDS];
	int error;

	rpipowerPropGetState(val, id);
	error = rpipowerFwCall(fw, RPIPOWER_TAG_GET_POWER_STATE, val);
	if (error != 0)
		return (error);
	return (rpipowerPropParseState(val, id, on));
}

int
rpipowerFwGetTiming(device_t fw, uint32_t id, uint32_t *us)
{
	uint32_t val[RPIPOWER_VAL_WORDS];
	int error;

	rpipowerPropGetTiming(val, id);
	error = rpipowerFwCall(fw, RPIPOWER_TAG_GET_TIMING, val);
	if (error != 0)
		return (error);
	return (rpipowerPropParseTiming(val, id, us));
}

int
rpipowerFwSetState(device_t fw, uint32_t id, bool on)
{
	uint32_t val[RPIPOWER_VAL_WORDS];
	bool now;
	int error;

	rpipowerPropSetState(val, id, on, on);	/* wait only when powering up */
	error = rpipowerFwCall(fw, RPIPOWER_TAG_SET_POWER_STATE, val);
	if (error != 0)
		return (error);
	error = rpipowerPropParseState(val, id, &now);
	if (error != 0)
		return (error);
	/* The answer may be an echo of the request: ask again. */
	error = rpipowerFwGetState(fw, id, &now);
	if (error != 0)
		return (error);
	return (now == on ? 0 : EIO);
}
