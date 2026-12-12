/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * gpiocount [-cF] [-f /dev/gpioc0] [-t seconds] [-e rising|both] pin
 *
 * Counts the edges on one input pin through the stock gpioc(4) event
 * interface and prints the frequency (and with `-e both` the high time,
 * low time and duty) as one key=value line.  The point is a bench check
 * without an oscilloscope: a jumper wire from the pin under test (a
 * GPCLK or PWM output) to this input pin of the same board.
 *
 * Semantics [R: sys/dev/gpio/gpioc.c, 15.1 tree]:
 *  - GPIOCONFIGEVENTS (detail reporting, fifo size) must come before the
 *    first GPIOSETCONFIG with an interrupt flag on the descriptor.
 *  - GPIOSETCONFIG writes the pin flags (without the interrupt bits) and
 *    attaches the edge interrupt; the same call with no interrupt bit
 *    detaches it.  Closing the descriptor detaches it too.
 *  - read(2) returns struct gpio_event_detail records, time = sbinuptime()
 *    taken first in the interrupt handler.
 *  - The detail fifo holds fifoSize - 1 events; when it is full the
 *    oldest event is overwritten and nothing counts the loss.  A read
 *    that returns that many events is therefore reported as an overrun,
 *    and with `-e both` so is every pair of equal pin states in a row.
 *    The loss of an even number of events inside one burst, or of events
 *    in `-e rising` mode below the fifo size, is not seen directly; the
 *    caller compares the frequency with what it expects.
 *
 * Read-only on everything except the one pin it configures: its flags
 * are read first, the pin is set to input with the edge interrupt, and
 * the original flags are written back at exit and on SIGINT, SIGTERM and
 * SIGHUP.  A pin that is not an input is refused (exit 3) unless -F is
 * given; a pin on an alternate function and one with an interrupt already
 * attached are refused always.  -c only checks the pin and changes
 * nothing.  The maths is in gpiocount_calc.c.
 *
 * Exit: 0 a valid measurement (or -c: the pin is usable); 1 error or a
 * failed measurement (no edges, overrun, ...); 2 usage; 3 the pin was
 * refused and nothing was changed.
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <sys/gpio.h>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "gpiocount_calc.h"

/* Events the descriptor's fifo holds (24 bytes each in the kernel). */
#define	FIFO_EVENTS	16384
/* Events kept for the maths; more than this ends the run as an overrun. */
#define	KEEP_EVENTS	(1u << 22)
#define	SECONDS_MAX	3600

static volatile sig_atomic_t stopRequested;

static void
onSignal(int sig)
{

	(void)sig;
	stopRequested = 1;
}

static int
usage(void)
{

	fprintf(stderr, "usage: gpiocount [-cF] [-f device] [-t seconds] "
	    "[-e rising|both] pin\n"
	    "  e.g. gpiocount -t 3 -e rising 17   (default device "
	    "/dev/gpioc0, 2 s)\n");
	return (2);
}

/* Install the stop handlers without SA_RESTART so poll(2) returns. */
static void
installSignals(void)
{
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = onSignal;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);
}

static uint32_t
edgeFlag(enum gpioCountEdge edge)
{

	return (edge == GPIOCOUNT_BOTH ? GPIO_INTR_EDGE_BOTH :
	    GPIO_INTR_EDGE_RISING);
}

static int
getConfig(int fd, unsigned pin, struct gpio_pin *cfg)
{

	memset(cfg, 0, sizeof(*cfg));
	cfg->gp_pin = pin;
	return (ioctl(fd, GPIOGETCONFIG, cfg));
}

/* The pin's flags and capabilities as the policy of the calc file wants them. */
static void
describePin(const struct gpio_pin *cfg, enum gpioCountEdge edge,
    struct gpioCountPinInfo *info)
{

	info->input = (cfg->gp_flags & GPIO_PIN_INPUT) != 0;
	info->output = (cfg->gp_flags & GPIO_PIN_OUTPUT) != 0;
	info->intrAttached = (cfg->gp_flags & GPIO_INTR_MASK) != 0;
	info->edgeCapable = (cfg->gp_caps & edgeFlag(edge)) != 0;
}

