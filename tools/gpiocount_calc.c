/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Arithmetic of tools/gpiocount; see gpiocount_calc.h. */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gpiocount_calc.h"

/* Seconds between two ordered timestamps; the unsigned difference cannot overflow. */
static double
spanSeconds(int64_t from, int64_t to)
{

	return ((double)((uint64_t)to - (uint64_t)from) /
	    GPIOCOUNT_SBT_PER_SEC);
}

static void
statAdd(struct gpioCountStat *s, double value)
{

	if (s->n == 0 || value < s->min)
		s->min = value;
	if (s->n == 0 || value > s->max)
		s->max = value;
	s->mean += value;
	s->n++;
}

static void
statDone(struct gpioCountStat *s)
{

	if (s->n > 0)
		s->mean /= (double)s->n;
}

/* True when a timestamp is earlier than the one before it. */
static bool
isUnordered(const struct gpioCountEvent *ev, size_t n)
{
	size_t i;

	for (i = 1; i < n; i++)
		if (ev[i].time < ev[i - 1].time)
			return (true);
	return (false);
}

/* Count the edges, find the first and last rising one. */
static void
countEdges(const struct gpioCountEvent *ev, size_t n,
    struct gpioCountResult *out, int64_t *firstRise, int64_t *lastRise)
{
	size_t i;

	for (i = 0; i < n; i++) {
		if (!ev[i].state) {
			out->falling++;
			continue;
		}
		if (out->rising == 0)
			*firstRise = ev[i].time;
		*lastRise = ev[i].time;
		out->rising++;
	}
}

/* High and low times from neighbours in the opposite state; equal states are lost events. */
static void
timeAdjacent(const struct gpioCountEvent *ev, size_t n,
    struct gpioCountResult *out)
{
	size_t i;

	for (i = 1; i < n; i++) {
		if (ev[i].state == ev[i - 1].state) {
			out->dropped++;
			continue;
		}
		statAdd(ev[i - 1].state ? &out->high : &out->low,
		    spanSeconds(ev[i - 1].time, ev[i].time));
	}
}

/* Duty of every full cycle: rising, falling, rising. */
static void
dutyCycles(const struct gpioCountEvent *ev, size_t n,
    struct gpioCountResult *out)
{
	double period;
	size_t i;

	for (i = 0; i + 2 < n; i++) {
		if (!ev[i].state || ev[i + 1].state || !ev[i + 2].state)
			continue;
		period = spanSeconds(ev[i].time, ev[i + 2].time);
		if (period > 0)
			statAdd(&out->duty, spanSeconds(ev[i].time,
			    ev[i + 1].time) / period * 100.0);
	}
}

/* The status for the counts, most serious reason first. */
static enum gpioCountStatus
pickStatus(const struct gpioCountResult *r)
{

	if (r->dropped > 0 || r->overrun)
		return (GPIOCOUNT_OVERRUN);
	if (r->events == 0)
		return (GPIOCOUNT_NOEDGES);
	if (r->rising < 2)
		return (GPIOCOUNT_ONEEDGE);
	if (!r->haveFreq)
		return (GPIOCOUNT_NOTIME);
	return (GPIOCOUNT_OK);
}

void
gpioCountCompute(const struct gpioCountEvent *ev, size_t n, bool both,
    bool overrun, struct gpioCountResult *out)
{
	int64_t firstRise = 0, lastRise = 0;

	memset(out, 0, sizeof(*out));
	out->events = n;
	out->overrun = overrun;
	if (isUnordered(ev, n)) {
		out->status = GPIOCOUNT_UNORDERED;
		return;
	}
	countEdges(ev, n, out, &firstRise, &lastRise);
	if (out->rising >= 2) {
		out->spanSec = spanSeconds(firstRise, lastRise);
		if (out->spanSec > 0) {
			out->haveFreq = true;
			out->freqHz = (double)(out->rising - 1) / out->spanSec;
		}
	}
	if (both) {
		timeAdjacent(ev, n, out);
		dutyCycles(ev, n, out);
		statDone(&out->high);
		statDone(&out->low);
		statDone(&out->duty);
	}
	out->status = pickStatus(out);
}

