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
 * soft_temp_limit.  The nodes, the cache and the answer parser are shared
 * with rpifreq's own-mailbox route (driver/common/rpisoc_fwq.c); this file
 * is the transport: the tree's bcm2835_firmware device.
 *
 * Only the fixed command RPISOC_GENCMD_THROTTLED is ever sent; no command
 * text is reachable from userland.  bcm2835_firmware_property() mallocs
 * the message, so the 1024-byte value buffer has no limit but the
 * allocator's [R: sys/arm/broadcom/bcm2835/bcm2835_firmware.c]; here it is
 * heap too, not stack.
 *
 * The attach-time read decides whether the nodes exist: a firmware that
 * does not answer the tag (the Pi 4 answers EIO [M, tools/vcprop]) gets
 * none, the module attaches without them, and bcm2835_mbox prints one tag
 * error line for that read.  A later failure is returned to the reader as
 * the errno.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <arm/broadcom/bcm2835/bcm2835_firmware.h>

#include "rpipower_var.h"
#include "rpisoc_gencmd.h"

static MALLOC_DEFINE(M_RPIPOWER_THR, "rpipowerthr", "rpipower get_throttled");

/* One request and its value buffer, on the heap: 1 KiB. */
struct rpipowerThrottledIo {
	uint32_t	val[RPISOC_GENCMD_VAL_WORDS];
};

/* One get_throttled exchange with the firmware device (rpisocFwqRun). */
static int
rpipowerThrottledRun(void *arg, const char *cmd, struct rpisocGencmdReply *rp)
{
	struct rpipowerSoftc *sc = arg;
	struct rpipowerThrottledIo *io;
	int error;

	io = malloc(sizeof(*io), M_RPIPOWER_THR, M_WAITOK | M_ZERO);
	if (rpisocGencmdValBuild(io->val, RPISOC_GENCMD_VAL_WORDS, cmd) == 0) {
		error = EINVAL;
		goto out;
	}
	error = bcm2835_firmware_property(sc->fwDev, RPISOC_GENCMD_TAG,
	    io->val, sizeof(io->val));
	if (error == 0)
		error = rpisocGencmdValDecode(io->val, sizeof(io->val), rp);
out:
	free(io, M_RPIPOWER_THR);
	return (error);
}

/*
 * Add the nodes to the module's ctx under list when the firmware answers
 * get_throttled.  Nothing to undo but the query: rpipowerSysctlDetach()
 * frees the ctx, rpipowerThrottledDetach() the query after it.
 */
void
rpipowerThrottledAttach(struct rpipowerSoftc *sc, struct sysctl_oid_list *list)
{
	int32_t bits;
	int error;

	sc->fwqBus.run = rpipowerThrottledRun;
	sc->fwqBus.arg = sc;
	sc->fwqBus.lock = &sc->lock;
	sc->fwqBus.closed = false;
	rpisocFwqInit(&sc->thrQuery, &sc->fwqBus, RPISOC_GENCMD_THROTTLED,
	    rpisocFwqParseThrottled, NULL, 1);
	sc->thrOn = true;
	error = rpisocFwqGet(&sc->thrQuery, &bits, 1);
	if (error != 0) {
		device_printf(sc->dev, "firmware has no get_throttled "
		    "(error %d), throttled sysctls not created\n", error);
		rpipowerThrottledDetach(sc);
		return;
	}
	rpisocFwqThrottledSysctl(&sc->ctx, list, &sc->thrQuery);
}

/* Mirror of rpipowerThrottledAttach(); after the ctx is freed. */
void
rpipowerThrottledDetach(struct rpipowerSoftc *sc)
{

	if (!sc->thrOn)
		return;
	rpisocFwqFree(&sc->thrQuery);
	sc->thrOn = false;
}