/* Milliseconds from now to `deadline`, rounded up; 0 when it has passed. */
static int
remainingMs(const struct timespec *deadline)
{
	struct timespec now;
	long long ms;

	clock_gettime(CLOCK_MONOTONIC, &now);
	ms = (long long)(deadline->tv_sec - now.tv_sec) * 1000 +
	    (deadline->tv_nsec - now.tv_nsec + 999999) / 1000000;
	return (ms < 0 ? 0 : (int)ms);
}

struct collector {
	struct gpioCountEvent	*ev;
	size_t			n;
	bool			overrun;
};

/* One read(2): append the events of `pin`; -1 on a read error. */
static int
drain(int fd, unsigned pin, struct gpio_event_detail *buf,
    struct collector *c)
{
	ssize_t got;
	size_t i, count;

	got = read(fd, buf, FIFO_EVENTS * sizeof(*buf));
	if (got < 0)
		return (-1);
	count = (size_t)got / sizeof(*buf);
	if (count >= FIFO_EVENTS - 1)
		c->overrun = true;
	for (i = 0; i < count; i++) {
		if (buf[i].gp_pin != pin)
			continue;
		if (c->n == KEEP_EVENTS) {
			c->overrun = true;
			continue;
		}
		c->ev[c->n].time = buf[i].gp_time;
		c->ev[c->n].state = buf[i].gp_pinstate;
		c->n++;
	}
	return (0);
}

/* Collect events until `seconds` have passed or a signal came; nonzero on error. */
static int
collect(int fd, unsigned pin, unsigned long seconds, struct collector *c)
{
	struct gpio_event_detail *buf;
	struct pollfd pfd;
	struct timespec deadline;
	int ms, ready, rc = 0;

	buf = calloc(FIFO_EVENTS, sizeof(*buf));
	if (buf == NULL)
		return (1);
	clock_gettime(CLOCK_MONOTONIC, &deadline);
	deadline.tv_sec += (time_t)seconds;
	pfd.fd = fd;
	pfd.events = POLLIN;
	while (!stopRequested) {
		ms = remainingMs(&deadline);
		ready = poll(&pfd, 1, ms);
		if (ready < 0 && errno == EINTR)
			continue;
		if (ready < 0 || (ready > 0 && (pfd.revents & POLLIN) == 0)) {
			fprintf(stderr, "gpiocount: poll: %s\n",
			    ready < 0 ? strerror(errno) : "pin lost");
			rc = 1;
			break;
		}
		if (ready > 0 && drain(fd, pin, buf, c) != 0) {
			fprintf(stderr, "gpiocount: read: %s\n",
			    strerror(errno));
			rc = 1;
			break;
		}
		if (ready == 0 || ms == 0)
			break;
	}
	free(buf);
	return (rc);
}

/* Set the pin to `flags` and, with an edge bit in them, attach the interrupt. */
static int
setFlags(int fd, unsigned pin, uint32_t flags)
{
	struct gpio_pin cfg;

	memset(&cfg, 0, sizeof(cfg));
	cfg.gp_pin = pin;
	cfg.gp_flags = flags;
	return (ioctl(fd, GPIOSETCONFIG, &cfg));
}

/* The mirror of the start: the original flags back, the interrupt detached; verified. */
static int
restorePin(int fd, unsigned pin, uint32_t origFlags)
{
	struct gpio_pin cfg;

	if (setFlags(fd, pin, origFlags) != 0) {
		fprintf(stderr, "gpiocount: restoring pin %u: %s\n", pin,
		    strerror(errno));
		return (1);
	}
	if (getConfig(fd, pin, &cfg) != 0 || (cfg.gp_flags & GPIO_INTR_MASK) ||
	    cfg.gp_flags != origFlags) {
		fprintf(stderr, "gpiocount: pin %u flags 0x%x after restore, "
		    "found 0x%x\n", pin, (unsigned)cfg.gp_flags,
		    (unsigned)origFlags);
		return (1);
	}
	return (0);
}