const char *
gpioCountStatusName(enum gpioCountStatus status)
{

	switch (status) {
	case GPIOCOUNT_OK:
		return ("ok");
	case GPIOCOUNT_NOEDGES:
		return ("noEdges");
	case GPIOCOUNT_ONEEDGE:
		return ("oneEdge");
	case GPIOCOUNT_NOTIME:
		return ("noTime");
	case GPIOCOUNT_UNORDERED:
		return ("unordered");
	case GPIOCOUNT_OVERRUN:
		return ("overrun");
	case GPIOCOUNT_LOWRATE:
		return ("lowRate");
	case GPIOCOUNT_GAPS:
		return ("gaps");
	}
	return ("unknown");
}

/* " nameMeanUnit=.. nameMinUnit=.. nameMaxUnit=.." of a series, "na" without data. */
static void
formatStat(char *buf, size_t len, const char *name, const char *unit,
    const struct gpioCountStat *s, double scale)
{
	char mean[32] = "na", min[32] = "na", max[32] = "na";

	if (s->n > 0) {
		snprintf(mean, sizeof(mean), "%.3f", s->mean * scale);
		snprintf(min, sizeof(min), "%.3f", s->min * scale);
		snprintf(max, sizeof(max), "%.3f", s->max * scale);
	}
	snprintf(buf, len, " %sMean%s=%s %sMin%s=%s %sMax%s=%s", name, unit,
	    mean, name, unit, min, name, unit, max);
}

/*
 * "events=.. rising=.. falling=.. spanS=.. freqHz=..<bound> dropped=.." and
 * the timing keys with `both`; `bound` is text put after the frequency.
 */
static int
formatBody(char *buf, size_t len, enum gpioCountEdge edge,
    const struct gpioCountResult *r, const char *bound)
{
	char freq[32] = "na", high[128] = "", low[128] = "", duty[128] = "";

	if (r->haveFreq)
		snprintf(freq, sizeof(freq), "%.3f", r->freqHz);
	if (edge == GPIOCOUNT_BOTH) {
		formatStat(high, sizeof(high), "high", "Us", &r->high, 1e6);
		formatStat(low, sizeof(low), "low", "Us", &r->low, 1e6);
		formatStat(duty, sizeof(duty), "duty", "Pct", &r->duty, 1.0);
	}
	return (snprintf(buf, len, "events=%zu rising=%zu falling=%zu "
	    "spanS=%.6f freqHz=%s%s dropped=%zu%s%s%s", r->events, r->rising,
	    r->falling, r->spanSec, freq, bound, r->dropped, high, low, duty));
}

int
gpioCountFormat(char *buf, size_t len, unsigned pin, enum gpioCountEdge edge,
    const struct gpioCountResult *r)
{
	char body[448];

	formatBody(body, sizeof(body), edge, r, "");
	return (snprintf(buf, len, "gpiocount pin=%u edge=%s status=%s %s", pin,
	    edge == GPIOCOUNT_BOTH ? "both" : "rising",
	    gpioCountStatusName(r->status), body));
}

int
gpioCountParseEdge(const char *text, enum gpioCountEdge *out)
{

	if (strcmp(text, "rising") == 0)
		*out = GPIOCOUNT_RISING;
	else if (strcmp(text, "both") == 0)
		*out = GPIOCOUNT_BOTH;
	else
		return (EINVAL);
	return (0);
}

int
gpioCountParseUint(const char *text, unsigned long min, unsigned long max,
    unsigned long *out)
{
	unsigned long value;
	char *end;

	if (text[0] < '0' || text[0] > '9')
		return (EINVAL);
	errno = 0;
	value = strtoul(text, &end, 10);
	if (errno != 0 || *end != '\0' || value < min || value > max)
		return (EINVAL);
	*out = value;
	return (0);
}

