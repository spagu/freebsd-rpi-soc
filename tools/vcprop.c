/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * vcprop: send one read-only firmware property tag through /dev/vcio and
 * print the reply.  Everything but the device lives in vcprop_msg.c.
 *
 *	vcprop -l			list the tags it sends
 *	vcprop get_power_state 3	one tag with its request words
 *	vcprop unknown			an undocumented tag: exit 0 reply, 3 EIO
 *
 * The ioctl, from the tree's bcm2835_vcio.c [R]: IOCTL_MBOX_PROPERTY is
 * _IOWR(100, 0, char *); its argument holds a pointer to the message,
 * whose first word is its size in bytes.  The kernel copies the reply
 * back only on success.  /dev/vcio is root only (mode 0600).
 */

#include <sys/types.h>
#include <sys/ioctl.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#include "vcprop_msg.h"

#define	VCPROP_DEVICE		"/dev/vcio"
#define	VCPROP_IOC_MAGIC	100
#define	VCPROP_IOC_PROPERTY	_IOWR(VCPROP_IOC_MAGIC, 0, char *)

static int
vcpropDeviceXfer(void *ctx, uint32_t *buf)
{
	void *msg = buf;
	int error, fd;

	(void)ctx;
	if ((fd = open(VCPROP_DEVICE, O_RDWR)) < 0)
		return (errno);
	error = ioctl(fd, VCPROP_IOC_PROPERTY, &msg) < 0 ? errno : 0;
	close(fd);
	return (error);
}

int
main(int argc, char *argv[])
{

	return (vcpropRun(argc - 1, argv + 1, stdout, stderr,
	    vcpropDeviceXfer, NULL));
}