/* The flags the measurement runs with: an input (an output pin loses its direction). */
static uint32_t
measureFlags(uint32_t origFlags, enum gpioCountEdge edge)
{
	uint32_t flags = origFlags;

	if ((flags & GPIO_PIN_INPUT) == 0)
		flags = GPIO_PIN_INPUT | (flags & (GPIO_PIN_PULLUP |
		    GPIO_PIN_PULLDOWN));
	return (flags | edgeFlag(edge));
}

/* Configure, collect, restore and print; the pin is already accepted. */
static int
measure(int fd, unsigned pin, unsigned long seconds, enum gpioCountEdge edge,
    uint32_t origFlags)
{
	struct gpio_event_config ec;
	struct gpioCountResult res;
	struct collector col;
	char line[512];
	int rc;

	ec.gp_report_type = GPIO_EVENT_REPORT_DETAIL;
	ec.gp_fifo_size = FIFO_EVENTS;
	if (ioctl(fd, GPIOCONFIGEVENTS, &ec) != 0) {
		fprintf(stderr, "gpiocount: GPIOCONFIGEVENTS: %s\n",
		    strerror(errno));
		return (1);
	}
	col.ev = calloc(KEEP_EVENTS, sizeof(*col.ev));
	if (col.ev == NULL)
		return (1);
	col.n = 0;
	col.overrun = false;
	installSignals();
	rc = 0;
	if (setFlags(fd, pin, measureFlags(origFlags, edge)) != 0) {
		fprintf(stderr, "gpiocount: pin %u: %s\n", pin,
		    strerror(errno));
		rc = 1;
	} else {
		rc = collect(fd, pin, seconds, &col);
	}
	if (restorePin(fd, pin, origFlags) != 0)
		rc = 1;
	gpioCountCompute(col.ev, col.n, edge == GPIOCOUNT_BOTH, col.overrun,
	    &res);
	free(col.ev);
	if (rc == 0) {
		gpioCountFormat(line, sizeof(line), pin, edge, &res);
		puts(line);
		if (res.status != GPIOCOUNT_OK)
			fprintf(stderr, "gpiocount: failed measurement: %s\n",
			    gpioCountStatusName(res.status));
		rc = res.status == GPIOCOUNT_OK ? 0 : 1;
	}
	if (stopRequested) {
		fprintf(stderr, "gpiocount: interrupted\n");
		rc = 1;
	}
	return (rc);
}

int
main(int argc, char **argv)
{
	struct gpio_pin cfg;
	struct gpioCountPinInfo info;
	enum gpioCountVerdict verdict;
	enum gpioCountEdge edge = GPIOCOUNT_RISING;
	const char *device = "/dev/gpioc0";
	unsigned long seconds = 2, pin;
	bool force = false, checkOnly = false;
	int ch, fd, rc;

	while ((ch = getopt(argc, argv, "cFf:t:e:")) != -1) {
		if (ch == 'c')
			checkOnly = true;
		else if (ch == 'F')
			force = true;
		else if (ch == 'f')
			device = optarg;
		else if (ch == 't' && !gpioCountParseUint(optarg, 1,
		    SECONDS_MAX, &seconds))
			continue;
		else if (ch == 'e' && !gpioCountParseEdge(optarg, &edge))
			continue;
		else
			return (usage());
	}
	if (argc - optind != 1 || gpioCountParseUint(argv[optind], 0, 1000,
	    &pin) != 0)
		return (usage());
	fd = open(device, O_RDWR);
	if (fd < 0 || getConfig(fd, (unsigned)pin, &cfg) != 0) {
		fprintf(stderr, "gpiocount: %s pin %lu: %s\n", device, pin,
		    strerror(errno));
		return (1);
	}
	describePin(&cfg, edge, &info);
	verdict = gpioCountPinCheck(&info, force);
	if (verdict != GPIOCOUNT_PIN_OK) {
		fprintf(stderr, "gpiocount: pin %lu refused: %s\n", pin,
		    gpioCountVerdictText(verdict));
		return (3);
	}
	if (checkOnly) {
		printf("gpiocount: pin %lu flags=0x%x usable: %s\n", pin,
		    (unsigned)cfg.gp_flags, gpioCountVerdictText(verdict));
		return (0);
	}
	rc = measure(fd, (unsigned)pin, seconds, edge, cfg.gp_flags);
	close(fd);
	return (rc);
}
