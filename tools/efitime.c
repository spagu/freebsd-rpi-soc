/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * efitime
 *
 * Reads the real-time clock now, through the firmware's GetTime runtime
 * service (efidev(4): EFIIOC_GET_TIME on /dev/efi), and prints it with the
 * system clock for comparison.  FreeBSD has no base tool for this: the
 * kernel reads the clock at boot and writes it when the system time is set.
 * It never sets anything.  Needs root.  The arithmetic is in
 * efitime_calc.c.  Exit 0, 1 error (no /dev/efi, GetTime failed, a field
 * out of range), 2 usage.
 */

#include <sys/types.h>
#include <sys/efi.h>
#include <sys/efiio.h>
#include <sys/ioctl.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "efitime_calc.h"

int
main(int argc, char **argv)
{
	struct efi_tm tm;
	struct efiTime t;
	char line[160];
	int64_t epoch;
	time_t before, after;
	int fd;

	(void)argv;
	if (argc != 1) {
		fprintf(stderr, "usage: efitime\n");
		return (2);
	}
	if ((fd = open("/dev/efi", O_RDONLY)) < 0) {
		fprintf(stderr, "efitime: /dev/efi: %s\n", strerror(errno));
		return (1);
	}
	memset(&tm, 0, sizeof(tm));
	before = time(NULL);
	if (ioctl(fd, EFIIOC_GET_TIME, &tm) < 0) {
		fprintf(stderr, "efitime: GetTime: %s\n", strerror(errno));
		return (1);
	}
	after = time(NULL);
	close(fd);
	t.year = tm.tm_year;
	t.mon = tm.tm_mon;
	t.mday = tm.tm_mday;
	t.hour = tm.tm_hour;
	t.min = tm.tm_min;
	t.sec = tm.tm_sec;
	t.nsec = tm.tm_nsec;
	t.tz = tm.tm_tz;
	t.dst = tm.tm_dst;
	if (efiTimeEpoch(&t, &epoch) != 0) {
		fprintf(stderr, "efitime: GetTime gave %04u-%02u-%02u "
		    "%02u:%02u:%02u tz %d, not a valid time\n", t.year, t.mon,
		    t.mday, t.hour, t.min, t.sec, t.tz);
		return (1);
	}
	efiTimeLine(epoch, t.tz, t.dst, before, after, line, sizeof(line));
	puts(line);
	return (0);
}
