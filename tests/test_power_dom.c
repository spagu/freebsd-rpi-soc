/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rpipower/rpipower_dom.c. */

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "check.h"
#include "rpipower_dom.h"

static void
testTable(void)
{
	const struct rpipowerDom *d;
	size_t i, j, n = rpipowerDomCount();

	CHECK(n == RPIPOWER_DOM_MAX && n == 11);
	for (i = 0; i < n; i++) {
		d = rpipowerDomAt(i);
		CHECK(d != NULL && d->id == i && d->name != NULL);
		CHECK(d != NULL && rpipowerDomById(d->id) == d);
	}
	CHECK(rpipowerDomAt(n) == NULL);
	CHECK(rpipowerDomAt((size_t)-1) == NULL);
	CHECK(rpipowerDomById(11) == NULL && rpipowerDomById(0xffffffffu) == NULL);

	d = rpipowerDomById(0);
	CHECK(d != NULL && strcmp(d->name, "sdcard") == 0 && d->critical);
	d = rpipowerDomById(3);
	CHECK(d != NULL && strcmp(d->name, "usb") == 0 && !d->critical);
	d = rpipowerDomById(8);
	CHECK(d != NULL && strcmp(d->name, "ccp2tx") == 0 && !d->critical);
	/* Unnamed by the vendor: named by number. */
	d = rpipowerDomById(9);
	CHECK(d != NULL && strcmp(d->name, "id9") == 0 && !d->critical);
	d = rpipowerDomById(10);
	CHECK(d != NULL && strcmp(d->name, "id10") == 0 && !d->critical);

	/* Names are unique: they are sysctl node names.  Only id 0 is critical. */
	for (i = 0; i < n; i++) {
		CHECK(rpipowerDomAt(i)->critical == (i == 0));
		for (j = i + 1; j < n; j++)
			CHECK(strcmp(rpipowerDomAt(i)->name,
			    rpipowerDomAt(j)->name) != 0);
	}
}

static void
testMask(void)
{

	CHECK(rpipowerDomInMask(0x1ffu, 0) && rpipowerDomInMask(0x1ffu, 8));
	CHECK(!rpipowerDomInMask(0x1ffu, 9));
	CHECK(rpipowerDomInMask(0x7ffu, 9) && rpipowerDomInMask(0x7ffu, 10));
	CHECK(!rpipowerDomInMask(0x7ffu, 11));
	CHECK(!rpipowerDomInMask(0, 0));
	CHECK(rpipowerDomInMask(0x80000000u, 31));
	CHECK(!rpipowerDomInMask(0xffffffffu, 32));
	CHECK(!rpipowerDomInMask(0xffffffffu, 0xffffffffu));
}

static void
testCheckSet(void)
{
	const struct rpipowerDom *sd = rpipowerDomById(0);
	const struct rpipowerDom *usb = rpipowerDomById(3);

	/* Control off: nothing may change, either way. */
	CHECK(rpipowerDomCheckSet(usb, 0, true) == EPERM);
	CHECK(rpipowerDomCheckSet(usb, 0, false) == EPERM);
	CHECK(rpipowerDomCheckSet(sd, 0, true) == EPERM);
	/* Control on: critical domains cannot be switched off. */
	CHECK(rpipowerDomCheckSet(usb, 1, true) == 0);
	CHECK(rpipowerDomCheckSet(usb, 1, false) == 0);
	CHECK(rpipowerDomCheckSet(sd, 1, true) == 0);
	CHECK(rpipowerDomCheckSet(sd, 1, false) == EBUSY);
	CHECK(rpipowerDomCheckSet(usb, -1, false) == 0);
}

static void
testRestore(void)
{
	struct rpipowerDomMemo m;

	/* Never changed: leave it, whatever the state. */
	m.initialOn = true; m.changed = false;
	CHECK(!rpipowerDomNeedsRestore(&m, false));
	CHECK(!rpipowerDomNeedsRestore(&m, true));
	/* Changed and still different: put it back. */
	m.changed = true;
	CHECK(rpipowerDomNeedsRestore(&m, false));
	m.initialOn = false;
	CHECK(rpipowerDomNeedsRestore(&m, true));
	/* Changed but back to the original: nothing to do. */
	CHECK(!rpipowerDomNeedsRestore(&m, false));
	m.initialOn = true;
	CHECK(!rpipowerDomNeedsRestore(&m, true));
}

int
main(void)
{

	testTable();
	testMask();
	testCheckSet();
	testRestore();
	return (CHECK_DONE("test_power_dom"));
}
