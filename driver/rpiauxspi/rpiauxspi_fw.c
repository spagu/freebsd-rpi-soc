/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The system clock rate through the tree's firmware device
 * (bcm2835_firmware, GET_CLOCK_RATE).  Nothing is set: the module only
 * reads the rate its divider is computed from.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/sysctl.h>

#include <arm/broadcom/bcm2835/bcm2835_firmware.h>

#include "rpiauxspi_var.h"

int rpiauxspiCoreHz;

static SYSCTL_NODE(_hw, OID_AUTO, rpiauxspi, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "BCM2835 auxiliary SPI controllers");
SYSCTL_INT(_hw_rpiauxspi, OID_AUTO, coreHz, CTLFLAG_RWTUN, &rpiauxspiCoreHz,
    0, "System clock rate in Hz that the SPI divider assumes (0: ask the "
    "firmware)");

int
rpiauxspiFwClockHz(uint32_t id, uint32_t *hz)
{
	uint32_t val[2] = { id, 0 };
	devclass_t dc;
	device_t fw;
	int error;

	dc = devclass_find("bcm2835_firmware");
	if (dc == NULL)
		return (ENXIO);
	fw = devclass_get_device(dc, 0);
	if (fw == NULL || !device_is_attached(fw))
		return (ENXIO);
	error = bcm2835_firmware_property(fw,
	    BCM2835_FIRMWARE_TAG_GET_CLOCK_RATE, val, sizeof(val));
	if (error != 0)
		return (error);
	return (rpiauxspiClockParse(val, id, hz));
}

int
rpiauxspiSysHz(struct rpiauxspiSoftc *sc, bool mayAsk, uint32_t *hz)
{
	uint32_t rate;

	if (rpiauxspiCoreHz > 0) {
		sc->sysHz = (uint32_t)rpiauxspiCoreHz;
	} else if (mayAsk && rpiauxspiFwClockHz(sc->clockId, &rate) == 0) {
		sc->sysHz = rate;
	}
	if (sc->sysHz == 0)
		return (EIO);
	*hz = sc->sysHz;
	return (0);
}
