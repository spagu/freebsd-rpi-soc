/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Arithmetic of tools/wdograte: parse a "ticks ns" sample line and fit
 * the watchdog countdown against time by least squares.  No system
 * calls, so tests/test_wdograte.c runs it on any host.
 */

#ifndef _WDOGRATE_FIT_H_
#define	_WDOGRATE_FIT_H_

#include <stddef.h>
#include <stdint.h>

/* Ticks per second the register layout assumes (1/65536 s per tick). */
#define	WDOGRATE_EXPECTED	65536.0

/* One reading: the WDOG register and the uptime in nanoseconds. */
struct wdogRateSample {
	uint32_t	ticks;
	uint64_t	ns;
};

enum wdogRateStatus {
	WDOGRATE_OK,		/* a falling counter, the fit is valid */
	WDOGRATE_FEW,		/* fewer than 2 samples */
	WDOGRATE_NOTIME,	/* time did not advance, or ran backwards */
	WDOGRATE_FROZEN,	/* every sample equal: timer is not running */
	WDOGRATE_REARM,		/* a sample above the one before: wrap or re-arm */
};

struct wdogRateResult {
	enum wdogRateStatus	status;
	double	rate;		/* ticks per second, positive when counting down */
	double	ratio;		/* rate / WDOGRATE_EXPECTED */
	double	residual;	/* RMS distance of the samples from the line, ticks */
};

/*
 * Parse "<ticks> <ns>" (decimal, white space around allowed).  0, or
 * EINVAL: missing field, junk, or ticks above 32 bits.
 */
int wdogRateParse(const char *text, struct wdogRateSample *out);

/* Fit n samples.  rate, ratio and residual are set only for WDOGRATE_OK. */
void wdogRateFit(const struct wdogRateSample *s, size_t n,
    struct wdogRateResult *out);

/* A one-line name for a status, for the tool's output. */
const char *wdogRateStatusName(enum wdogRateStatus status);

#endif /* _WDOGRATE_FIT_H_ */
