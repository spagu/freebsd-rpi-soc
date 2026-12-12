/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Arithmetic of tools/gpiocount: frequency, high and low time and duty
 * from the edge events gpioc(4) reports, option parsing, and the rule
 * that decides whether a pin may be measured.  No system calls and no
 * <sys/gpio.h>, so tests/test_gpiocount.c runs it on any host.
 *
 * Time base [R: sys/dev/gpio/gpioc.c, gpioc_interrupt_handler]: the
 * event time is sbinuptime(), time since boot as a 32.32 fixed point
 * count of seconds (sys/time.h, SBT_1S).  Frequency is computed from
 * the first and last rising event and their count, never from the wall
 * time of the run.
 */

#ifndef _GPIOCOUNT_CALC_H_
#define	_GPIOCOUNT_CALC_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* sbintime_t units in one second (SBT_1S). */
#define	GPIOCOUNT_SBT_PER_SEC	4294967296.0

/* Which edges the pin reports. */
enum gpioCountEdge {
	GPIOCOUNT_RISING,	/* rising edges only: frequency */
	GPIOCOUNT_BOTH,		/* both edges: frequency, high, low, duty */
};

/* One event as gpioc reports it: gp_time and gp_pinstate. */
struct gpioCountEvent {
	int64_t		time;
	bool		state;
};

enum gpioCountStatus {
	GPIOCOUNT_OK,		/* a valid measurement */
	GPIOCOUNT_NOEDGES,	/* no event at all */
	GPIOCOUNT_ONEEDGE,	/* fewer than two rising edges: no frequency */
	GPIOCOUNT_NOTIME,	/* rising edges, but no time between them */
	GPIOCOUNT_UNORDERED,	/* a timestamp earlier than the one before */
	GPIOCOUNT_OVERRUN,	/* events were lost: the measurement is void */
};

/* Mean, smallest and largest of a series; n == 0: nothing measured. */
struct gpioCountStat {
	size_t		n;
	double		mean;
	double		min;
	double		max;
};

struct gpioCountResult {
	enum gpioCountStatus	status;
	size_t		events;
	size_t		rising;
	size_t		falling;
	size_t		dropped;	/* equal states in a row, `both` only */
	bool		overrun;	/* the caller saw the fifo full */
	bool		haveFreq;
	double		spanSec;	/* first to last rising edge */
	double		freqHz;
	struct gpioCountStat	high;	/* seconds */
	struct gpioCountStat	low;	/* seconds */
	struct gpioCountStat	duty;	/* percent of a rising-to-rising period */
};

/*
 * Measure `n` events.  With `both` the events must alternate in state;
 * two in a row mean a lost event and count in `dropped`.  `overrun` is
 * the caller's own report that the gpioc fifo was full.  Any loss makes
 * the status GPIOCOUNT_OVERRUN, although the figures are still filled.
 */
void gpioCountCompute(const struct gpioCountEvent *ev, size_t n, bool both,
    bool overrun, struct gpioCountResult *out);

/* A one-word name for a status, for the tool's output. */
const char *gpioCountStatusName(enum gpioCountStatus status);

/*
 * Write the one-line result (key=value pairs) into buf; the return
 * value is that of snprintf(3).  The duty keys follow only with `both`.
 */
int gpioCountFormat(char *buf, size_t len, unsigned pin,
    enum gpioCountEdge edge, const struct gpioCountResult *r);

/* "rising" or "both" into *out; 0, or EINVAL. */
int gpioCountParseEdge(const char *text, enum gpioCountEdge *out);

/* A plain decimal in [min, max] into *out; 0, or EINVAL. */
int gpioCountParseUint(const char *text, unsigned long min,
    unsigned long max, unsigned long *out);

/* What the tool read about the pin; main() fills it from gpio(4) flags. */
struct gpioCountPinInfo {
	bool		input;		/* GPIO_PIN_INPUT */
	bool		output;		/* GPIO_PIN_OUTPUT */
	bool		intrAttached;	/* an edge interrupt is already set */
	bool		edgeCapable;	/* the pin has the wanted edge capability */
};

enum gpioCountVerdict {
	GPIOCOUNT_PIN_OK,
	GPIOCOUNT_PIN_NOEDGE,	/* no interrupt of the wanted edge */
	GPIOCOUNT_PIN_BUSY,	/* another descriptor holds an interrupt */
	GPIOCOUNT_PIN_ALT,	/* neither input nor output: alternate function */
	GPIOCOUNT_PIN_NOTINPUT,	/* an output, and -F was not given */
};

/*
 * May the pin be measured?  An output is accepted only with `force`
 * (its flags are written back at exit).  A pin on an alternate function
 * is never accepted: gpioc(4) cannot put the function back.
 */
enum gpioCountVerdict gpioCountPinCheck(const struct gpioCountPinInfo *pin,
    bool force);

/* The sentence for a verdict. */
const char *gpioCountVerdictText(enum gpioCountVerdict verdict);

#endif /* _GPIOCOUNT_CALC_H_ */
