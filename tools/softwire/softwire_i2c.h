/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * A bit-banged I2C master over four callbacks (set and read SCL and SDA).
 * In the module the callbacks switch the SoC's pulls: a line is 1 with the
 * pull-up on and 0 with the pull-down on, so nothing is driven and a slave
 * that pulls SDA low against the pull-up is simply read back.  The master
 * keeps the pull-up on SDA while the slave answers (the ACK slot, the data
 * bits of a read).  7-bit addresses, 8-bit data, no clock stretching
 * beyond a bounded wait for SCL to go high.  Kernel-independent.
 */

#ifndef _SOFTWIRE_I2C_H_
#define	_SOFTWIRE_I2C_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

/* Most data bytes of one write or one read. */
#define	SOFTWIRE_I2C_MAX	64

/* Polls of SCL after releasing it before the bus is called stuck. */
#define	SOFTWIRE_I2C_SCL_TRIES	8

struct softwireLine {
	void	(*sclSet)(void *arg, int level);
	void	(*sdaSet)(void *arg, int level);
	int	(*sclGet)(void *arg);
	int	(*sdaGet)(void *arg);
	void	(*wait)(void *arg);	/* half a clock period */
	void	*arg;
};

enum softwireI2cStatus {
	SOFTWIRE_I2C_OK = 0,
	SOFTWIRE_I2C_NACK,	/* the address or a written byte was not acked */
	SOFTWIRE_I2C_BUS	/* SCL did not rise or SDA held low at the start */
};

/*
 * One transfer: an optional write (hasWrite; nWrite 0 probes the address),
 * then an optional read after a repeated start.  The caller fills the
 * first block, softwireI2cRun() the second.
 */
struct softwireXfer {
	unsigned int	addr;			/* 7-bit */
	unsigned int	hasWrite;
	unsigned int	nWrite;
	unsigned int	hasRead;
	unsigned int	nRead;
	uint8_t		wr[SOFTWIRE_I2C_MAX];

	enum softwireI2cStatus status;
	int		wAddrAck;		/* -1 not sent, 0 NACK, 1 ACK */
	unsigned int	nWrSent;		/* bytes put on the bus */
	uint8_t		wrAck[SOFTWIRE_I2C_MAX];	/* 1 ACK, 0 NACK */
	int		rAddrAck;		/* as wAddrAck */
	unsigned int	nRdGot;
	uint8_t		rd[SOFTWIRE_I2C_MAX];
};

/*
 * Run the transfer.  The bus is released (STOP, both lines high) when it
 * returns, whatever the status.
 */
void	softwireI2cRun(const struct softwireLine *line,
	    struct softwireXfer *x);

/*
 * The result as one line of key=value words, only for what was done:
 *   status=ok|nack|bus wAddr=ACK|NACK wData=ACK,ACK,NACK
 *   rAddr=ACK|NACK rData=0a,0b
 */
void	softwireI2cFormat(const struct softwireXfer *x, char *buf, size_t len);

#endif /* _SOFTWIRE_I2C_H_ */
