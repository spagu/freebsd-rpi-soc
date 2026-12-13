/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The kernel side of the mirror and of the I2C master: the clock, the
 * waits and the line callbacks the kernel-independent code calls, the
 * task that runs the mirror loop, and the entry points the sysctls use.
 *
 * The mirror loop spins on one CPU, bound to the last one and inside a
 * critical section, so the transfer it serves (a spigen write on another
 * CPU) sees the pull follow the output within a few microseconds [U: not
 * measured; the loop reports its own worst pass].  It checks the stop
 * flag every pass, so unload and the "stop" command end it at once.
 *
 * The pull registers are shared with the tree's gpio driver: a gpioctl or
 * a sysctl dev.gpio.0.pin.N change on the same word at the very moment of
 * a pull change can lose one of the two writes.  Nothing in this test
 * module serialises against that.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/sched.h>
#include <sys/smp.h>
#include <sys/taskqueue.h>
#include <sys/time.h>

#include "softwire.h"

/* >= 150 cycles of the GPIO block's clock; a microsecond is far above. */
static void
softwireWaitPull(void *arg)
{

	(void)arg;
	DELAY(1);
}

static void
softwireWaitHalf(void *arg)
{
	struct softwireSoftc *sc = arg;

	DELAY(sc->halfUs);
}

static void
softwireSclSet(void *arg, int level)
{
	struct softwireSoftc *sc = arg;

	critical_enter();	/* the pin is an output only briefly */
	softwireDrive(&sc->pull, sc->scl, level != 0);
	critical_exit();
}

static void
softwireSdaSet(void *arg, int level)
{
	struct softwireSoftc *sc = arg;

	softwirePullSet(&sc->pull, sc->sda,
	    level != 0 ? SOFTWIRE_PULL_UP : SOFTWIRE_PULL_DOWN);
}

static int
softwireSclGet(void *arg)
{
	struct softwireSoftc *sc = arg;

	return (softwireLevel(&sc->pull, sc->scl));
}

static int
softwireSdaGet(void *arg)
{
	struct softwireSoftc *sc = arg;

	return (softwireLevel(&sc->pull, sc->sda));
}

static uint64_t
softwireNow(void *arg)
{

	(void)arg;
	return ((uint64_t)sbttons(sbinuptime()));
}

static int
softwireStopped(void *arg)
{
	struct softwireSoftc *sc = arg;

	return (sc->stopReq);
}

/*
 * The destination follows the source: the starter may go on.  The critical
 * section starts here, after the mutex, which may not block inside one.
 */
static void
softwireReady(void *arg)
{
	struct softwireSoftc *sc = arg;

	mtx_lock(&sc->mtx);
	sc->state = SOFTWIRE_RUNNING;
	wakeup(&sc->state);
	mtx_unlock(&sc->mtx);
	critical_enter();	/* softwireMirrorTask() leaves it */
}

static void
softwireMirrorTask(void *arg, int pending)
{
	struct softwireSoftc *sc = arg;
	struct softwireMirrorStat stat;
	struct softwireClock clock = {
		softwireNow, softwireStopped, softwireReady, sc
	};
	struct thread *td = curthread;

	(void)pending;
	thread_lock(td);
	sched_bind(td, mp_maxid);
	thread_unlock(td);
	softwireMirrorRun(&sc->pull, sc->margs.src, sc->margs.dst,
	    (uint64_t)sc->margs.ms * 1000000, &clock, &stat);
	critical_exit();
	thread_lock(td);
	sched_unbind(td);
	thread_unlock(td);
	mtx_lock(&sc->mtx);
	sc->stat = stat;
	sc->state = SOFTWIRE_DONE;
	wakeup(&sc->state);
	mtx_unlock(&sc->mtx);
}

void
softwireRunInit(struct softwireSoftc *sc, const struct softwireBoard *board)
{

	TASK_INIT(&sc->task, 0, softwireMirrorTask, sc);
	softwirePullInit(&sc->pull, sc->gpio, board, softwireWaitPull, sc);
}

/* 0 when the pin may be pulled; the reason is logged otherwise. */
static int
softwirePinOk(struct softwireSoftc *sc, unsigned int pin)
{

	switch (softwirePinCheck(&sc->pull, pin)) {
	case SOFTWIRE_OK:
		return (0);
	case SOFTWIRE_E_OUTPUT:
		printf("softwire: GPIO%u is an output, not touched\n", pin);
		return (EBUSY);
	default:
		printf("softwire: GPIO%u is not on this board's allow-list\n",
		    pin);
		return (EINVAL);
	}
}

