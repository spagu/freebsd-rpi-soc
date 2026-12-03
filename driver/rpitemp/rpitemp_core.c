/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The sensor instance: start, stop and one reading.  What provides the
 * register (mapped memory on the Pi 5, the AVS monitor's syscon or a
 * bus resource on the device tree boards) is the caller's.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <machine/atomic.h>

#include <dev/ofw/openfirm.h>

#include "rpitemp_var.h"

struct rpitempSoftc rpitemp;

#define	RPITEMP_COEFF_NODE	"/thermal-zones/cpu-thermal"

/*
 * The board's own coefficients, when the board is described by a device
 * tree.  The Pi 5 has none here (it starts through ACPI) and its
 * profile's numbers are used.
 */
static enum rpitempCoeffSource
rpitempFindCoeff(const struct rpisocProfile *profile, struct rpitempCoeff *out)
{
	uint32_t cells[2];
	phandle_t node;
	ssize_t len;

	if (profile->temp.base != 0)
		return (rpitempChooseCoeff(&profile->temp, NULL, -1, out));
	node = OF_finddevice(RPITEMP_COEFF_NODE);
	if (node == -1)
		return (rpitempChooseCoeff(&profile->temp, NULL, -1, out));
	len = OF_getproplen(node, "coefficients");
	if (len != RPITEMP_COEFF_BYTES ||
	    OF_getencprop(node, "coefficients", cells, sizeof(cells)) !=
	    RPITEMP_COEFF_BYTES)
		return (rpitempChooseCoeff(&profile->temp, NULL, -1, out));
	return (rpitempChooseCoeff(&profile->temp, cells, (int)len, out));
}

int
rpitempStart(const struct rpisocProfile *profile, rpitempReadFn *readFn,
    void *readCtx)
{
	struct rpitempSoftc *sc = &rpitemp;
	int error;

	if (atomic_cmpset_int(&sc->active, 0, 1) == 0)
		return (EBUSY);

	mtx_init(&sc->mtx, "rpitemp", NULL, MTX_DEF);
	sc->profile = profile;
	sc->readReg = readFn;
	sc->readCtx = readCtx;
	sc->raw = 0;
	sc->invalid = 0;
	sc->coeffSource = rpitempFindCoeff(profile, &sc->coeff);

	error = rpitempSysctlAttach(sc);
	if (error != 0) {
		(void)rpitempSysctlDetach(sc);
		mtx_destroy(&sc->mtx);
		atomic_store_rel_int(&sc->active, 0);
		return (error);
	}
	printf("rpitemp: %s, coefficients %d, %d from %s\n", profile->name,
	    sc->coeff.slope, sc->coeff.offset,
	    sc->coeffSource == RPITEMP_COEFF_DT ? "the device tree" :
	    "the board profile");
	return (0);
}

int
rpitempStop(void)
{
	struct rpitempSoftc *sc = &rpitemp;
	int error;

	if (sc->active == 0)
		return (0);
	error = rpitempSysctlDetach(sc);
	if (error != 0)
		return (error);
	mtx_destroy(&sc->mtx);
	atomic_store_rel_int(&sc->active, 0);
	return (0);
}

int
rpitempQuery(int *deciKelvin)
{
	struct rpitempSoftc *sc = &rpitemp;
	enum rpitempReading reading;
	int32_t milliC = 0;

	mtx_lock(&sc->mtx);
	sc->raw = sc->readReg(sc->readCtx, sc->profile->temp.reg);
	reading = rpitempRawToMilliC(&sc->profile->temp, &sc->coeff, sc->raw,
	    &milliC);
	if (reading != RPITEMP_OK)
		sc->invalid++;
	mtx_unlock(&sc->mtx);

	if (reading != RPITEMP_OK)
		return (EIO);
	*deciKelvin = rpitempMilliCToDeciKelvin(milliC);
	return (0);
}
