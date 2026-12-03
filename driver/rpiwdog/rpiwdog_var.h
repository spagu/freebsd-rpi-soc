/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* State of the module; one instance, `rpiwdog`. */

#ifndef _RPIWDOG_VAR_H_
#define	_RPIWDOG_VAR_H_

#include <sys/types.h>
#include <sys/eventhandler.h>
#include <sys/lock.h>
#include <sys/mutex.h>

struct rpiwdogSoftc {
	volatile uint32_t	*regs;		/* mapped block, NULL if none */
	uint64_t		base;		/* its physical address */
	struct mtx		mtx;		/* guards the registers, fields */
	eventhandler_tag	tag;		/* watchdog_list registration */
	bool			stopping;	/* unload under way: do not arm */
	uint32_t		timeoutMs;	/* armed timer, 0 when off */
	uint32_t		armedCount;	/* times armed since load */
};

extern struct rpiwdogSoftc rpiwdog;

#endif /* _RPIWDOG_VAR_H_ */
