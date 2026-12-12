/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The own mailbox client: maps the registers, keeps a message buffer
 * the firmware can reach, and runs one exchange at a time.  The register
 * protocol is rpifreq_mbox_hw.c, the message format rpifreq_prop.c.
 *
 * The buffer holds the largest message, the firmware command string tag
 * (rpifreqMboxGencmd(), about 1 KiB), and is 16-byte aligned and inside the profile's mailbox DMA
 * window; the firmware is handed its bus address in that window (Pi 5:
 * the first GiB, at bus 0xc0000000, as the soc bus's dma-ranges in the
 * firmware's device tree say [M]).  The CPU caches are
 * written back and invalidated before the request and invalidated
 * after the reply; whether the firmware is coherent with them is
 * unknown [U: a wrong reply or a stale buffer would show as EIO from
 * the first exchange at attach].
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/lock.h>
#include <sys/sx.h>

#include <vm/vm.h>
#include <vm/pmap.h>

#include <machine/bus.h>
#include <machine/cpufunc.h>

#include "rpifreq_prop.h"
#include "rpifreq_var.h"
#include "rpisoc_detect.h"
#include "rpisoc_gencmd.h"

#define	RPIFREQ_MBOX_POLL_LIMIT	200000u		/* about 0.2 s at 1 us each */
/* Room for the largest message: the 1024-byte gencmd value buffer. */
#define	RPIFREQ_BUF_BYTES	(RPISOC_GENCMD_MSG_WORDS * sizeof(uint32_t))
#define	RPIFREQ_BUF_ALIGN	16

static MALLOC_DEFINE(M_RPIFREQ, "rpifreq", "rpifreq mailbox buffer");

static void
rpifreqMboxDelay(void *arg __unused, uint32_t us)
{

	DELAY(us);
}

int
rpifreqMboxOpen(struct rpifreqMbox *m, uint64_t base,
    const struct rpisocDmaWindow *dma)
{

	memset(m, 0, sizeof(*m));
	m->base = base;
	sx_init(&m->lock, "rpifreq mbox");
	m->lockInit = true;

	if (dma->size == 0) {
		rpifreqMboxClose(m);
		return (ENXIO);
	}
	m->buf = contigmalloc(RPIFREQ_BUF_BYTES, M_RPIFREQ, M_WAITOK | M_ZERO,
	    dma->cpuBase, dma->cpuBase + dma->size - 1, RPIFREQ_BUF_ALIGN, 0);
	if (m->buf == NULL ||
	    !rpisocDmaBusAddr(dma, vtophys(m->buf), RPIFREQ_BUF_BYTES,
	    &m->busAddr)) {
		rpifreqMboxClose(m);
		return (ENOMEM);
	}
	m->map = rpisocMap(base);
	if (m->map == NULL) {
		rpifreqMboxClose(m);
		return (ENOMEM);
	}
	m->hw.regs = m->map;
	m->hw.pollLimit = RPIFREQ_MBOX_POLL_LIMIT;
	m->hw.delayUs = rpifreqMboxDelay;
	return (0);
}

/* Safe after a partial open and when called twice. */
void
rpifreqMboxClose(struct rpifreqMbox *m)
{

	if (m->map != NULL) {
		rpisocUnmap(m->map, m->base);
		m->map = NULL;
	}
	m->hw.regs = NULL;
	if (m->buf != NULL) {
		contigfree(m->buf, RPIFREQ_BUF_BYTES, M_RPIFREQ);
		m->buf = NULL;
	}
	if (m->lockInit) {
		sx_destroy(&m->lock);
		m->lockInit = false;
	}
}

int
rpifreqMboxProperty(struct rpifreqMbox *m, uint32_t tag, uint32_t *val,
    uint32_t reqWords, uint32_t valWords, uint32_t respWords)
{
	size_t size;
	int error;

	sx_xlock(&m->lock);
	size = rpifreqPropBuild(m->buf, RPIFREQ_MSG_MAX_WORDS, tag, val,
	    reqWords, valWords);
	if (size == 0) {
		sx_xunlock(&m->lock);
		return (EINVAL);
	}
	cpu_dcache_wbinv_range(m->buf, size);
	error = rpifreqMboxCall(&m->hw, RPIFREQ_MBOX_CHAN_PROP, m->busAddr);
	cpu_dcache_inv_range(m->buf, size);
	if (error == 0)
		error = rpifreqPropParse(m->buf, RPIFREQ_MSG_MAX_WORDS, tag,
		    val, respWords);
	sx_xunlock(&m->lock);
	return (error);
}

/*
 * One command-string exchange.  The request is built in the DMA buffer and
 * the reply decoded from it into rp (the caller's, on its heap: it is over
 * 1 KiB), all under the client's lock, like rpifreqMboxProperty().
 */
int
rpifreqMboxGencmd(struct rpifreqMbox *m, const char *cmd,
    struct rpisocGencmdReply *rp)
{
	size_t size;
	int error;

	sx_xlock(&m->lock);
	size = rpisocGencmdMsgBuild(m->buf, RPISOC_GENCMD_MSG_WORDS, cmd);
	if (size == 0) {
		sx_xunlock(&m->lock);
		return (EINVAL);
	}
	cpu_dcache_wbinv_range(m->buf, size);
	error = rpifreqMboxCall(&m->hw, RPIFREQ_MBOX_CHAN_PROP, m->busAddr);
	cpu_dcache_inv_range(m->buf, size);
	if (error == 0)
		error = rpisocGencmdMsgDecode(m->buf, RPISOC_GENCMD_MSG_WORDS,
		    rp);
	sx_xunlock(&m->lock);
	return (error);
}
