/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for tools/efitime_calc.c. */

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "efitime_calc.h"

static struct efiTime
at(unsigned y, unsigned mo, unsigned d, unsigned h, unsigned mi, unsigned s)
{
	struct efiTime t = { y, mo, d, h, mi, s, 0, EFITIME_TZ_UNSPECIFIED, 0 };

	return (t);
}

static void
testEpoch(void)
{
	struct efiTime t;
	int64_t e;

	t = at(1970, 1, 1, 0, 0, 0);
	CHECK(efiTimeEpoch(&t, &e) == 0 && e == 0);
	t = at(1970, 1, 2, 0, 0, 1);
	CHECK(efiTimeEpoch(&t, &e) == 0 && e == 86401);
	t = at(2000, 3, 1, 0, 0, 0);	/* after a leap day of a 400 year */
	CHECK(efiTimeEpoch(&t, &e) == 0 && e == 951868800);
	t = at(2000, 2, 29, 23, 59, 59);
	CHECK(efiTimeEpoch(&t, &e) == 0 && e == 951868799);
	t = at(2026, 12, 13, 17, 5, 9);
	CHECK(efiTimeEpoch(&t, &e) == 0 && e == 1797181509);
	t = at(2099, 12, 31, 23, 59, 59);
	CHECK(efiTimeEpoch(&t, &e) == 0 && e == 4102444799ll);
	/* zone and daylight are not applied: the fields are read as UTC */
	t = at(2026, 12, 13, 17, 5, 9);
	t.tz = -60;
	t.dst = 1;
	t.nsec = 999999999;
	CHECK(efiTimeEpoch(&t, &e) == 0 && e == 1797181509);
	t.tz = 1440;
	CHECK(efiTimeEpoch(&t, &e) == 0);
	t.tz = -1440;
	CHECK(efiTimeEpoch(&t, &e) == 0);
}

static void
testInvalid(void)
{
	struct efiTime t;
	int64_t e = 7;

	t = at(1969, 12, 31, 23, 59, 59);
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t = at(2100, 1, 1, 0, 0, 0);
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t = at(2026, 0, 1, 0, 0, 0);
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t = at(2026, 13, 1, 0, 0, 0);
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t = at(2026, 1, 0, 0, 0, 0);
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t = at(2026, 4, 31, 0, 0, 0);
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t = at(2026, 2, 29, 0, 0, 0);	/* 2026 is no leap year */
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t = at(1900 + 200, 2, 29, 0, 0, 0);	/* 2100 is no leap year */
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t = at(2026, 1, 1, 24, 0, 0);
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t = at(2026, 1, 1, 0, 60, 0);
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t = at(2026, 1, 1, 0, 0, 60);
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t = at(2026, 1, 1, 0, 0, 0);
	t.nsec = 1000000000u;
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t = at(2026, 1, 1, 0, 0, 0);
	t.tz = 1441;
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	t.tz = -1441;
	CHECK(efiTimeEpoch(&t, &e) == EINVAL);
	CHECK(e == 7);
}

static void
testLine(void)
{
	char out[160], small[10];
	size_t n;

	n = efiTimeLine(1000, 2047, 0, 1000, 1000, out, sizeof(out));
	CHECK(strcmp(out, "efitime epoch=1000 tz=2047 dst=0 system=1000 diffS=0") == 0);
	CHECK(n == strlen(out));
	/* the system clock moved while GetTime ran: the mean of the two */
	efiTimeLine(1000, -60, 1, 998, 1001, out, sizeof(out));
	CHECK(strstr(out, "system=999 diffS=1") != NULL);
	CHECK(strstr(out, "tz=-60 dst=1") != NULL);
	efiTimeLine(10, 0, 0, 1000, 1000, out, sizeof(out));
	CHECK(strstr(out, "diffS=-990") != NULL);
	n = efiTimeLine(1000, 2047, 0, 1000, 1000, small, sizeof(small));
	CHECK(n > sizeof(small) && strlen(small) < sizeof(small));
}

int
main(void)
{

	testEpoch();
	testInvalid();
	testLine();
	return (CHECK_DONE("test_efitime"));
}
