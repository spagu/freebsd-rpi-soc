/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Cached read-only firmware queries.  See rpisoc_fwq.h.
 *
 * The reply (over 1 KiB with its text) is on the heap for the time of one
 * exchange, never on the stack.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <sys/sysctl.h>
#include <sys/time.h>

#include "rpisoc_fwq.h"

#define	RPISOC_FWQ_RAW		(-1)	/* arg2: the whole throttled word */

static MALLOC_DEFINE(M_RPISOC_FWQ, "rpisocfwq", "rpisoc firmware queries");

void
rpisocFwqInit(struct rpisocFwq *q, struct rpisocFwqBus *bus, const char *cmd,
    rpisocFwqParse *parse, void *parseArg, size_t nVals)
{

	memset(q, 0, sizeof(*q));
	q->bus = bus;
	q->cmd = cmd;
	q->parse = parse;
	q->parseArg = parseArg;
	q->nVals = nVals;
	q->vals = mallocarray(nVals, sizeof(*q->vals), M_RPISOC_FWQ,
	    M_WAITOK | M_ZERO);
}

void
rpisocFwqFree(struct rpisocFwq *q)
{

	free(q->vals, M_RPISOC_FWQ);
	q->vals = NULL;
	q->nVals = 0;
	q->valid = false;
}

/* One exchange, parsed into q->vals.  The caller holds the bus lock. */
static int
rpisocFwqExchange(struct rpisocFwq *q)
{
	struct rpisocFwqBus *bus = q->bus;
	struct rpisocGencmdReply *rp;
	int error;

	rp = malloc(sizeof(*rp), M_RPISOC_FWQ, M_WAITOK | M_ZERO);
	error = bus->run(bus->arg, q->cmd, rp);
	if (error == 0 && rp->status != 0)
		error = EIO;
	if (error == 0 && q->parse(q->parseArg, rp->text, q->vals, q->nVals) != 0)
		error = EIO;
	free(rp, M_RPISOC_FWQ);
	return (error);
}

int
rpisocFwqGet(struct rpisocFwq *q, int32_t *vals, size_t n)
{
	struct rpisocFwqBus *bus = q->bus;
	sbintime_t now;
	int error;

	if (n > q->nVals)
		return (EINVAL);
	sx_xlock(bus->lock);
	if (bus->closed) {
		sx_xunlock(bus->lock);
		return (ENXIO);
	}
	now = getsbinuptime();
	if (!q->valid || now - q->stamp >= RPISOC_FWQ_TTL_MS * SBT_1MS) {
		q->error = rpisocFwqExchange(q);
		q->stamp = now;
		q->valid = true;
	}
	error = q->error;
	if (error == 0)
		memcpy(vals, q->vals, n * sizeof(*vals));
	sx_xunlock(bus->lock);
	return (error);
}

int
rpisocFwqParseThrottled(void *arg __unused, const char *text, int32_t *vals,
    size_t n)
{
	uint32_t bits;

	if (n < 1 || rpisocThrottledParse(text, &bits) != 0)
		return (EINVAL);
	vals[0] = (int32_t)bits;
	return (0);
}

int
rpisocFwqParseTemp(void *arg __unused, const char *text, int32_t *vals,
    size_t n)
{

	if (n < 1)
		return (EINVAL);
	return (rpisocTempParse(text, &vals[0]));
}

int
rpisocFwqParseAdc(void *arg, const char *text, int32_t *vals, size_t n)
{
	const struct rpisocFwqAdc *adc = arg;
	enum rpisocAdcKind kind;
	size_t i;

	if (n < adc->n)
		return (EINVAL);
	for (i = 0; i < adc->n; i++)
		if (rpisocAdcFind(text, adc->rails[i].name, &kind,
		    &vals[i]) != 0 || kind != adc->rails[i].kind)
			return (EINVAL);
	return (0);
}

static const struct {
	const char	*name;
	const char	*descr;
} rpisocFwqThrottledFlags[RPISOC_THROTTLED_FLAGS] = {
	{ "under_voltage", "Supply voltage below the firmware's limit" },
	{ "arm_freq_capped", "ARM frequency capped" },
	{ "throttled", "Throttled" },
	{ "soft_temp_limit", "Soft temperature limit reached" },
};

static int
rpisocFwqThrottledHandler(SYSCTL_HANDLER_ARGS)
{
	struct rpisocFwq *q = arg1;
	int32_t bits;
	uint32_t value;
	int error;

	error = rpisocFwqGet(q, &bits, 1);
	if (error != 0)
		return (error);
	value = arg2 == RPISOC_FWQ_RAW ? (uint32_t)bits :
	    ((uint32_t)bits >> arg2) & 1;
	return (sysctl_handle_32(oidp, &value, 0, req));
}

/* The four flags of one half, under a node named for it. */
static void
rpisocFwqThrottledHalf(struct sysctl_ctx_list *ctx,
    struct sysctl_oid_list *list, struct rpisocFwq *q,
    const char *name, const char *descr, int shift)
{
	struct sysctl_oid *node;
	int i;

	node = SYSCTL_ADD_NODE(ctx, list, OID_AUTO, name,
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, descr);
	if (node == NULL)
		return;
	for (i = 0; i < RPISOC_THROTTLED_FLAGS; i++)
		SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(node), OID_AUTO,
		    rpisocFwqThrottledFlags[i].name,
		    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, q,
		    shift + i, rpisocFwqThrottledHandler, "IU",
		    rpisocFwqThrottledFlags[i].descr);
}

void
rpisocFwqThrottledSysctl(struct sysctl_ctx_list *ctx,
    struct sysctl_oid_list *list, struct rpisocFwq *q)
{
	struct sysctl_oid *node;

	node = SYSCTL_ADD_NODE(ctx, list, OID_AUTO, "throttled",
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
	    "Firmware get_throttled flags, cached for 1 s");
	if (node == NULL)
		return;
	list = SYSCTL_CHILDREN(node);
	SYSCTL_ADD_PROC(ctx, list, OID_AUTO, "raw",
	    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, q, RPISOC_FWQ_RAW,
	    rpisocFwqThrottledHandler, "IU", "get_throttled value");
	rpisocFwqThrottledHalf(ctx, list, q, "now", "Holds now (bits 0 to 3)",
	    RPISOC_THROTTLED_NOW_SHIFT);
	rpisocFwqThrottledHalf(ctx, list, q, "since_boot",
	    "Happened since boot (bits 16 to 19)",
	    RPISOC_THROTTLED_SINCE_SHIFT);
}
