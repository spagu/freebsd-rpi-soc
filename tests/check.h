/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* A check that reports its place and counts failures. */

#ifndef _CHECK_H_
#define	_CHECK_H_

#include <stdio.h>

static int checkFailures;

#define	CHECK(cond) do {						\
	if (!(cond)) {							\
		printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #cond); \
		checkFailures++;					\
	}								\
} while (0)

#define	CHECK_DONE(name)						\
	(printf("%s: %s\n", name, checkFailures == 0 ? "ok" : "FAILED"), \
	    checkFailures == 0 ? 0 : 1)

#endif /* _CHECK_H_ */
