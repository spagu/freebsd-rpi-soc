/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Pin function check.  The module never changes pin muxing: the pins of
 * the controller must already be on alt4, which the user sets with
 * dev.gpio.0.pin.<pin>.function.  The function is read through the gpio
 * driver's own sysctl, which is also how the manual page tells the user
 * to set it.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/proc.h>
#include <sys/sysctl.h>

#include "rpiauxspi_var.h"

int
rpiauxspiPinCheck(device_t dev, uint32_t ctrl, enum rpiauxspiPinRole role,
    uint32_t cs)
{
	char name[48], func[16];
	size_t len = sizeof(func);
	int pin, error;

	pin = rpiauxspiPin(ctrl, role, cs);
	if (pin < 0 || rpiauxspiPinSysctl(name, sizeof(name), pin) != 0)
		return (EINVAL);
	memset(func, 0, sizeof(func));
	error = kernel_sysctlbyname(curthread, name, func, &len, NULL, 0,
	    NULL, 0);
	if (error != 0) {
		device_printf(dev, "cannot read %s (error %d): is the gpio "
		    "driver attached?\n", name, error);
		return (error);
	}
	func[sizeof(func) - 1] = '\0';
	if (!rpiauxspiPinFuncOk(func)) {
		device_printf(dev, "GPIO %d is on function \"%s\", the SPI "
		    "needs alt4; set it with: sysctl %s=alt4\n", pin, func,
		    name);
		return (EIO);
	}
	return (0);
}
