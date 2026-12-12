/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Read-only firmware measurements on the Pi 5 through the own mailbox
 * client, as sysctls of the device:
 *
 *	dev.rpifreq.N.throttled.*	as dev.rpipower.N.throttled.*
 *	dev.rpifreq.N.pmic.temperature	PMIC die temperature, decikelvin (IK)
 *	dev.rpifreq.N.pmic.volts.<rail>	rail voltage, millivolts
 *	dev.rpifreq.N.pmic.amps.<rail>	rail current, milliamperes
 *
 * and, from rpifreq_ident.c in the same context, dev.rpifreq.N.board.*.
 *
 * They live here because rpifreq owns the only mailbox client on a Pi 5
 * booted through ACPI; a second client on the same registers and a second
 * DMA buffer would race it.  Only the route "mailbox" has them: on the
 * route "firmware" rpipower serves get_throttled.
 *
 * Only three fixed command strings are ever sent, never text from userland,
 * and no set or write command.  The cache (1 s, errors too), the parsers
 * and the get_throttled nodes are driver/common (rpisoc_fwq.c,
 * rpisoc_fwtext.c).  A node exists only for a command the firmware
 * answered at attach; rails are named from that answer.  A later failing
 * read gives its errno to the reader.
 *
 * [U] The answers of `measure_temp pmic` and `pmic_read_adc` on a Pi 5
 * have not been read yet (see rpisoc_fwtext.h); if one does not parse, its
 * nodes are simply not created and the module logs one line.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include "rpifreq_var.h"

#define	RPIFREQ_CMD_TEMP	"measure_temp pmic"
#define	RPIFREQ_CMD_ADC		"pmic_read_adc"

static MALLOC_DEFINE(M_RPIFREQ_GC, "rpifreqgc", "rpifreq firmware measurements");

/* One exchange through the own client (rpisocFwqRun). */
static int
rpifreqGencmdRun(void *arg, const char *cmd, struct rpisocGencmdReply *rp)
{

	return (rpifreqFwGencmd(arg, cmd, rp));
}

static int
rpifreqGencmdTempHandler(SYSCTL_HANDLER_ARGS)
{
	struct rpifreqGencmd *gc = arg1;
	int32_t deciKelvin;
	int error;

	error = rpisocFwqGet(&gc->tempQuery, &deciKelvin, 1);
	if (error != 0)
		return (error);
	return (sysctl_handle_32(oidp, &deciKelvin, 0, req));
}

/* arg2 is the rail's index in the layout. */
static int
rpifreqGencmdRailHandler(SYSCTL_HANDLER_ARGS)
{
	struct rpifreqGencmd *gc = arg1;
	int32_t vals[RPISOC_ADC_RAILS_MAX];
	int error;

	error = rpisocFwqGet(&gc->adcQuery, vals, gc->layout.n);
	if (error != 0)
		return (error);
	return (sysctl_handle_32(oidp, &vals[arg2], 0, req));
}

/* One rail's node under volts or amps, named without its unit suffix. */
static void
rpifreqGencmdAddRail(struct rpifreqSoftc *sc, struct sysctl_oid_list *volts,
    struct sysctl_oid_list *amps, size_t i)
{
	const struct rpisocAdcRail *r = &sc->gc.rails[i];
	char base[RPISOC_ADC_NAME_MAX];
	bool isVolt = r->kind == RPISOC_ADC_VOLT;

	if (rpisocAdcBase(r->name, base, sizeof(base)) == 0)
		return;
	SYSCTL_ADD_PROC(&sc->gc.ctx, isVolt ? volts : amps, OID_AUTO, base,
	    CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_MPSAFE, &sc->gc, (int)i,
	    rpifreqGencmdRailHandler, "I",
	    isVolt ? "Rail voltage, millivolts" : "Rail current, milliamperes");
}

/* The nodes of what the firmware answered, in the module's gc.ctx. */
static void
rpifreqGencmdAddNodes(struct rpifreqSoftc *sc)
{
	struct sysctl_oid_list *list, *pmicList, *voltList, *ampList;
	struct sysctl_oid *pmic, *volts, *amps;
	size_t i;

	list = SYSCTL_CHILDREN(device_get_sysctl_tree(sc->dev));
	rpifreqIdentAttach(sc, &sc->gc.ctx, list);
	if (sc->gc.thrOn)
		rpisocFwqThrottledSysctl(&sc->gc.ctx, list,
		    &sc->gc.thrQuery);
	if (!sc->gc.tempOn && !sc->gc.adcOn)
		return;
	pmic = SYSCTL_ADD_NODE(&sc->gc.ctx, list, OID_AUTO, "pmic",
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
	    "PMIC measurements of the firmware, cached for 1 s");
	if (pmic == NULL)
		return;
	pmicList = SYSCTL_CHILDREN(pmic);
	if (sc->gc.tempOn)
		SYSCTL_ADD_PROC(&sc->gc.ctx, pmicList, OID_AUTO, "temperature",
		    CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_MPSAFE, &sc->gc, 0,
		    rpifreqGencmdTempHandler, "IK", "PMIC temperature");
	if (!sc->gc.adcOn)
		return;
	volts = SYSCTL_ADD_NODE(&sc->gc.ctx, pmicList, OID_AUTO, "volts",
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "Rail voltages, millivolts");
	amps = SYSCTL_ADD_NODE(&sc->gc.ctx, pmicList, OID_AUTO, "amps",
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "Rail currents, milliamperes");
	if (volts == NULL || amps == NULL)
		return;
	voltList = SYSCTL_CHILDREN(volts);
	ampList = SYSCTL_CHILDREN(amps);
	for (i = 0; i < sc->gc.layout.n; i++)
		rpifreqGencmdAddRail(sc, voltList, ampList, i);
}

