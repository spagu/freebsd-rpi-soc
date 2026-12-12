/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The sysctls of rpiclk.
 *
 *	hw.rpiclk.allow_control		loader tunable, read only; 0 (default)
 *					makes every clock read only
 *	dev.rpiclk.N.board		the board profile's name
 *	dev.rpiclk.N.gp<unit>.source	read: osc, plla, pllc, plld, hdmi,
 *					testdebug0/1 or gnd; write osc or plld
 *	dev.rpiclk.N.gp<unit>.mash	0 to 3 stages
 *	dev.rpiclk.N.gp<unit>.rate	average output in Hz; writing sets
 *					DIVI and DIVF for the nearest rate
 *	dev.rpiclk.N.gp<unit>.enable	read: ENAB; write 0 or 1
 *	dev.rpiclk.N.gp<unit>.divi, .divf, .busy	read only
 *
 * Every read asks the registers, every write changes the registers and
 * nothing else: the registers are the state.  A write while the clock
 * runs stops it, sets it and starts it again.  The dynamic nodes live in
 * the module's own context, freed by rpiclkSysctlDetach() before the
 * softc goes.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include "rpiclk_var.h"

int rpiclkAllowControl = 0;

static SYSCTL_NODE(_hw, OID_AUTO, rpiclk, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "BCM2835 family general-purpose clocks GPCLK0-2");

SYSCTL_INT(_hw_rpiclk, OID_AUTO, allow_control, CTLFLAG_RDTUN,
    &rpiclkAllowControl, 0,
    "Allow changing the clocks (0: read only)");

/* The three clocks' fields a handler asks for. */
enum rpiclkField { F_SOURCE, F_MASH, F_RATE, F_ENABLE, F_DIVI, F_DIVF, F_BUSY };

static uint32_t
rpiclkSysctlSrcHz(struct rpiclkSoftc *sc, uint32_t src)
{

	return (rpiclkSrcHz(&sc->profile->gpclk, src));
}

/* The value of `field` of a clock as the registers hold it. */
static int
rpiclkSysctlGet(struct rpiclkUnitSc *u, enum rpiclkField field,
    uint32_t *value, const char **name)
{
	struct rpiclkSoftc *sc = u->sc;
	struct rpiclkCfg cfg;
	bool busy;
	int error;

	sx_xlock(&sc->lock);
	if (sc->detaching) {
		sx_xunlock(&sc->lock);
		return (ENXIO);
	}
	error = rpiclkHwRead(&sc->ops, u->unit, &cfg, &busy);
	sx_xunlock(&sc->lock);
	if (error != 0)
		return (error);
	switch (field) {
	case F_SOURCE:
		*name = rpiclkSrcName(cfg.src);
		*value = cfg.src;
		break;
	case F_MASH:
		*value = cfg.mash;
		break;
	case F_RATE:
		*value = rpiclkAvgHz(rpiclkSysctlSrcHz(sc, cfg.src), &cfg);
		break;
	case F_ENABLE:
		*value = cfg.enable ? 1 : 0;
		break;
	case F_DIVI:
		*value = cfg.divi;
		break;
	case F_DIVF:
		*value = cfg.divf;
		break;
	case F_BUSY:
		*value = busy ? 1 : 0;
		break;
	}
	return (0);
}

/* Set `field` of the clock to `value`, check, write.  Caller holds the lock. */
static int
rpiclkSysctlSet(struct rpiclkUnitSc *u, enum rpiclkField field,
    uint32_t value)
{
	struct rpiclkSoftc *sc = u->sc;
	struct rpiclkCfg cur, cfg;
	int error;

	error = rpiclkHwRead(&sc->ops, u->unit, &cur, NULL);
	if (error != 0)
		return (error);
	cfg = cur;
	switch (field) {
	case F_SOURCE:
		cfg.src = value;
		break;
	case F_MASH:
		cfg.mash = value;
		break;
	case F_ENABLE:
		if (value > 1)
			return (EINVAL);
		cfg.enable = value == 1;
		break;
	case F_RATE:
		error = rpiclkCalc(rpiclkSysctlSrcHz(sc, cfg.src), value,
		    &cfg);
		if (error != 0)
			return (error);
		break;
	default:
		return (EPERM);		/* divi, divf, busy: read only */
	}
	/* No change is never an error: enable=0 on a stopped unit on gnd. */
	if (!rpiclkNeedsRestore(true, &cur, &cfg))
		return (0);
	error = rpiclkCheckChange(rpiclkSysctlSrcHz(sc, cfg.src), &cfg);
	if (error != 0)
		return (error);
	/* Even a failed write may have changed the clock. */
	u->changed = true;
	return (rpiclkHwApply(&sc->ops, u->unit, &cfg));
}

static int
rpiclkSysctlWrite(struct rpiclkUnitSc *u, enum rpiclkField field,
    uint32_t value)
{
	struct rpiclkSoftc *sc = u->sc;
	int error;

	error = rpiclkCheckControl(rpiclkAllowControl, &u->found);
	if (error != 0)
		return (error);
	sx_xlock(&sc->lock);
	if (sc->detaching)
		error = ENXIO;
	else
		error = rpiclkSysctlSet(u, field, value);
	sx_xunlock(&sc->lock);
	return (error);
}

