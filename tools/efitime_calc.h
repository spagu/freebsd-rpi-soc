/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Arithmetic of tools/efitime: the fields of an EFI time (the layout of
 * struct efi_tm) to seconds since the epoch, and the text of one reading.
 * No system calls, so tests/test_efitime.c runs it on any host.
 */

#ifndef _EFITIME_CALC_H_
#define	_EFITIME_CALC_H_

#include <stddef.h>
#include <stdint.h>

/* EFI_TIME: the time zone value that means "not specified". */
#define	EFITIME_TZ_UNSPECIFIED	2047

struct efiTime {
	uint16_t	year;		/* 1998 - 2099 */
	uint8_t		mon;		/* 1 - 12 */
	uint8_t		mday;		/* 1 - 31 */
	uint8_t		hour;
	uint8_t		min;
	uint8_t		sec;
	uint32_t	nsec;
	int16_t		tz;		/* minutes west of UTC, or 2047 */
	uint8_t		dst;
};

/*
 * The fields read as UTC, in seconds since 1970-01-01.  0, or EINVAL when
 * a field is out of range (month, day of the month for that month and
 * year, hour, minute, second 0 to 59, nsec below 1e9, year below 1970 or
 * above 2099, tz outside -1440 to 1440 and not 2047).
 */
int efiTimeEpoch(const struct efiTime *t, int64_t *epoch);

/*
 * One line, "efitime epoch=E tz=Z dst=D system=S diffS=E-S", for a reading
 * E taken between the system clock readings `before` and `after` (diffS is
 * against their mean, to the whole second).  Returns the length needed.
 */
size_t efiTimeLine(int64_t epoch, int tz, int dst, int64_t before,
    int64_t after, char *out, size_t len);

#endif /* _EFITIME_CALC_H_ */
