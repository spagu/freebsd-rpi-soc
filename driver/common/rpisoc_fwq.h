/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Cached read-only firmware queries by command string, kernel side.  A
 * query owns one fixed command and a parser that turns the answer text into
 * a few signed numbers; the answer is cached for RPISOC_FWQ_TTL_MS, errors
 * too, so a sysctl read loop does not hammer the mailbox.  The module that
 * owns the transport (rpipower on the firmware device, rpifreq on its own
 * mailbox client) supplies the run callback; the sysctl nodes of
 * get_throttled live here so both show the same layout.
 *
 * Only the fixed command strings of the owner are ever sent; no text from
 * userland reaches the firmware.  The parsers are in rpisoc_gencmd.c (host
 * tests); this file is only the glue.
 */

#ifndef _RPISOC_FWQ_H_
#define	_RPISOC_FWQ_H_

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include "rpisoc_fwtext.h"
#include "rpisoc_gencmd.h"

#define	RPISOC_FWQ_TTL_MS	1000

/* One exchange: ask the firmware cmd, decode the reply into rp. */
typedef int rpisocFwqRun(void *arg, const char *cmd,
	    struct rpisocGencmdReply *rp);

/*
 * Turns the answer text into n numbers.  0, or an errno (the read then
 * returns EIO).  Supplied by the owner: rpisocFwqParseThrottled(), or a
 * parser of rpisoc_gencmd.c.
 */
typedef int rpisocFwqParse(void *arg, const char *text, int32_t *vals,
	    size_t n);

struct rpisocFwqBus;

struct rpisocFwq {
	struct rpisocFwqBus *bus;	/* the transport and its lock */
	const char	*cmd;		/* fixed command string */
	rpisocFwqParse	*parse;
	void		*parseArg;	/* first argument of parse */
	size_t		nVals;		/* entries of vals, set at init */
	int32_t		*vals;		/* the cached numbers */
	sbintime_t	stamp;		/* of the cached answer */
	int		error;		/* of the cached read */
	bool		valid;		/* an answer is cached */
};

/* The transport and the lock that serialises it, shared by a module's queries. */
struct rpisocFwqBus {
	rpisocFwqRun	*run;
	void		*arg;
	struct sx	*lock;
	bool		closed;		/* set under lock before the transport goes */
};

/* Allocate the zeroed vals of q (may sleep). */
void	rpisocFwqInit(struct rpisocFwq *q, struct rpisocFwqBus *bus,
	    const char *cmd, rpisocFwqParse *parse, void *parseArg,
	    size_t nVals);
void	rpisocFwqFree(struct rpisocFwq *q);

/*
 * Copy n (at most q->nVals) numbers to vals, asking the firmware first when
 * the cache is empty or older than the TTL.  Takes bus->lock and keeps it
 * over the exchange.  ENXIO when bus->closed; otherwise the errno of the
 * exchange or of the decode, EIO for a nonzero status word or an answer the
 * parser refuses.  Never panics on a bad answer.
 */
int	rpisocFwqGet(struct rpisocFwq *q, int32_t *vals, size_t n);

/* Parser of get_throttled: one number, the bits as int32_t. */
int	rpisocFwqParseThrottled(void *arg, const char *text, int32_t *vals,
	    size_t n);

/* Parser of measure_temp: one number, decikelvin. */
int	rpisocFwqParseTemp(void *arg, const char *text, int32_t *vals,
	    size_t n);

/*
 * Parser of pmic_read_adc against a fixed layout (arg is a struct
 * rpisocFwqAdc): vals[i] is the value of rails[i] in milli units.  EINVAL
 * when a rail of the layout is missing from the answer or changed its kind.
 */
struct rpisocFwqAdc {
	const struct rpisocAdcRail *rails;
	size_t	n;
};
int	rpisocFwqParseAdc(void *arg, const char *text, int32_t *vals,
	    size_t n);

/*
 * The get_throttled nodes (raw, now.<flag>, since_boot.<flag>) under list,
 * in ctx; q must be a query made with rpisocFwqParseThrottled.  Their
 * handlers use q until the ctx is freed.
 */
void	rpisocFwqThrottledSysctl(struct sysctl_ctx_list *ctx,
	    struct sysctl_oid_list *list, struct rpisocFwq *q);

#endif /* _RPISOC_FWQ_H_ */