enum gpioCountVerdict
gpioCountPinCheck(const struct gpioCountPinInfo *pin, bool force)
{

	if (!pin->edgeCapable)
		return (GPIOCOUNT_PIN_NOEDGE);
	if (pin->intrAttached)
		return (GPIOCOUNT_PIN_BUSY);
	if (!pin->input && !pin->output)
		return (GPIOCOUNT_PIN_ALT);
	if (!pin->input && !force)
		return (GPIOCOUNT_PIN_NOTINPUT);
	return (GPIOCOUNT_PIN_OK);
}

const char *
gpioCountVerdictText(enum gpioCountVerdict verdict)
{

	switch (verdict) {
	case GPIOCOUNT_PIN_OK:
		return ("the pin is an input without an interrupt");
	case GPIOCOUNT_PIN_NOEDGE:
		return ("the pin cannot raise that edge interrupt");
	case GPIOCOUNT_PIN_BUSY:
		return ("another descriptor already holds an interrupt on "
		    "the pin");
	case GPIOCOUNT_PIN_ALT:
		return ("the pin is neither input nor output (an alternate "
		    "function?); gpioc(4) cannot put that back");
	case GPIOCOUNT_PIN_NOTINPUT:
		return ("the pin is not an input (use -F to measure an "
		    "output; its flags are written back at exit)");
	}
	return ("unknown");
}

/* --- sample mode ----------------------------------------------------- */

uint32_t
gpioCountSamplePack(int64_t deltaNs, bool state)
{

	if (deltaNs < 0)
		deltaNs = 0;
	if (deltaNs > (int64_t)GPIOCOUNT_DELTA_MAX)
		deltaNs = GPIOCOUNT_DELTA_MAX;
	return ((state ? GPIOCOUNT_SAMPLE_HIGH : 0) | (uint32_t)deltaNs);
}

int64_t
gpioCountNsToSbt(int64_t ns)
{
	uint64_t sec = (uint64_t)ns / 1000000000u;
	uint64_t rem = (uint64_t)ns % 1000000000u;

	return ((int64_t)((sec << 32) + (rem << 32) / 1000000000u));
}

static bool
sampleState(uint32_t sample)
{

	return ((sample & GPIOCOUNT_SAMPLE_HIGH) != 0);
}

static int64_t
sampleDelta(uint32_t sample)
{

	return ((int64_t)(sample & GPIOCOUNT_DELTA_MAX));
}

static int
compareNs(const void *a, const void *b)
{
	int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;

	return ((x > y) - (x < y));
}

/* Duration, longest interval and rate of the whole run. */
static void
sampleTotals(const uint32_t *s, size_t n, struct gpioCountSampleResult *out)
{
	int64_t total = 0, longest = 0, d;
	size_t i;

	for (i = 1; i < n; i++) {
		d = sampleDelta(s[i]);
		total += d;
		if (d > longest)
			longest = d;
	}
	out->durationSec = (double)total / 1e9;
	out->maxGapSec = (double)longest / 1e9;
	if (total > 0)
		out->sampleRateHz = (double)(n - 1) / out->durationSec;
}

/* Midpoint times (ns) of the level changes into work[]; false when `cap` is too small. */
static bool
sampleTransitions(const uint32_t *s, size_t n, int64_t *work, size_t cap,
    size_t *count)
{
	int64_t t = 0, d;
	size_t i, k = 0;

	for (i = 1; i < n; i++) {
		d = sampleDelta(s[i]);
		if (sampleState(s[i]) != sampleState(s[i - 1])) {
			if (k == cap)
				return (false);
			work[k++] = t + d / 2;
		}
		t += d;
	}
	*count = k;
	return (true);
}

/*
 * The half-period in seconds: the smaller of the one `expectHz` implies
 * and the median of the transition-to-transition-plus-two intervals
 * (a full period); 0 when neither exists.  Destroys work[].
 */
