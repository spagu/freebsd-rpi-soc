/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * dev.rpipower.N.throttled: the firmware's get_throttled answer, read only.
 *
 *	raw			the answer as a number
 *	now.<flag>		0 or 1, bits 0 to 3
 *	since_boot.<flag>	0 or 1, bits 16 to 19
 * with <flag> one of under_voltage, arm_freq_capped, throttled,
 * soft_temp_limit.
 *
 * Only the fixed command RPISOC_GENCMD_THROTTLED is ever sent; no command
 * text is reachable from userland.  The command goes through the tree's
 * bcm2835_firmware device, whose bcm2835_firmware_property() mallocs the
 * message, so the 1024-byte value buffer has no limit but the allocator's
 * [R: sys/arm/broadcom/bcm2835/bcm2835_firmware.c]; here it is heap too, not
 * stack.  The value buffer layout is shared with tools/vcprop
 * (rpisoc_gencmd.h).
 *
 * The attach-time read decides whether the nodes exist: a firmware that
 * does not answer the tag (the Pi 4 answers EIO [M, tools/vcprop]) gets
 * none, the module attaches without them, and bcm2835_mbox prints one tag
 * error line for that read.  A later failure is returned to the reader as
 * the errno.  Reads are cached for RPIPOWER_THROTTLED_TTL_MS, errors too.
 *
 * [U] bcm2835_firmware_property() leaves the request length word of the tag
 * header at 0; the Pi 3 B answer with that word is not yet run through this
 * path (tools/vcprop sets it to 4 + text length + 1 [M]).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <sys/sysctl.h>
#include <sys/time.h>

#include <arm/broadcom/bcm2835/bcm2835_firmware.h>

#include "rpipower_var.h"
#include "rpisoc_gencmd.h"

#define	RPIPOWER_THROTTLED_TTL_MS	1000
#define	RPIPOWER_THROTTLED_RAW		(-1)	/* arg2: the whole word */

static MALLOC_DEFINE(M_RPIPOWER_THR, "rpipowerthr", "rpipower get_throttled");

/* One request and its reply, on the heap: about 2 KiB. */
struct rpipowerThrottledIo {
	uint32_t			val[RPISOC_GENCMD_VAL_WORDS];
	struct rpisocGencmdReply	reply;
};

static const struct {
	const char	*name;
	const char	*descr;
} rpipowerThrottledFlags[RPISOC_THROTTLED_FLAGS] = {
	{ "under_voltage", "Supply voltage below the firmware's limit" },
	{ "arm_freq_capped", "ARM frequency capped" },
	{ "throttled", "Throttled" },
	{ "soft_temp_limit", "Soft temperature limit reached" },
};

/* One get_throttled exchange with the firmware device. */
static int
rpipowerThrottledRead(struct rpipowerSoftc *sc, uint32_t *bits)
{
	struct rpipowerThrottledIo *io;
	int error;

	io = malloc(sizeof(*io), M_RPIPOWER_THR, M_WAITOK | M_ZERO);
	if (rpisocGencmdValBuild(io->val, RPISOC_GENCMD_VAL_WORDS,
	    RPISOC_GENCMD_THROTTLED) == 0) {
		error = EINVAL;
		goto out;
	}
	error = bcm2835_firmware_property(sc->fwDev, RPISOC_GENCMD_TAG,
	    io->val, sizeof(io->val));
	if (error == 0)
		error = rpisocGencmdValDecode(io->val, sizeof(io->val),
		    &io->reply);
	if (error == 0 && io->reply.status != 0)
		error = EIO;
	if (error == 0 && rpisocThrottledParse(io->reply.text, bits) != 0)
		error = EIO;
out:
	free(io, M_RPIPOWER_THR);
	return (error);
}

/* The cached bits, refreshed when older than the TTL; errors are cached too. */
static int
rpipowerThrottledGet(struct rpipowerSoftc *sc, uint32_t *bits)
{
	struct rpipowerThrottled *thr = &sc->thr;
	sbintime_t now;
	int error;

	sx_xlock(&sc->lock);
	if (sc->detaching) {
		sx_xunlock(&sc->lock);
		return (ENXIO);
	}
	now = getsbinuptime();
	if (!thr->valid ||
	    now - thr->stamp >= RPIPOWER_THROTTLED_TTL_MS * SBT_1MS) {
		thr->error = rpipowerThrottledRead(sc, &thr->bits);
		thr->stamp = now;
		thr->valid = true;
	}
	*bits = thr->bits;
	error = thr->error;
	sx_xunlock(&sc->lock);
	return (error);
}

static int
rpipowerThrottledHandler(SYSCTL_HANDLER_ARGS)
{
	struct rpipowerSoftc *sc = arg1;
	uint32_t bits, value;
	int error;

	error = rpipowerThrottledGet(sc, &bits);
	if (error != 0)
		return (error);
	value = arg2 == RPIPOWER_THROTTLED_RAW ? bits : (bits >> arg2) & 1;
	return (sysctl_handle_32(oidp, &value, 0, req));
}

/* The four flags of one half, under a node named for it. */
static void
rpipowerThrottledAddHalf(struct rpipowerSoftc *sc, struct sysctl_oid_list *list,
    const char *name, const char *descr, int shift)
{
	struct sysctl_oid *node;
	int i;

	node = SYSCTL_ADD_NODE(&sc->ctx, list, OID_AUTO, name,
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, descr);
	if (node == NULL)
		return;
	for (i = 0; i < RPISOC_THROTTLED_FLAGS; i++)
		SYSCTL_ADD_PROC(&sc->ctx, SYSCTL_CHILDREN(node), OID_AUTO,
		    rpipowerThrottledFlags[i].name,
		    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, shift + i,
		    rpipowerThrottledHandler, "IU",
		    rpipowerThrottledFlags[i].descr);
}

/*
 * Add the nodes to the module's ctx under list when the firmware answers
 * get_throttled.  Nothing to undo: rpipowerSysctlDetach() frees the ctx.
 */
void
rpipowerThrottledAttach(struct rpipowerSoftc *sc, struct sysctl_oid_list *list)
{
	struct sysctl_oid *node;
	uint32_t bits;
	int error;

	error = rpipowerThrottledRead(sc, &bits);
	if (error != 0) {
		device_printf(sc->dev, "firmware has no get_throttled "
		    "(error %d), throttled sysctls not created\n", error);
		return;
	}
	sc->thr.bits = bits;
	sc->thr.error = 0;
	sc->thr.stamp = getsbinuptime();
	sc->thr.valid = true;

	node = SYSCTL_ADD_NODE(&sc->ctx, list, OID_AUTO, "throttled",
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
	    "Firmware get_throttled flags, cached for 1 s");
	if (node == NULL)
		return;
	list = SYSCTL_CHILDREN(node);
	SYSCTL_ADD_PROC(&sc->ctx, list, OID_AUTO, "raw",
	    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, sc,
	    RPIPOWER_THROTTLED_RAW, rpipowerThrottledHandler, "IU",
	    "get_throttled value");
	rpipowerThrottledAddHalf(sc, list, "now", "Holds now (bits 0 to 3)",
	    RPISOC_THROTTLED_NOW_SHIFT);
	rpipowerThrottledAddHalf(sc, list, "since_boot",
	    "Happened since boot (bits 16 to 19)",
	    RPISOC_THROTTLED_SINCE_SHIFT);
}
