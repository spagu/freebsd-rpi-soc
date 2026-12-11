/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* ioctl requests of /dev/rpibscs0; the argument is a uint8_t. */

#ifndef _RPIBSCS_IOCTL_H_
#define	_RPIBSCS_IOCTL_H_

#include <sys/types.h>
#include <sys/ioccom.h>

#define	RPIBSCS_GETADDR	_IOR('B', 1, uint8_t)	/* 7-bit slave address, 0 = unset */
#define	RPIBSCS_SETADDR	_IOW('B', 2, uint8_t)	/* 0x08 to 0x77; EINVAL else */

#endif /* _RPIBSCS_IOCTL_H_ */
