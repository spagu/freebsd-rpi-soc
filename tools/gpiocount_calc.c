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

int
gpioCountFormat(char *buf, size_t len, unsigned pin, enum gpioCountEdge edge,
    const struct gpioCountResult *r)
{
	char freq[32] = "na", high[128] = "", low[128] = "", duty[128] = "";

	if (r->haveFreq)
		snprintf(freq, sizeof(freq), "%.3f", r->freqHz);
	if (edge == GPIOCOUNT_BOTH) {
		formatStat(high, sizeof(high), "high", "Us", &r->high, 1e6);
		formatStat(low, sizeof(low), "low", "Us", &r->low, 1e6);
		formatStat(duty, sizeof(duty), "duty", "Pct", &r->duty, 1.0);
	}
	return (snprintf(buf, len, "gpiocount pin=%u edge=%s status=%s "
	    "events=%zu rising=%zu falling=%zu spanS=%.6f freqHz=%s "
	    "dropped=%zu%s%s%s", pin,
	    edge == GPIOCOUNT_BOTH ? "both" : "rising",
	    gpioCountStatusName(r->status), r->events, r->rising, r->falling,
	    r->spanSec, freq, r->dropped, high, low, duty));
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
