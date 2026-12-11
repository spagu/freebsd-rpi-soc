/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The only code that sends anything to the PMIC.
 *
 * One read of one register is two messages in one transaction: a write of
 * the register number (one byte, the device's register pointer) without a
 * stop, then, after a repeated start, a read of one byte.  The only bytes
 * ever put on the wire are the register numbers RPIPMIC_REG_TEMP (0x1b),
 * RPIPMIC_REG_AN0 (0x1c) and RPIPMIC_REG_AN1 (0x1d), because
 * rpipmicRegIndex() refuses every other number before the transfer is
 * built.  No data byte is written to the device, and the module has no
 * write interface.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <sys/time.h>

#include <dev/iicbus/iic.h>
#include <dev/iicbus/iiconf.h>
#include <dev/iicbus/iicbus.h>

#include "rpipmic_var.h"

/* Pointer write, repeated start, one byte read. */
static int
rpipmicTransfer(struct rpipmicSoftc *sc, uint8_t reg, uint8_t *code)
{
	uint8_t pointer = reg, value = 0;
	struct iic_msg msgs[2] = {
		{ sc->addr, IIC_M_WR | IIC_M_NOSTOP, 1, &pointer },
		{ sc->addr, IIC_M_RD, 1, &value },
	};
	int error;

	error = iicbus_transfer(sc->dev, msgs, nitems(msgs));
	if (error != 0)
		return (error);
	*code = value;
	return (0);
}

int
rpipmicRead(struct rpipmicSoftc *sc, uint8_t reg, bool force, uint8_t *code)
{
	struct rpipmicSlot *slot;
	sbintime_t now;
	int idx, error;

	idx = rpipmicRegIndex(reg);
	if (idx < 0)
		return (EINVAL);
	slot = &sc->slot[idx];
	sx_xlock(&sc->lock);
	now = getsbinuptime();
	if (!force && rpipmicCacheFresh(slot->have, now, slot->last,
	    RPIPMIC_MIN_INTERVAL)) {
		*code = slot->code;
		sx_xunlock(&sc->lock);
		return (0);
	}
	error = rpipmicTransfer(sc, reg, code);
	if (error == 0) {
		slot->have = true;
		slot->code = *code;
		slot->last = now;
	} else
		slot->have = false;
	sx_xunlock(&sc->lock);
	return (error);
}
