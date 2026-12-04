/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The power domains rpipower exposes: the table, the rules for changing
 * one, and the restore-on-unload decision.  Kernel-independent (host
 * tests).
 *
 * What a "domain" is here: a firmware device id [R: the vendor's
 * "Mailbox property interface" page].  It is not the index in the device
 * tree's power-domains references [M: on the Zero 2 W the usb node names
 * index 6 and the dsi nodes 17 and 18, while the firmware's USB device
 * is id 3 and it reports ids above 10 as absent; R: the tree's
 * sys/contrib/device-tree/include/dt-bindings/power/raspberrypi-power.h
 * numbers a different firmware interface].  So the module takes no index
 * from the device tree, only the presence of the node.  The vendor page
 * defines GET_POWER_STATE, SET_POWER_STATE and GET_TIMING by device id
 * and does not define GET_DOMAIN_STATE/SET_DOMAIN_STATE, so those are
 * not used.
 */

#ifndef _RPIPOWER_DOM_H_
#define	_RPIPOWER_DOM_H_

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

/* Entries in the table (rpipower_dom.c checks it). */
#define	RPIPOWER_DOM_MAX	11

struct rpipowerDom {
	uint32_t	id;		/* firmware device id */
	const char	*name;		/* sysctl node name */
	bool		critical;	/* never switched off by the module */
};

/* Remembers what the module found and whether it changed it. */
struct rpipowerDomMemo {
	bool	initialOn;	/* state at attach */
	bool	changed;	/* the module switched the domain */
};

/* Number of domains in the table. */
size_t rpipowerDomCount(void);

/* The index-th domain of the table, or NULL past the end. */
const struct rpipowerDom *rpipowerDomAt(size_t index);

/* The domain with firmware device id `id`, or NULL. */
const struct rpipowerDom *rpipowerDomById(uint32_t id);

/* Whether bit `id` of a profile's mask is set (false for id >= 32). */
bool rpipowerDomInMask(uint32_t mask, uint32_t id);

/*
 * May `dom` be switched to `on`?  0, or an errno:
 *	EPERM	control is not allowed (hw.rpipower.allow_control is 0)
 *	EBUSY	the domain is critical and `on` is false
 */
int rpipowerDomCheckSet(const struct rpipowerDom *dom, int allowControl,
	    bool on);

/*
 * Must the module put the domain back on unload?  True when it changed
 * the domain and the present state differs from the one found at attach.
 */
bool rpipowerDomNeedsRestore(const struct rpipowerDomMemo *memo,
	    bool currentOn);

#endif /* _RPIPOWER_DOM_H_ */