/* The rails the firmware names, from one answer.  False: none usable. */
static bool
rpifreqGencmdScanRails(struct rpifreqSoftc *sc)
{
	struct rpifreqGencmd *gc = &sc->gc;
	struct rpisocGencmdReply *rp;
	size_t n = 0;
	int error;

	rp = malloc(sizeof(*rp), M_RPIFREQ_GC, M_WAITOK | M_ZERO);
	gc->rails = mallocarray(RPISOC_ADC_RAILS_MAX, sizeof(*gc->rails),
	    M_RPIFREQ_GC, M_WAITOK | M_ZERO);
	sx_xlock(&gc->lock);
	error = rpifreqFwGencmd(&sc->fw, RPIFREQ_CMD_ADC, rp);
	sx_xunlock(&gc->lock);
	if (error == 0 && rp->status != 0)
		error = EIO;
	if (error == 0)
		error = rpisocAdcParse(rp->text, gc->rails,
		    RPISOC_ADC_RAILS_MAX, &n);
	free(rp, M_RPIFREQ_GC);
	if (error != 0) {
		device_printf(sc->dev, "no usable %s answer (error %d), "
		    "pmic rails not created\n", RPIFREQ_CMD_ADC, error);
		free(gc->rails, M_RPIFREQ_GC);
		gc->rails = NULL;
		return (false);
	}
	gc->layout.rails = gc->rails;
	gc->layout.n = n;
	return (true);
}

/* Ask once, keep the query when the firmware answers; log when not. */
static bool
rpifreqGencmdTry(struct rpifreqSoftc *sc, struct rpisocFwq *q,
    const char *cmd, rpisocFwqParse *parse, void *arg, size_t nVals)
{
	int32_t vals[RPISOC_ADC_RAILS_MAX];
	int error;

	rpisocFwqInit(q, &sc->gc.bus, cmd, parse, arg, nVals);
	error = rpisocFwqGet(q, vals, nVals);
	if (error != 0) {
		device_printf(sc->dev, "firmware has no usable %s (error %d), "
		    "its sysctls not created\n", cmd, error);
		rpisocFwqFree(q);
		return (false);
	}
	return (true);
}

void
rpifreqGencmdAttach(struct rpifreqSoftc *sc)
{
	struct rpifreqGencmd *gc = &sc->gc;

	if (sc->fw.route != RPIFREQ_ROUTE_MAILBOX)
		return;
	sx_init(&gc->lock, "rpifreq gencmd");
	gc->lockInit = true;
	gc->bus.run = rpifreqGencmdRun;
	gc->bus.arg = &sc->fw;
	gc->bus.lock = &gc->lock;
	gc->bus.closed = false;
	sysctl_ctx_init(&gc->ctx);
	gc->ctxInit = true;

	gc->thrOn = rpifreqGencmdTry(sc, &gc->thrQuery, RPISOC_GENCMD_THROTTLED,
	    rpisocFwqParseThrottled, NULL, 1);
	gc->tempOn = rpifreqGencmdTry(sc, &gc->tempQuery, RPIFREQ_CMD_TEMP,
	    rpisocFwqParseTemp, NULL, 1);
	if (rpifreqGencmdScanRails(sc))
		gc->adcOn = rpifreqGencmdTry(sc, &gc->adcQuery,
		    RPIFREQ_CMD_ADC, rpisocFwqParseAdc, &gc->layout,
		    gc->layout.n);
	rpifreqGencmdAddNodes(sc);
}

/*
 * Mirror of rpifreqGencmdAttach(): the nodes first, so no handler runs
 * after this, then the queries, the layout and the lock.  Called before
 * the mailbox client closes.  Safe when attach did not get here.
 */
int
rpifreqGencmdDetach(struct rpifreqSoftc *sc)
{
	struct rpifreqGencmd *gc = &sc->gc;
	int error;

	if (!gc->lockInit)
		return (0);
	sx_xlock(&gc->lock);
	gc->bus.closed = true;
	sx_xunlock(&gc->lock);
	if (gc->ctxInit) {
		error = sysctl_ctx_free(&gc->ctx);
		if (error != 0) {
			sx_xlock(&gc->lock);
			gc->bus.closed = false;
			sx_xunlock(&gc->lock);
			return (error);
		}
		gc->ctxInit = false;
	}
	if (gc->adcOn)
		rpisocFwqFree(&gc->adcQuery);
	if (gc->tempOn)
		rpisocFwqFree(&gc->tempQuery);
	if (gc->thrOn)
		rpisocFwqFree(&gc->thrQuery);
	gc->adcOn = gc->tempOn = gc->thrOn = false;
	free(gc->rails, M_RPIFREQ_GC);
	gc->rails = NULL;
	sx_destroy(&gc->lock);
	gc->lockInit = false;
	return (0);
}