static double
sampleHalfPeriod(int64_t *work, size_t transitions, double expectHz)
{
	double half = 0, measured;
	size_t i, m;

	if (expectHz > 0)
		half = 0.5 / expectHz;
	if (transitions < 3)
		return (half);
	m = transitions - 2;
	for (i = 0; i < m; i++)
		work[i] = work[i + 2] - work[i];
	qsort(work, m, sizeof(work[0]), compareNs);
	measured = (double)work[m / 2] / 2e9;
	if (measured > 0 && (half == 0 || measured < half))
		half = measured;
	return (half);
}

static void
statMerge(struct gpioCountStat *to, const struct gpioCountStat *from)
{

	if (from->n == 0)
		return;
	if (to->n == 0 || from->min < to->min)
		to->min = from->min;
	if (to->n == 0 || from->max > to->max)
		to->max = from->max;
	to->mean = (to->mean * (double)to->n + from->mean * (double)from->n) /
	    (double)(to->n + from->n);
	to->n += from->n;
}

/* What the windows add up to. */
struct windowSum {
	struct gpioCountResult	sum;
	size_t			edges;	/* rising edges minus one, per window */
	double			spanSec;
	double			boundSec;
};

/* The finished window `ev[0..wn)`: compute it and add it to `acc`. */
static void
windowFlush(struct windowSum *acc, const struct gpioCountEvent *ev, size_t wn,
    bool both, double maxDeltaSec, struct gpioCountSampleResult *out)
{
	struct gpioCountResult w;

	if (wn == 0)
		return;
	gpioCountCompute(ev, wn, both, false, &w);
	out->windows++;
	acc->sum.events += w.events;
	acc->sum.rising += w.rising;
	acc->sum.falling += w.falling;
	acc->sum.dropped += w.dropped;
	if (w.haveFreq) {
		acc->edges += w.rising - 1;
		acc->spanSec += w.spanSec;
		acc->boundSec += maxDeltaSec;
	}
	statMerge(&acc->sum.high, &w.high);
	statMerge(&acc->sum.low, &w.low);
	statMerge(&acc->sum.duty, &w.duty);
}

/* Per-window state of the walk over the samples. */
struct windowWalk {
	size_t		wn;		/* events in the window */
	size_t		runLen;		/* samples in the current run */
	bool		runComplete;	/* the run began with a transition */
	int64_t		maxDelta;
};

static void
walkReset(struct windowWalk *w)
{

	w->wn = 0;
	w->runLen = 1;
	w->runComplete = false;
	w->maxDelta = 0;
}

/* A level change at `mid` ns: close the run, record the event. */
static void
walkTransition(struct windowWalk *w, struct gpioCountEvent *ev, int64_t mid,
    bool state, struct gpioCountSampleResult *out)
{

	ev[w->wn].time = gpioCountNsToSbt(mid);
	ev[w->wn].state = state;
	w->wn++;
	if (w->runComplete) {
		out->runs++;
		if (w->runLen < GPIOCOUNT_RUN_MIN)
			out->shortRuns++;
	}
	w->runComplete = true;
	w->runLen = 1;
}

/* Split the samples at the holes, compute every window, merge. */
static void
sampleWindows(const uint32_t *s, size_t n, double halfSec, bool both,
    struct gpioCountEvent *ev, struct windowSum *acc,
    struct gpioCountSampleResult *out)
{
	struct windowWalk w;
	int64_t gapNs = (int64_t)(halfSec * 1e9 / GPIOCOUNT_GAP_DIV);
	int64_t t = 0, d, usable = 0;
	size_t i;

	walkReset(&w);
	for (i = 1; i < n; i++) {
		d = sampleDelta(s[i]);
		if (d > gapNs) {
			windowFlush(acc, ev, w.wn, both,
			    (double)w.maxDelta / 1e9, out);
			walkReset(&w);
			t += d;
			continue;
		}
		if (d > w.maxDelta)
			w.maxDelta = d;
		usable += d;
		if (sampleState(s[i]) != sampleState(s[i - 1]))
			walkTransition(&w, ev, t + d / 2, sampleState(s[i]),
			    out);
		else
			w.runLen++;
		t += d;
	}
	windowFlush(acc, ev, w.wn, both, (double)w.maxDelta / 1e9, out);
	out->usableSec = (double)usable / 1e9;
}