int
softwireMirrorStart(struct softwireSoftc *sc,
    const struct softwireMirrorArgs *a)
{
	int error;

	if (mp_ncpus < 2) {
		printf("softwire: the mirror needs a second CPU\n");
		return (ENODEV);
	}
	error = softwirePinOk(sc, a->src);
	if (error == 0)
		error = softwirePinOk(sc, a->dst);
	if (error != 0)
		return (error);
	mtx_lock(&sc->mtx);
	if (sc->state == SOFTWIRE_ARMING || sc->state == SOFTWIRE_RUNNING ||
	    sc->busy) {
		mtx_unlock(&sc->mtx);
		return (EBUSY);
	}
	sc->margs = *a;
	sc->stopReq = 0;
	sc->state = SOFTWIRE_ARMING;
	mtx_unlock(&sc->mtx);
	taskqueue_enqueue(sc->tq, &sc->task);
	mtx_lock(&sc->mtx);
	while (sc->state == SOFTWIRE_ARMING) {
		error = mtx_sleep(&sc->state, &sc->mtx, PCATCH, "swarm", 0);
		if (error != 0) {
			sc->stopReq = 1;
			break;
		}
	}
	mtx_unlock(&sc->mtx);
	return (error);
}

void
softwireMirrorStop(struct softwireSoftc *sc)
{

	mtx_lock(&sc->mtx);
	if (sc->state == SOFTWIRE_ARMING || sc->state == SOFTWIRE_RUNNING) {
		sc->stopReq = 1;
		while (sc->state == SOFTWIRE_ARMING ||
		    sc->state == SOFTWIRE_RUNNING)
			mtx_sleep(&sc->state, &sc->mtx, 0, "swstop", 0);
	}
	mtx_unlock(&sc->mtx);
}

void
softwireMirrorText(struct softwireSoftc *sc, char *buf, size_t len)
{
	struct softwireMirrorStat stat;
	enum softwireState state;
	struct softwireMirrorArgs args;
	int n;

	mtx_lock(&sc->mtx);
	state = sc->state;
	args = sc->margs;
	stat = sc->stat;
	mtx_unlock(&sc->mtx);
	switch (state) {
	case SOFTWIRE_IDLE:
		snprintf(buf, len, "state=idle");
		break;
	case SOFTWIRE_DONE:
		n = snprintf(buf, len, "state=done src=%u dst=%u ", args.src,
		    args.dst);
		if (n > 0 && (size_t)n < len)
			softwireMirrorFormat(&stat, buf + n, len - n);
		break;
	default:
		snprintf(buf, len, "state=running src=%u dst=%u ms=%u",
		    args.src, args.dst, args.ms);
		break;
	}
}

/*
 * One I2C transfer from the command text; the result string replaces the
 * one the sysctl shows.  Both pins are put on the pull-up first, which
 * is the idle state of the bus.
 */
int
softwireI2cExec(struct softwireSoftc *sc, const char *cmd)
{
	struct softwireLine line = {
		softwireSclSet, softwireSdaSet, softwireSclGet,
		softwireSdaGet, softwireWaitHalf, sc
	};
	struct softwireXfer x;
	char text[SOFTWIRE_TEXT_LEN];
	int error;

	if (softwireParseI2c(cmd, &x) != 0)
		return (EINVAL);
	error = softwirePinOk(sc, sc->sda);
	if (error == 0)
		error = softwirePinOk(sc, sc->scl);
	if (error != 0)
		return (error);
	mtx_lock(&sc->mtx);
	if (sc->state == SOFTWIRE_ARMING || sc->state == SOFTWIRE_RUNNING ||
	    sc->busy) {
		mtx_unlock(&sc->mtx);
		return (EBUSY);
	}
	sc->busy = 1;
	mtx_unlock(&sc->mtx);
	softwireI2cRun(&line, &x);
	softwireI2cFormat(&x, text, sizeof(text));
	mtx_lock(&sc->mtx);
	strlcpy(sc->i2cText, text, sizeof(sc->i2cText));
	sc->busy = 0;
	mtx_unlock(&sc->mtx);
	return (0);
}
