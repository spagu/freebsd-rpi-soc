/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rpifreq: CPU frequency on the Raspberry Pi 5.  The Pi 5 boots through
 * ACPI, so the tree's bcm2835_cpufreq (which identifies the board from
 * the device tree root) never attaches and nothing provides
 * dev.cpu.0.freq.  This driver attaches to cpu0 on a board whose profile
 * has a mailbox, registers with cpufreq(4) and asks the VideoCore
 * firmware to set the ARM clock.
 *
 * The cpufreq(4) side is here, the firmware side in rpifreq_fw.c, the
 * level table in rpifreq_levels.c.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/cpu.h>
#include <sys/kernel.h>
#include <sys/module.h>

#include "cpufreq_if.h"

#include "rpifreq_prop.h"
#include "rpifreq_var.h"
#include "rpisoc_detect.h"

#define	RPIFREQ_NAME	"rpifreq"

/* Drivers that already provide cpufreq(4) levels on cpu0. */
static const char *const rpifreqOtherDrivers[] = {
	RPIFREQ_NAME, "bcm2835_cpufreq", "cpufreq_dt", "acpi_perf", NULL
};

static void
rpifreqIdentify(driver_t *driver, device_t parent)
{
	const struct rpisocProfile *profile;
	const char *const *name;

	if (device_get_unit(parent) != 0)
		return;
	profile = rpisocDetect();
	if (profile == NULL || profile->mboxBase == 0)
		return;
	for (name = rpifreqOtherDrivers; *name != NULL; name++)
		if (device_find_child(parent, *name, DEVICE_UNIT_ANY) != NULL)
			return;
	if (BUS_ADD_CHILD(parent, 0, RPIFREQ_NAME, DEVICE_UNIT_ANY) == NULL)
		device_printf(parent, "rpifreq: add child failed\n");
}

static int
rpifreqProbe(device_t dev)
{

	if (device_get_unit(dev) != 0)
		return (ENXIO);
	device_set_desc(dev, "CPU frequency (VideoCore firmware)");
	return (BUS_PROBE_DEFAULT);
}

/* Read min, max and the current rate; build the level table. */
static int
rpifreqReadLimits(struct rpifreqSoftc *sc)
{
	uint32_t minHz, maxHz, step;
	int error;

	error = rpifreqFwClockRate(&sc->fw, RPIFREQ_TAG_GET_CLOCK_RATE,
	    &sc->savedHz);
	if (error == 0)
		error = rpifreqFwClockRate(&sc->fw,
		    RPIFREQ_TAG_GET_MIN_CLOCK_RATE, &minHz);
	if (error == 0)
		error = rpifreqFwClockRate(&sc->fw,
		    RPIFREQ_TAG_GET_MAX_CLOCK_RATE, &maxHz);
	if (error != 0)
		return (error);

	sc->minMhz = rpifreqHzToMhz(minHz);
	sc->maxMhz = rpifreqHzToMhz(maxHz);
	step = rpifreqStepMhz;
	sc->nLevels = rpifreqLevels(sc->minMhz, sc->maxMhz, step,
	    sc->levels, nitems(sc->levels));
	if (sc->nLevels == 0 && step != RPIFREQ_STEP_DEFAULT) {
		device_printf(sc->dev, "step_mhz %u unusable, using %u\n",
		    step, RPIFREQ_STEP_DEFAULT);
		sc->nLevels = rpifreqLevels(sc->minMhz, sc->maxMhz,
		    RPIFREQ_STEP_DEFAULT, sc->levels, nitems(sc->levels));
	}
	return (sc->nLevels == 0 ? EINVAL : 0);
}

static int
rpifreqDetach(device_t dev)
{
	struct rpifreqSoftc *sc = device_get_softc(dev);
	uint32_t gotHz;
	bool wasRegistered;
	int error;

	/*
	 * Unregister first: it is the step that can fail before anything
	 * changed.  The measurement nodes only use the mailbox client, which
	 * stays open until they are gone.
	 */
	wasRegistered = sc->registered;
	if (wasRegistered) {
		error = cpufreq_unregister(dev);
		if (error != 0)
			return (error);
		sc->registered = false;
	}
	error = rpifreqGencmdDetach(sc);
	if (error != 0) {
		/* Put back what this call undid; nodes are still there. */
		if (wasRegistered)
			sc->registered = (cpufreq_register(dev) == 0);
		return (error);
	}
	/* Levels were reachable, so the rate may have changed. */
	if (wasRegistered && sc->fw.route != RPIFREQ_ROUTE_NONE &&
	    sc->savedHz != 0)
		(void)rpifreqFwSetClockRate(&sc->fw, sc->savedHz, &gotHz);
	rpifreqSysctlSetRoute("");
	rpifreqFwClose(&sc->fw);
	return (0);
}

