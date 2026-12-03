/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Value buffers of the power-state firmware tags, and the check of the
 * answers.  Kernel-independent (host tests).
 *
 * The tree's bcm2835_firmware_property() builds the message header and
 * the end tag around a value buffer, so this file only deals with the
 * two-word buffer [R: bcm2835_firmware.c in the FreeBSD tree; the tag
 * layouts: the vendor's "Mailbox property interface" page]:
 *	GET_POWER_STATE	request {id}; response {id, state}
 *	SET_POWER_STATE	request {id, state}; response {id, state}
 *	GET_TIMING	request {id}; response {id, microseconds}
 * State bit 0 is on, bit 1 in a response is "device does not exist", bit
 * 1 in a SET request is "wait for the power to be stable"; bits 2..31
 * are reserved and zero.
 *
 * The helper does not report a tag the firmware ignored (the value
 * buffer comes back unchanged), so a request starts with a sentinel in
 * the response word that a valid answer never has [U: the firmware
 * leaves the buffer unchanged for an unknown tag; vendor page: "Unknown
 * tags are ignored"].
 */

#ifndef _RPIPOWER_PROP_H_
#define	_RPIPOWER_PROP_H_

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#else
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

#define	RPIPOWER_TAG_GET_POWER_STATE	0x00020001u
#define	RPIPOWER_TAG_SET_POWER_STATE	0x00028001u
#define	RPIPOWER_TAG_GET_TIMING		0x00020002u

#define	RPIPOWER_VAL_WORDS		2

#define	RPIPOWER_STATE_ON		0x1u
#define	RPIPOWER_STATE_NOEXIST		0x2u	/* in a response */
#define	RPIPOWER_STATE_WAIT		0x2u	/* in a SET request */
#define	RPIPOWER_STATE_RESERVED		(~0x3u)

/* A value no valid state or timing answer has. */
#define	RPIPOWER_SENTINEL		0xffffffffu

/* Fill val[RPIPOWER_VAL_WORDS] for each request. */
void rpipowerPropGetState(uint32_t *val, uint32_t id);
void rpipowerPropSetState(uint32_t *val, uint32_t id, bool on, bool wait);
void rpipowerPropGetTiming(uint32_t *val, uint32_t id);

/*
 * Check a GET_ or SET_POWER_STATE answer for device `id`; set *on.
 *	0	valid
 *	ENODEV	the firmware says the device does not exist
 *	EPROTO	other id, reserved bits set (also: the tag was ignored)
 */
int rpipowerPropParseState(const uint32_t *val, uint32_t id, bool *on);

/* Check a GET_TIMING answer for `id`; set *us.  0 or EPROTO. */
int rpipowerPropParseTiming(const uint32_t *val, uint32_t id, uint32_t *us);

#endif /* _RPIPOWER_PROP_H_ */
