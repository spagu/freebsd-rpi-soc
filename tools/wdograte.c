/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * wdograte [-n count] [-i ms] <sysctl>
 *
 * Reads a "ticks ns" sample sysctl (hw.rpiwdog.sample, or
 * hw.wdogpeek.sample from tools/wdogpeek) `count` times, `ms` apart, and
 * fits ticks against the kernel's own timestamps: the rate of the BCM PM
 * watchdog countdown.  Read-only: it never writes a sysctl.  The maths
 * is in wdograte_fit.c.  Exit 0 a falling counter, 1 error, 2 usage,
 * 3 frozen, rising or otherwise not a countdown.
 */

#include <sys/types.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "wdograte_fit.h"

#define	COUNT_MAX	10000

static int
usage(void)
{

	fprintf(stderr, "usage: wdograte [-n count] [-i ms] sysctl\n"
	    "  e.g. wdograte -n 20 -i 250 hw.rpiwdog.sample\n");
	return (2);
}

/* Parse a positive decimal into *out, at most `max`; nonzero on error. */
static int
readOption(const char *arg, long max, long *out)
{
	char *end;

	errno = 0;
	*out = strtol(arg, &end, 10);
	return (errno != 0 || *end != '\0' || *out < 1 || *out > max);
}

static int
takeSample(const char *name, struct wdogRateSample *sample)
{
	char buf[64];
	size_t len = sizeof(buf) - 1;

	if (sysctlbyname(name, buf, &len, NULL, 0) != 0) {
		fprintf(stderr, "wdograte: %s: %s\n", name, strerror(errno));
		return (1);
	}
	buf[len] = '\0';
	if (wdogRateParse(buf, sample) != 0) {
		fprintf(stderr, "wdograte: %s: not \"ticks ns\": %s\n", name,
		    buf);
		return (1);
	}
	return (0);
}

int
main(int argc, char **argv)
{
	struct wdogRateSample *samples;
	struct wdogRateResult res;
	struct timespec pause;
	long count = 20, intervalMs = 250;
	int ch, i, rc;

	while ((ch = getopt(argc, argv, "n:i:")) != -1) {
		if (ch == 'n' && !readOption(optarg, COUNT_MAX, &count))
			continue;
		if (ch == 'i' && !readOption(optarg, 60000, &intervalMs))
			continue;
		return (usage());
	}
	if (argc - optind != 1)
		return (usage());
	samples = calloc((size_t)count, sizeof(*samples));
	if (samples == NULL)
		return (1);
	pause.tv_sec = intervalMs / 1000;
	pause.tv_nsec = (intervalMs % 1000) * 1000000L;
	for (i = 0; i < count; i++) {
		if (i > 0)
			nanosleep(&pause, NULL);
		if (takeSample(argv[optind], &samples[i]) != 0)
			return (1);
		printf("sample %d ticks=%u ns=%llu\n", i, samples[i].ticks,
		    (unsigned long long)samples[i].ns);
	}
	wdogRateFit(samples, (size_t)count, &res);
	printf("status=%s\n", wdogRateStatusName(res.status));
	rc = 3;
	if (res.status == WDOGRATE_OK) {
		printf("rate=%.1f ticks/s expected=%.0f ratio=%.5f "
		    "residual=%.1f ticks\n", res.rate, WDOGRATE_EXPECTED,
		    res.ratio, res.residual);
		rc = 0;
	}
	free(samples);
	return (rc);
}
