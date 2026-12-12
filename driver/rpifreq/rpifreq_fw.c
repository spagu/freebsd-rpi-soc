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
 * The own client is used only when the caller allows it: the board
 * profile's default, or hw.rpifreq.mailbox when set (rpisocMboxClientOn).
 * The firmware writes its reply to the buffer's bus address, which the
 * profile's mailbox DMA window gives (rpifreq_mbox.c).  A wrong window
 * would let the firmware write into memory the kernel owns, so only a
 * profile whose window has run on its board turns the client on.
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

/*
 * A command string through tag GET_GENCMD_RESULT.  Only the own client
 * carries it: on the firmware route the get_throttled command belongs to
 * rpipower, which attaches there with the tree's firmware device, so the
 * sysctls are not duplicated.
 */
int
rpifreqFwGencmd(struct rpifreqFw *fw, const char *cmd,
    struct rpisocGencmdReply *rp)
{

	if (fw->route != RPIFREQ_ROUTE_MAILBOX)
		return (ENXIO);
	return (rpifreqMboxGencmd(&fw->mbox, cmd, rp));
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
rpifreqFwOpen(struct rpifreqFw *fw, device_t dev, bool mboxOn,
    uint64_t mboxBase, const struct rpisocDmaWindow *mboxDma)
{
	uint32_t hz;
	int error;

	memset(fw, 0, sizeof(*fw));
	if (!rpifreqFwTryFirmware(fw)) {
		if (!mboxOn) {
			device_printf(dev, "no firmware device and the own "
			    "mailbox client is off (hw.rpifreq.mailbox)\n");
			return (ENXIO);
		}
		error = rpifreqMboxOpen(&fw->mbox, mboxBase, mboxDma);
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
