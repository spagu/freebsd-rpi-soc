/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Route to the firmware: the tree's bcm2835_firmware device when one is
 * attached and answers, otherwise the own mailbox client.  Callers see
 * one call, rpifreqFwCall(), whatever the route.
 *
 * The own client is used only when hw.rpifreq.mailbox=1: the firmware
 * writes its reply to the buffer's bus address, and that this equals
 * the physical address on the Pi 5 is not yet confirmed [U: dma-ranges
 * of the firmware node in the device tree the Pi 5's firmware leaves on
 * the boot partition].  A wrong address would let the firmware write
 * into memory the kernel owns.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>

#include <arm/broadcom/bcm2835/bcm2835_firmware.h>

#include "rpifreq_prop.h"
#include "rpifreq_var.h"

CTASSERT(RPIFREQ_TAG_GET_CLOCK_RATE == BCM2835_FIRMWARE_TAG_GET_CLOCK_RATE);
CTASSERT(RPIFREQ_TAG_SET_CLOCK_RATE == BCM2835_FIRMWARE_TAG_SET_CLOCK_RATE);
CTASSERT(RPIFREQ_TAG_GET_MAX_CLOCK_RATE ==
    BCM2835_FIRMWARE_TAG_GET_MAX_CLOCK_RATE);
CTASSERT(RPIFREQ_TAG_GET_MIN_CLOCK_RATE ==
    BCM2835_FIRMWARE_TAG_GET_MIN_CLOCK_RATE);
CTASSERT(RPIFREQ_CLOCK_ARM == BCM2835_FIRMWARE_CLOCK_ID_ARM);

const char *
rpifreqFwRouteName(const struct rpifreqFw *fw)
{

	switch (fw->route) {
	case RPIFREQ_ROUTE_FIRMWARE:
		return ("firmware");
	case RPIFREQ_ROUTE_MAILBOX:
		return ("mailbox");
	default:
		return ("");
	}
}

/* val holds reqWords request values, valWords words in all. */
int
rpifreqFwCall(struct rpifreqFw *fw, uint32_t tag, uint32_t *val,
    uint32_t reqWords, uint32_t valWords, uint32_t respWords)
{

	switch (fw->route) {
	case RPIFREQ_ROUTE_FIRMWARE:
		return (bcm2835_firmware_property(fw->fwDev, tag, val,
		    valWords * sizeof(uint32_t)));
	case RPIFREQ_ROUTE_MAILBOX:
		return (rpifreqMboxProperty(&fw->mbox, tag, val, reqWords,
		    valWords, respWords));
	default:
		return (ENXIO);
	}
}

/* GET_CLOCK_RATE, GET_MAX_ or GET_MIN_CLOCK_RATE of the ARM clock. */
int
rpifreqFwClockRate(struct rpifreqFw *fw, uint32_t tag, uint32_t *hz)
{
	uint32_t val[2] = { RPIFREQ_CLOCK_ARM, 0 };
	int error;

	error = rpifreqFwCall(fw, tag, val, 1, 2, 2);
	if (error != 0)
		return (error);
	if (val[0] != RPIFREQ_CLOCK_ARM || val[1] == 0)
		return (EIO);
	*hz = val[1];
	return (0);
}

/*
 * SET_CLOCK_RATE of the ARM clock: clock id and rate, two words, as the
 * tree's bcm2835_cpufreq sends it [R].
 */
int
rpifreqFwSetClockRate(struct rpifreqFw *fw, uint32_t hz, uint32_t *gotHz)
{
	uint32_t val[2] = { RPIFREQ_CLOCK_ARM, hz };
	int error;

	error = rpifreqFwCall(fw, RPIFREQ_TAG_SET_CLOCK_RATE, val, 2, 2, 2);
	if (error != 0)
		return (error);
	if (val[0] != RPIFREQ_CLOCK_ARM || val[1] == 0)
		return (EIO);
	*gotHz = val[1];
	return (0);
}

/* The tree's firmware device, if attached and answering a read. */
static bool
rpifreqFwTryFirmware(struct rpifreqFw *fw)
{
	devclass_t dc;
	device_t fwDev;
	uint32_t hz;

	dc = devclass_find("bcm2835_firmware");
	if (dc == NULL)
		return (false);
	fwDev = devclass_get_device(dc, 0);
	if (fwDev == NULL || !device_is_attached(fwDev))
		return (false);

	fw->fwDev = fwDev;
	fw->route = RPIFREQ_ROUTE_FIRMWARE;
	if (rpifreqFwClockRate(fw, RPIFREQ_TAG_GET_MAX_CLOCK_RATE, &hz) == 0)
		return (true);
	fw->fwDev = NULL;
	fw->route = RPIFREQ_ROUTE_NONE;
	return (false);
}

int
rpifreqFwOpen(struct rpifreqFw *fw, device_t dev, uint64_t mboxBase)
{
	uint32_t hz;
	int error;

	memset(fw, 0, sizeof(*fw));
	if (!rpifreqFwTryFirmware(fw)) {
		if (rpifreqMailboxAllowed == 0) {
			device_printf(dev, "no firmware device; the own mailbox "
			    "client needs hw.rpifreq.mailbox=1\n");
			return (ENXIO);
		}
		error = rpifreqMboxOpen(&fw->mbox, mboxBase);
		if (error != 0)
			return (error);
		fw->route = RPIFREQ_ROUTE_MAILBOX;
		error = rpifreqFwClockRate(fw, RPIFREQ_TAG_GET_MAX_CLOCK_RATE,
		    &hz);
		if (error != 0) {
			rpifreqFwClose(fw);
			return (error);
		}
	}
	device_printf(dev, "firmware route: %s\n", rpifreqFwRouteName(fw));
	return (0);
}

/* Safe after a partial open and when called twice. */
void
rpifreqFwClose(struct rpifreqFw *fw)
{

	if (fw->route == RPIFREQ_ROUTE_MAILBOX)
		rpifreqMboxClose(&fw->mbox);
	fw->route = RPIFREQ_ROUTE_NONE;
	fw->fwDev = NULL;
}
