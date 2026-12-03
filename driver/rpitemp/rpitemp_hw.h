/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Reading the temperature register from mapped memory.  Works on a
 * volatile word array, so the host tests can run it on an array.
 */

#ifndef _RPITEMP_HW_H_
#define	_RPITEMP_HW_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdint.h>
#endif

/*
 * The 32-bit register at byte offset `reg` (a multiple of 4) from
 * `regs`.  Read only: nothing in this module writes the sensor block.
 */
uint32_t rpitempHwRead(const volatile uint32_t *regs, uint32_t reg);

#endif /* _RPITEMP_HW_H_ */