static int
rpifreqAttach(device_t dev)
{
	struct rpifreqSoftc *sc = device_get_softc(dev);
	const struct rpisocProfile *profile;
	bool mboxOn;
	int error;

	sc->dev = dev;
	profile = rpisocDetect();
	if (profile == NULL || profile->mboxBase == 0)
		return (ENXIO);

	/* Show the client's resolved state in hw.rpifreq.mailbox. */
	mboxOn = rpisocMboxClientOn(profile, rpifreqMailboxAllowed);
	rpifreqMailboxAllowed = mboxOn ? 1 : 0;
	error = rpifreqFwOpen(&sc->fw, dev, mboxOn, profile->mboxBase,
	    &profile->mboxDma);
	if (error != 0)
		return (error);
	rpifreqSysctlSetRoute(rpifreqFwRouteName(&sc->fw));

	error = rpifreqReadLimits(sc);
	if (error == 0) {
		error = cpufreq_register(dev);
		sc->registered = (error == 0);
	}
	if (error != 0) {
		/* The rate was never changed; close what attach opened. */
		rpifreqDetach(dev);
		return (error);
	}
	rpifreqGencmdAttach(sc);
	device_printf(dev, "%u-%u MHz, %zu levels\n", sc->minMhz, sc->maxMhz,
	    sc->nLevels);
	return (0);
}

static int
rpifreqSet(device_t dev, const struct cf_setting *set)
{
	struct rpifreqSoftc *sc = device_get_softc(dev);
	uint32_t hz, gotHz;

	if (set == NULL || set->freq < (int)sc->minMhz ||
	    set->freq > (int)sc->maxMhz)
		return (EINVAL);
	hz = rpifreqMhzToHz((uint32_t)set->freq);
	if (hz == 0)
		return (EINVAL);
	return (rpifreqFwSetClockRate(&sc->fw, hz, &gotHz));
}

static int
rpifreqGet(device_t dev, struct cf_setting *set)
{
	struct rpifreqSoftc *sc = device_get_softc(dev);
	uint32_t hz;
	int error;

	if (set == NULL)
		return (EINVAL);
	error = rpifreqFwClockRate(&sc->fw, RPIFREQ_TAG_GET_CLOCK_RATE, &hz);
	if (error != 0)
		return (error);
	memset(set, CPUFREQ_VAL_UNKNOWN, sizeof(*set));
	set->freq = (int)rpifreqHzToMhz(hz);
	set->volts = CPUFREQ_VAL_UNKNOWN;
	set->power = CPUFREQ_VAL_UNKNOWN;
	set->lat = CPUFREQ_VAL_UNKNOWN;
	set->dev = dev;
	return (0);
}

static int
rpifreqSettings(device_t dev, struct cf_setting *sets, int *count)
{
	struct rpifreqSoftc *sc = device_get_softc(dev);
	size_t i;

	if (sets == NULL || count == NULL)
		return (EINVAL);
	if (*count < (int)sc->nLevels)
		return (E2BIG);
	memset(sets, CPUFREQ_VAL_UNKNOWN, sc->nLevels * sizeof(*sets));
	for (i = 0; i < sc->nLevels; i++) {
		sets[i].freq = (int)sc->levels[i];
		sets[i].volts = CPUFREQ_VAL_UNKNOWN;
		sets[i].power = CPUFREQ_VAL_UNKNOWN;
		sets[i].lat = CPUFREQ_VAL_UNKNOWN;
		sets[i].dev = dev;
	}
	*count = (int)sc->nLevels;
	return (0);
}

static int
rpifreqType(device_t dev __unused, int *type)
{

	if (type == NULL)
		return (EINVAL);
	*type = CPUFREQ_TYPE_ABSOLUTE;
	return (0);
}

static device_method_t rpifreqMethods[] = {
	DEVMETHOD(device_identify,	rpifreqIdentify),
	DEVMETHOD(device_probe,		rpifreqProbe),
	DEVMETHOD(device_attach,	rpifreqAttach),
	DEVMETHOD(device_detach,	rpifreqDetach),

	DEVMETHOD(cpufreq_drv_set,	rpifreqSet),
	DEVMETHOD(cpufreq_drv_get,	rpifreqGet),
	DEVMETHOD(cpufreq_drv_settings,	rpifreqSettings),
	DEVMETHOD(cpufreq_drv_type,	rpifreqType),

	DEVMETHOD_END
};

static driver_t rpifreqDriver = {
	RPIFREQ_NAME,
	rpifreqMethods,
	sizeof(struct rpifreqSoftc)
};

DRIVER_MODULE(rpifreq, cpu, rpifreqDriver, 0, 0);
MODULE_VERSION(rpifreq, 1);
