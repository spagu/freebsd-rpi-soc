/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The sysctls of rpipower.
 *
 *	hw.rpipower.allow_control	loader tunable, read only; 0 (default)
 *					makes every domain read only
 *	dev.rpipower.N.board			the board profile's name
 *	dev.rpipower.N.domain.<name>.id		firmware device id
 *	dev.rpipower.N.domain.<name>.state	1 on, 0 off (asks the firmware)
 *	dev.rpipower.N.domain.<name>.enable	read: as state; write 0 or 1
 *	dev.rpipower.N.domain.<name>.settle_us	time the firmware says the
 *						power needs to be stable
 *	dev.rpipower.N.throttled.*		get_throttled flags, see
 *						rpipower_throttled.c
 *
 * The dynamic nodes live in the module's own context, freed (waiting for
 * running handlers) by rpipowerSysctlDetach() before the softc goes.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include "rpipower_var.h"

int rpipowerAllowControl = 0;

static SYSCTL_NODE(_hw, OID_AUTO, rpipower, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "Raspberry Pi power domains through the VideoCore firmware");

SYSCTL_INT(_hw_rpipower, OID_AUTO, allow_control, CTLFLAG_RDTUN,
    &rpipowerAllowControl, 0,
    "Allow switching power domains (0: read only)");

/* The state asked of the firmware, as 0 or 1.  Caller holds no lock. */
static int
rpipowerSysctlRead(struct rpipowerDomSc *d, int *value)
{
	struct rpipowerSoftc *sc = d->sc;
	bool on;
	int error;

	sx_xlock(&sc->lock);
	if (sc->detaching) {
		sx_xunlock(&sc->lock);
		return (ENXIO);
	}
	error = rpipowerFwGetState(sc->fwDev, d->dom->id, &on);
	sx_xunlock(&sc->lock);
	if (error == 0)
		*value = on ? 1 : 0;
	return (error);
}

static int
rpipowerSysctlState(SYSCTL_HANDLER_ARGS)
{
	int value, error;

	error = rpipowerSysctlRead(arg1, &value);
	if (error != 0)
		return (error);
	return (sysctl_handle_int(oidp, &value, 0, req));
}

/* Switch the domain to `on` unless it already is; remember the change. */
static int
rpipowerSysctlSwitch(struct rpipowerDomSc *d, bool on)
{
	struct rpipowerSoftc *sc = d->sc;
	bool now;
	int error;

	sx_xlock(&sc->lock);
	if (sc->detaching) {
		error = ENXIO;
	} else {
		error = rpipowerFwGetState(sc->fwDev, d->dom->id, &now);
		if (error == 0 && now != on) {
			error = rpipowerFwSetState(sc->fwDev, d->dom->id, on);
			/* Even a failed set may have changed the domain. */
			d->memo.changed = true;
		}
	}
	sx_xunlock(&sc->lock);
	return (error);
}

static int
rpipowerSysctlEnable(SYSCTL_HANDLER_ARGS)
{
	struct rpipowerDomSc *d = arg1;
	int value, error;

	error = rpipowerSysctlRead(d, &value);
	if (error != 0)
		return (error);
	error = sysctl_handle_int(oidp, &value, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	if (value != 0 && value != 1)
		return (EINVAL);
	error = rpipowerDomCheckSet(d->dom, rpipowerAllowControl, value == 1);
	if (error != 0)
		return (error);
	return (rpipowerSysctlSwitch(d, value == 1));
}

static int
rpipowerSysctlAddDomain(struct rpipowerSoftc *sc, struct sysctl_oid_list *list,
    struct rpipowerDomSc *d)
{
	struct sysctl_oid *node;
	struct sysctl_oid_list *dl;

	node = SYSCTL_ADD_NODE(&sc->ctx, list, OID_AUTO, d->dom->name,
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "Power domain");
	if (node == NULL)
		return (ENOMEM);
	dl = SYSCTL_CHILDREN(node);
	SYSCTL_ADD_UINT(&sc->ctx, dl, OID_AUTO, "id", CTLFLAG_RD,
	    __DECONST(uint32_t *, &d->dom->id), 0, "Firmware device id");
	SYSCTL_ADD_UINT(&sc->ctx, dl, OID_AUTO, "settle_us", CTLFLAG_RD,
	    &d->settleUs, 0, "Microseconds for the power to be stable");
	SYSCTL_ADD_PROC(&sc->ctx, dl, OID_AUTO, "state",
	    CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_MPSAFE, d, 0,
	    rpipowerSysctlState, "I", "1 if the domain is on");
	SYSCTL_ADD_PROC(&sc->ctx, dl, OID_AUTO, "enable",
	    CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_MPSAFE, d, 0,
	    rpipowerSysctlEnable, "I",
	    "Switch the domain (needs hw.rpipower.allow_control=1)");
	return (0);
}

int
rpipowerSysctlAttach(struct rpipowerSoftc *sc)
{
	struct sysctl_oid_list *list;
	struct sysctl_oid *node;
	size_t i;
	int error;

	sysctl_ctx_init(&sc->ctx);
	sc->ctxInit = true;
	list = SYSCTL_CHILDREN(device_get_sysctl_tree(sc->dev));
	SYSCTL_ADD_STRING(&sc->ctx, list, OID_AUTO, "board", CTLFLAG_RD,
	    __DECONST(char *, sc->board), 0, "Board profile");
	node = SYSCTL_ADD_NODE(&sc->ctx, list, OID_AUTO, "domain",
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "Power domains by name");
	if (node == NULL)
		return (ENOMEM);
	list = SYSCTL_CHILDREN(node);
	for (i = 0; i < sc->nDoms; i++) {
		error = rpipowerSysctlAddDomain(sc, list, &sc->doms[i]);
		if (error != 0)
			return (error);
	}
	rpipowerThrottledAttach(sc,
	    SYSCTL_CHILDREN(device_get_sysctl_tree(sc->dev)));
	return (0);
}

/* Mirror of rpipowerSysctlAttach(); safe after a failed one. */
int
rpipowerSysctlDetach(struct rpipowerSoftc *sc)
{
	int error;

	if (!sc->ctxInit)
		return (0);
	error = sysctl_ctx_free(&sc->ctx);
	if (error == 0)
		sc->ctxInit = false;
	return (error);
}
