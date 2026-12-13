/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The bit-banged master; see softwire_i2c.h.  Timing, one bit: the data
 * line is set while SCL is low, a half period passes, SCL is released, a
 * half period passes with SCL high (the slave samples, or the master
 * samples a slave's bit), SCL is pulled low and a half period passes.
 */

#include "softwire_i2c.h"
#include "softwire_text.h"

/*
 * SCL low, and long enough that it reads low everywhere before SDA moves:
 * through a pull the edge takes about a microsecond, and an SDA change
 * under a high SCL is a START or a STOP to the slave.
 */
static void
softwireSclDown(const struct softwireLine *l)
{

	l->sclSet(l->arg, 0);
	l->wait(l->arg);
}

/* Release SCL and wait for it to read high; false when it never does. */
static bool
softwireSclUp(const struct softwireLine *l)
{
	unsigned int i;

	l->sclSet(l->arg, 1);
	for (i = 0; i < SOFTWIRE_I2C_SCL_TRIES; i++) {
		l->wait(l->arg);
		if (l->sclGet(l->arg) != 0)
			return (true);
	}
	return (false);
}

/*
 * One clock with SDA at `level` (1 means released: the slave may pull it
 * down).  Returns the SDA level sampled in the middle of the high half, or
 * -1 when SCL did not rise.
 */
static int
softwireBit(const struct softwireLine *l, int level)
{
	int sampled;

	l->sdaSet(l->arg, level);
	l->wait(l->arg);
	if (!softwireSclUp(l)) {
		softwireSclDown(l);
		return (-1);
	}
	sampled = l->sdaGet(l->arg) != 0;
	l->wait(l->arg);
	softwireSclDown(l);
	return (sampled);
}

/* START, or a repeated START when SCL is low and the lines are released. */
static bool
softwireStart(const struct softwireLine *l)
{

	l->sdaSet(l->arg, 1);
	l->wait(l->arg);
	if (!softwireSclUp(l))
		return (false);
	if (l->sdaGet(l->arg) == 0) {
		softwireSclDown(l);
		return (false);
	}
	l->sdaSet(l->arg, 0);
	l->wait(l->arg);
	softwireSclDown(l);
	return (true);
}

/* STOP: SDA low while SCL is low, SCL up, SDA up. */
static void
softwireStop(const struct softwireLine *l)
{

	l->sdaSet(l->arg, 0);
	l->wait(l->arg);
	l->sclSet(l->arg, 1);
	l->wait(l->arg);
	l->sdaSet(l->arg, 1);
	l->wait(l->arg);
}

/* Send a byte, most significant bit first; 1 ACK, 0 NACK, -1 bus stuck. */
static int
softwireSend(const struct softwireLine *l, unsigned int byte)
{
	int bit, ack;

	for (bit = 7; bit >= 0; bit--)
		if (softwireBit(l, (byte >> bit) & 1) < 0)
			return (-1);
	ack = softwireBit(l, 1);
	if (ack < 0)
		return (-1);
	return (ack == 0);
}

/* Receive a byte; `ack` 1 pulls SDA low in the ack slot.  -1: bus stuck. */
static int
softwireReceive(const struct softwireLine *l, bool ack)
{
	int bit, value = 0;

	for (bit = 0; bit < 8; bit++) {
		int sampled = softwireBit(l, 1);

		if (sampled < 0)
			return (-1);
		value = (value << 1) | sampled;
	}
	if (softwireBit(l, ack ? 0 : 1) < 0)
		return (-1);
	return (value);
}

/* The address byte; 1 ACK, 0 NACK, -1 bus stuck. */
static int
softwireAddress(const struct softwireLine *l, unsigned int addr,
    unsigned int read)
{

	return (softwireSend(l, (addr << 1) | read));
}

/* The write phase; false ends the transfer, with x->status set. */
static bool
softwireWritePhase(const struct softwireLine *l, struct softwireXfer *x)
{
	unsigned int i;
	int ack;

	ack = softwireAddress(l, x->addr, 0);
	if (ack < 0) {
		x->status = SOFTWIRE_I2C_BUS;
		return (false);
	}
	x->wAddrAck = ack;
	if (ack == 0) {
		x->status = SOFTWIRE_I2C_NACK;
		return (false);
	}
	for (i = 0; i < x->nWrite; i++) {
		ack = softwireSend(l, x->wr[i]);
		if (ack < 0) {
			x->status = SOFTWIRE_I2C_BUS;
			return (false);
		}
		x->nWrSent++;
		x->wrAck[i] = (uint8_t)ack;
		if (ack == 0) {
			x->status = SOFTWIRE_I2C_NACK;
			return (false);
		}
	}
	return (true);
}

/* The read phase: every byte acked but the last. */
static void
softwireReadPhase(const struct softwireLine *l, struct softwireXfer *x)
{
	unsigned int i;
	int ack, value;

	ack = softwireAddress(l, x->addr, 1);
	if (ack < 0) {
		x->status = SOFTWIRE_I2C_BUS;
		return;
	}
	x->rAddrAck = ack;
	if (ack == 0) {
		x->status = SOFTWIRE_I2C_NACK;
		return;
	}
	for (i = 0; i < x->nRead; i++) {
		value = softwireReceive(l, i + 1 < x->nRead);
		if (value < 0) {
			x->status = SOFTWIRE_I2C_BUS;
			return;
		}
		x->rd[i] = (uint8_t)value;
		x->nRdGot++;
	}
}

void
softwireI2cRun(const struct softwireLine *l, struct softwireXfer *x)
{
	unsigned int i;

	x->status = SOFTWIRE_I2C_OK;
	x->wAddrAck = -1;
	x->rAddrAck = -1;
	x->nWrSent = 0;
	x->nRdGot = 0;
	for (i = 0; i < SOFTWIRE_I2C_MAX; i++)
		x->wrAck[i] = 0;
	if (!softwireStart(l)) {
		x->status = SOFTWIRE_I2C_BUS;
		softwireStop(l);
		return;
	}
	if (x->hasWrite && !softwireWritePhase(l, x)) {
		softwireStop(l);
		return;
	}
	if (x->hasRead) {
		if (x->hasWrite && !softwireStart(l)) {
			x->status = SOFTWIRE_I2C_BUS;
			softwireStop(l);
			return;
		}
		softwireReadPhase(l, x);
	}
	softwireStop(l);
}

static void
softwireAckWord(struct softwireText *t, int ack)
{

	softwireTextStr(t, ack != 0 ? "ACK" : "NACK");
}

void
softwireI2cFormat(const struct softwireXfer *x, char *buf, size_t len)
{
	static const char *const status[] = { "ok", "nack", "bus" };
	struct softwireText t;
	unsigned int i;

	softwireTextInit(&t, buf, len);
	softwireTextStr(&t, "status=");
	softwireTextStr(&t, status[x->status]);
	if (x->wAddrAck >= 0) {
		softwireTextStr(&t, " wAddr=");
		softwireAckWord(&t, x->wAddrAck);
	}
	if (x->nWrSent > 0)
		softwireTextStr(&t, " wData=");
	for (i = 0; i < x->nWrSent; i++) {
		if (i > 0)
			softwireTextStr(&t, ",");
		softwireAckWord(&t, x->wrAck[i]);
	}
	if (x->rAddrAck >= 0) {
		softwireTextStr(&t, " rAddr=");
		softwireAckWord(&t, x->rAddrAck);
	}
	if (x->nRdGot > 0)
		softwireTextStr(&t, " rData=");
	for (i = 0; i < x->nRdGot; i++) {
		if (i > 0)
			softwireTextStr(&t, ",");
		softwireTextHex(&t, x->rd[i]);
	}
}
