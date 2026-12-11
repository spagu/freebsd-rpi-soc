/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * /dev/rpibscs0: read gives the bytes the I2C master wrote to the
 * slave, write queues bytes for the master to read.  FreeBSD 15.1 has no
 * iicbus slave interface [R: dev/iicbus has the IIC_SLAVE request flag
 * only, no slave-mode methods in iicbus_if.m], so a character device is
 * the interface.  One opener at a time.  Reads and writes work while the
 * block is enabled; a disable wakes sleepers, which fail with ENXIO.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/conf.h>
#include <sys/fcntl.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/poll.h>
#include <sys/selinfo.h>
#include <sys/uio.h>

#include "rpibscs_ioctl.h"
#include "rpibscs_var.h"

#define	RPIBSCS_CHUNK	64

static d_open_t		rpibscsOpen;
static d_close_t	rpibscsClose;
static d_read_t		rpibscsRead;
static d_write_t	rpibscsWrite;
static d_ioctl_t	rpibscsIoctl;
static d_poll_t		rpibscsPollDev;

static struct cdevsw rpibscsCdevsw = {
	.d_version = D_VERSION,
	.d_name = "rpibscs",
	.d_open = rpibscsOpen,
	.d_close = rpibscsClose,
	.d_read = rpibscsRead,
	.d_write = rpibscsWrite,
	.d_ioctl = rpibscsIoctl,
	.d_poll = rpibscsPollDev,
};

static int
rpibscsOpen(struct cdev *dev, int oflags, int devtype, struct thread *td)
{
	struct rpibscsSoftc *sc = dev->si_drv1;
	int error = 0;

	mtx_lock(&sc->mtx);
	if (sc->isOpen)
		error = EBUSY;
	else
		sc->isOpen = 1;
	mtx_unlock(&sc->mtx);
	return (error);
}

static int
rpibscsClose(struct cdev *dev, int fflag, int devtype, struct thread *td)
{
	struct rpibscsSoftc *sc = dev->si_drv1;

	mtx_lock(&sc->mtx);
	sc->isOpen = 0;
	mtx_unlock(&sc->mtx);
	return (0);
}

/* Waits for a byte, then hands over what is there; never copies under mtx. */
static int
rpibscsRead(struct cdev *dev, struct uio *uio, int ioflag)
{
	struct rpibscsSoftc *sc = dev->si_drv1;
	uint8_t chunk[RPIBSCS_CHUNK];
	size_t n;
	int error = 0;

	mtx_lock(&sc->mtx);
	while (rpibscsRingUsed(&sc->rx) == 0) {
		if (!sc->enabled) {
			error = ENXIO;
			goto out;
		}
		if ((ioflag & O_NONBLOCK) != 0) {
			error = EWOULDBLOCK;
			goto out;
		}
		error = mtx_sleep(&sc->rx, &sc->mtx, PCATCH, "bscsrd", 0);
		if (error != 0)
			goto out;
	}
	while (uio->uio_resid > 0 && rpibscsRingUsed(&sc->rx) > 0) {
		n = rpibscsRingGetMany(&sc->rx, chunk,
		    MIN(sizeof(chunk), uio->uio_resid));
		mtx_unlock(&sc->mtx);
		error = uiomove(chunk, n, uio);
		mtx_lock(&sc->mtx);
		if (error != 0)
			break;
	}
out:
	mtx_unlock(&sc->mtx);
	return (error);
}

/* Waits for room in the TX ring; bytes go out as the master reads them. */
static int
rpibscsWrite(struct cdev *dev, struct uio *uio, int ioflag)
{
	struct rpibscsSoftc *sc = dev->si_drv1;
	uint8_t chunk[RPIBSCS_CHUNK];
	size_t n;
	int error = 0;

	mtx_lock(&sc->mtx);
	while (uio->uio_resid > 0) {
		while (sc->enabled && rpibscsRingFree(&sc->tx) == 0) {
			if ((ioflag & O_NONBLOCK) != 0) {
				error = EWOULDBLOCK;
				goto out;
			}
			error = mtx_sleep(&sc->tx, &sc->mtx, PCATCH, "bscswr",
			    0);
			if (error != 0)
				goto out;
		}
		if (!sc->enabled) {
			error = ENXIO;
			goto out;
		}
		n = MIN(MIN(sizeof(chunk), uio->uio_resid),
		    rpibscsRingFree(&sc->tx));
		mtx_unlock(&sc->mtx);
		error = uiomove(chunk, n, uio);
		mtx_lock(&sc->mtx);
		if (error != 0)
			goto out;
		/* One opener, so nobody else filled the ring meanwhile. */
		(void)rpibscsRingPutMany(&sc->tx, chunk, n);
	}
out:
	mtx_unlock(&sc->mtx);
	return (error);
}

static int
rpibscsIoctl(struct cdev *dev, u_long cmd, caddr_t data, int fflag,
    struct thread *td)
{
	struct rpibscsSoftc *sc = dev->si_drv1;

	switch (cmd) {
	case RPIBSCS_GETADDR:
		*(uint8_t *)data = sc->address;
		return (0);
	case RPIBSCS_SETADDR:
		return (rpibscsSetAddress(sc, *(uint8_t *)data));
	default:
		return (ENOTTY);
	}
}

static int
rpibscsPollDev(struct cdev *dev, int events, struct thread *td)
{
	struct rpibscsSoftc *sc = dev->si_drv1;
	int revents = 0;

	mtx_lock(&sc->mtx);
	if ((events & (POLLIN | POLLRDNORM)) != 0 &&
	    rpibscsRingUsed(&sc->rx) > 0)
		revents |= events & (POLLIN | POLLRDNORM);
	if ((events & (POLLOUT | POLLWRNORM)) != 0 &&
	    sc->enabled && rpibscsRingFree(&sc->tx) > 0)
		revents |= events & (POLLOUT | POLLWRNORM);
	if (revents == 0)
		selrecord(td, &sc->sel);
	mtx_unlock(&sc->mtx);
	return (revents);
}

int
rpibscsDevCreate(struct rpibscsSoftc *sc)
{
	struct make_dev_args args;

	make_dev_args_init(&args);
	args.mda_devsw = &rpibscsCdevsw;
	args.mda_uid = UID_ROOT;
	args.mda_gid = GID_WHEEL;
	args.mda_mode = 0600;
	args.mda_si_drv1 = sc;
	return (make_dev_s(&args, &sc->cdev, "rpibscs0"));
}

/* Waits for the calls inside the device to return; disable them first. */
void
rpibscsDevDestroy(struct rpibscsSoftc *sc)
{

	if (sc->cdev != NULL) {
		destroy_dev(sc->cdev);
		sc->cdev = NULL;
	}
	seldrain(&sc->sel);
}
