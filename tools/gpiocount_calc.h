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
	GPIOCOUNT_LOWRATE,	/* sampling too slow for the signal (sample mode) */
	GPIOCOUNT_GAPS,		/* too little gap-free time (sample mode) */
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

/*
 * Sample mode (gpiocount -s): the level of the pin is read in a tight
 * loop with GPIOGET, which returns the GPLEV bit whatever the pin's
 * function is [R: bcm2835_gpio.c, bcm_gpio_pin_get], so an output pin
 * on an alternate function can be measured without a wire.  Every sample
 * is one packed word: bit 31 the level, bits 0..30 the nanoseconds since
 * the sample before (the first sample: 0).  A transition is known only
 * to lie between two samples; its time is their midpoint.
 *
 * A scheduler pause or interrupt makes one interval between samples long,
 * and an interval longer than the shortest pulse can hide edges.  The
 * half-period h is taken from the data (median rising-to-rising interval
 * over two) and, when the caller knows the signal, from `expectHz`; the
 * smaller is used.  Then:
 *  - an interval longer than h / GPIOCOUNT_GAP_DIV is a hole: nothing
 *    across it is used, the samples between two holes are a window, and
 *    frequency and duty are computed per window and merged (edges and
 *    spans added), so a hole never joins two edges;
 *  - the mean interval over the whole run must not exceed
 *    h / GPIOCOUNT_PER_HALF, else the status is GPIOCOUNT_LOWRATE;
 *  - more than GPIOCOUNT_SHORTRUN_PCT percent of the complete runs of one
 *    level with fewer than GPIOCOUNT_RUN_MIN samples is GPIOCOUNT_LOWRATE
 *    too (a signal near half the sampling rate shows runs of one);
 *  - less than GPIOCOUNT_USABLE_MIN of the run inside windows is
 *    GPIOCOUNT_GAPS.
 * What this cannot see: without `expectHz`, a signal at or above half
 * the sampling rate can alias to a slow, regular one (for example a
 * signal a little above the sampling rate looks like a slow one with
 * long runs).  The caller that knows the expected frequency passes it,
 * and compares the result with it.
 */
#define	GPIOCOUNT_SAMPLE_HIGH	0x80000000u
#define	GPIOCOUNT_DELTA_MAX	0x7fffffffu	/* about 2.1 s, saturates */
#define	GPIOCOUNT_PER_HALF	8	/* mean samples per half-period, at least */
#define	GPIOCOUNT_GAP_DIV	3	/* hole: longer than half-period / this */
#define	GPIOCOUNT_RUN_MIN	2	/* samples in a complete run, at least */
#define	GPIOCOUNT_SHORTRUN_PCT	2	/* percent of runs allowed below that */
#define	GPIOCOUNT_USABLE_MIN	0.5	/* share of the run inside windows */

/* The packed word of one sample; the interval saturates at DELTA_MAX. */
uint32_t gpioCountSamplePack(int64_t deltaNs, bool state);

/* Nanoseconds as the 32.32 seconds the event maths uses. */
int64_t gpioCountNsToSbt(int64_t ns);

struct gpioCountSampleResult {
	struct gpioCountResult	base;	/* merged over the windows */
	size_t		samples;
	size_t		windows;	/* gap-free windows holding an edge */
	size_t		runs;		/* complete runs of one level */
	size_t		shortRuns;	/* of them, below GPIOCOUNT_RUN_MIN */
	double		durationSec;	/* first to last sample */
	double		usableSec;	/* inside windows */
	double		sampleRateHz;	/* samples per second, whole run */
	double		maxGapSec;	/* the longest interval, hole or not */
	double		halfSec;	/* half-period used; 0 when unknown */
	double		freqBoundPct;	/* worst-case frequency error */
	bool		haveBound;
};

/*
 * Measure `n` packed samples.  `expectHz` is the expected frequency or 0.
 * `ev` and `work` hold `cap` entries each; more transitions than that is
 * GPIOCOUNT_OVERRUN.  `work` is overwritten.  With `both` the duty keys
 * are computed, as in gpioCountCompute.
 */
void gpioCountSampleCompute(const uint32_t *samples, size_t n,
    double expectHz, bool both, struct gpioCountEvent *ev, int64_t *work,
    size_t cap, struct gpioCountSampleResult *out);

/* The one-line result of a sample run (key=value), as gpioCountFormat. */
int gpioCountFormatSample(char *buf, size_t len, unsigned pin,
    enum gpioCountEdge edge, const struct gpioCountSampleResult *r);

#endif /* _GPIOCOUNT_CALC_H_ */