/* The handler of a number: arg1 is the unit, arg2 the field. */
static int
rpiclkSysctlNumber(SYSCTL_HANDLER_ARGS)
{
	uint32_t value = 0;
	const char *name;
	int error;

	error = rpiclkSysctlGet(arg1, arg2, &value, &name);
	if (error != 0)
		return (error);
	error = sysctl_handle_32(oidp, &value, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	return (rpiclkSysctlWrite(arg1, arg2, value));
}

static int
rpiclkSysctlSource(SYSCTL_HANDLER_ARGS)
{
	char buf[16];
	uint32_t src = 0;
	const char *name = "";
	int error;

	error = rpiclkSysctlGet(arg1, F_SOURCE, &src, &name);
	if (error != 0)
		return (error);
	strlcpy(buf, name, sizeof(buf));
	error = sysctl_handle_string(oidp, buf, sizeof(buf), req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	error = rpiclkSrcParse(buf, &src);
	if (error != 0)
		return (error);
	return (rpiclkSysctlWrite(arg1, F_SOURCE, src));
}

static int
rpiclkSysctlAddNumber(struct rpiclkSoftc *sc, struct sysctl_oid_list *list,
    struct rpiclkUnitSc *u, const char *name, enum rpiclkField field,
    bool writable, const char *descr)
{
	struct sysctl_oid *oid;

	/* SYSCTL_ADD_PROC checks its flags at compile time: one call each. */
	if (writable)
		oid = SYSCTL_ADD_PROC(&sc->ctx, list, OID_AUTO, name,
		    CTLTYPE_UINT | CTLFLAG_RW | CTLFLAG_MPSAFE, u, field,
		    rpiclkSysctlNumber, "IU", descr);
	else
		oid = SYSCTL_ADD_PROC(&sc->ctx, list, OID_AUTO, name,
		    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, u, field,
		    rpiclkSysctlNumber, "IU", descr);
	return (oid == NULL ? ENOMEM : 0);
}

static int
rpiclkSysctlAddUnit(struct rpiclkSoftc *sc, struct sysctl_oid_list *list,
    struct rpiclkUnitSc *u)
{
	struct sysctl_oid *node;
	struct sysctl_oid_list *ul;
	char name[8];
	int error;

	snprintf(name, sizeof(name), "gp%u", u->unit);
	node = SYSCTL_ADD_NODE(&sc->ctx, list, OID_AUTO, name,
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "General-purpose clock");
	if (node == NULL)
		return (ENOMEM);
	ul = SYSCTL_CHILDREN(node);
	if (SYSCTL_ADD_PROC(&sc->ctx, ul, OID_AUTO, "source",
	    CTLTYPE_STRING | CTLFLAG_RW | CTLFLAG_MPSAFE, u, 0,
	    rpiclkSysctlSource, "A", "Clock source (write osc or plld)") == NULL)
		return (ENOMEM);
	error = rpiclkSysctlAddNumber(sc, ul, u, "mash", F_MASH, true,
	    "MASH stages, 0 to 3");
	if (error == 0)
		error = rpiclkSysctlAddNumber(sc, ul, u, "rate", F_RATE, true,
		    "Average output rate in Hz (write: nearest rate)");
	if (error == 0)
		error = rpiclkSysctlAddNumber(sc, ul, u, "enable", F_ENABLE,
		    true, "1 when enabled (needs hw.rpiclk.allow_control=1)");
	if (error == 0)
		error = rpiclkSysctlAddNumber(sc, ul, u, "divi", F_DIVI,
		    false, "Integer part of the divisor");
	if (error == 0)
		error = rpiclkSysctlAddNumber(sc, ul, u, "divf", F_DIVF,
		    false, "Fractional part of the divisor, 1/4096");
	if (error == 0)
		error = rpiclkSysctlAddNumber(sc, ul, u, "busy", F_BUSY,
		    false, "1 while the clock generator runs");
	return (error);
}

int
rpiclkSysctlAttach(struct rpiclkSoftc *sc)
{
	struct sysctl_oid_list *list;
	int error, i;

	sysctl_ctx_init(&sc->ctx);
	sc->ctxInit = true;
	list = SYSCTL_CHILDREN(device_get_sysctl_tree(sc->dev));
	SYSCTL_ADD_STRING(&sc->ctx, list, OID_AUTO, "board", CTLFLAG_RD,
	    __DECONST(char *, sc->profile->name), 0, "Board profile");
	for (i = 0; i < RPICLK_UNITS; i++) {
		error = rpiclkSysctlAddUnit(sc, list, &sc->units[i]);
		if (error != 0)
			return (error);
	}
	return (0);
}

/* Mirror of rpiclkSysctlAttach(); safe after a failed one. */
int
rpiclkSysctlDetach(struct rpiclkSoftc *sc)
{
	int error;

	if (!sc->ctxInit)
		return (0);
	error = sysctl_ctx_free(&sc->ctx);
	if (error == 0)
		sc->ctxInit = false;
	return (error);
}