/* The merged windows as one result: frequency from the added edges and spans. */
static void
sampleMerge(const struct windowSum *acc, struct gpioCountSampleResult *out)
{
	struct gpioCountResult *b = &out->base;

	*b = acc->sum;
	b->spanSec = acc->spanSec;
	if (acc->spanSec > 0) {
		b->haveFreq = true;
		b->freqHz = (double)acc->edges / acc->spanSec;
		out->haveBound = true;
		out->freqBoundPct = acc->boundSec / acc->spanSec * 100.0;
	}
}

/* The status of a finished sample run, most serious reason first. */
static enum gpioCountStatus
samplePickStatus(const struct gpioCountSampleResult *r)
{
	double interval = r->durationSec / (double)(r->samples - 1);

	if (interval * GPIOCOUNT_PER_HALF > r->halfSec ||
	    (double)r->shortRuns * 100.0 >
	    (double)r->runs * GPIOCOUNT_SHORTRUN_PCT)
		return (GPIOCOUNT_LOWRATE);
	if (r->usableSec < r->durationSec * GPIOCOUNT_USABLE_MIN)
		return (GPIOCOUNT_GAPS);
	return (pickStatus(&r->base));
}

void
gpioCountSampleCompute(const uint32_t *s, size_t n, double expectHz,
    bool both, struct gpioCountEvent *ev, int64_t *work, size_t cap,
    struct gpioCountSampleResult *out)
{
	struct windowSum acc;
	size_t transitions = 0;

	memset(out, 0, sizeof(*out));
	memset(&acc, 0, sizeof(acc));
	out->samples = n;
	if (n < 2) {
		out->base.status = GPIOCOUNT_NOEDGES;
		return;
	}
	sampleTotals(s, n, out);
	if (!sampleTransitions(s, n, work, cap, &transitions)) {
		out->base.overrun = true;
		out->base.status = GPIOCOUNT_OVERRUN;
		return;
	}
	out->base.events = transitions;
	out->halfSec = sampleHalfPeriod(work, transitions, expectHz);
	if (out->halfSec == 0) {
		out->base.status = transitions == 0 ? GPIOCOUNT_NOEDGES :
		    GPIOCOUNT_ONEEDGE;
		return;
	}
	sampleWindows(s, n, out->halfSec, both, ev, &acc, out);
	sampleMerge(&acc, out);
	out->base.status = samplePickStatus(out);
}

int
gpioCountFormatSample(char *buf, size_t len, unsigned pin,
    enum gpioCountEdge edge, const struct gpioCountSampleResult *r)
{
	char body[448], perHalf[32] = "na", bound[48] = "";
	double usable = r->durationSec > 0 ?
	    r->usableSec / r->durationSec * 100.0 : 0.0;
	double shortPct = r->runs > 0 ?
	    (double)r->shortRuns / (double)r->runs * 100.0 : 0.0;

	if (r->halfSec > 0)
		snprintf(perHalf, sizeof(perHalf), "%.1f",
		    r->halfSec * r->sampleRateHz);
	if (r->haveBound)
		snprintf(bound, sizeof(bound), " freqBoundPct=%.4f",
		    r->freqBoundPct);
	formatBody(body, sizeof(body), edge, &r->base, bound);
	return (snprintf(buf, len, "gpiocount pin=%u mode=sample edge=%s "
	    "status=%s samples=%zu sampleRateHz=%.0f perHalf=%s "
	    "maxGapUs=%.1f usablePct=%.1f windows=%zu shortRunPct=%.1f %s",
	    pin, edge == GPIOCOUNT_BOTH ? "both" : "rising",
	    gpioCountStatusName(r->base.status), r->samples, r->sampleRateHz,
	    perHalf, r->maxGapSec * 1e6, usable, r->windows, shortPct, body));
}
