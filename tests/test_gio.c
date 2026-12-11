/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rpigio/rpigio_rule.c. */

#include <errno.h>
#include <string.h>

#include "check.h"
#include "rpigio_rule.h"

/* PWR_GPIO input, everything else output: the layout the board should show. */
#define	DIR_OK		(1u << RPIGIO_PIN_PWR)
#define	WL		(1u << RPIGIO_PIN_WL_ON)
#define	BT		(1u << RPIGIO_PIN_BT_ON)
#define	PWR		(1u << RPIGIO_PIN_PWR)

static void
testLayout(void)
{

	CHECK(rpigioLayoutOk(DIR_OK));
	CHECK(rpigioLayoutOk(DIR_OK | 0x3u));	/* other pins are not looked at */
	CHECK(!rpigioLayoutOk(0));		/* PWR_GPIO an output */
	CHECK(!rpigioLayoutOk(DIR_OK | WL));
	CHECK(rpigioLayoutOk(DIR_OK | BT));	/* BT_ON input or output */
	CHECK(rpigioLayoutOk(0xefffffffu));	/* as measured on the board */
	CHECK(!rpigioLayoutOk(0xefffffffu & ~PWR));
	CHECK(!rpigioLayoutOk(0xffffffffu));
}

static void
testWord(void)
{
	uint32_t data = WL | BT | PWR;

	CHECK(rpigioWord(data, RPIGIO_PIN_BT_ON, false) == (WL | PWR));
	CHECK(rpigioWord(data, RPIGIO_PIN_BT_ON, true) == data);
	CHECK(rpigioWord(data, RPIGIO_PIN_WL_ON, false) == (BT | PWR));
	CHECK(rpigioWord(0, RPIGIO_PIN_BT_ON, true) == BT);
}

static void
testWriteOk(void)
{
	uint32_t data = WL | BT | PWR;

	/* A clean store and read-back, either way, either pin. */
	CHECK(rpigioWriteOk(data, data & ~BT, DIR_OK, RPIGIO_PIN_BT_ON, false));
	CHECK(rpigioWriteOk(data & ~BT, data, DIR_OK, RPIGIO_PIN_BT_ON, true));
	CHECK(rpigioWriteOk(data, data & ~WL, DIR_OK, RPIGIO_PIN_WL_ON, false));
	/* The store did not take. */
	CHECK(!rpigioWriteOk(data, data, DIR_OK, RPIGIO_PIN_BT_ON, false));
	CHECK(!rpigioWriteOk(data & ~BT, data & ~BT, DIR_OK,
	    RPIGIO_PIN_BT_ON, true));
	/* The other settable output moved: another writer. */
	CHECK(!rpigioWriteOk(data, data & ~(WL | BT), DIR_OK,
	    RPIGIO_PIN_BT_ON, false));
	/* Any other output moved. */
	CHECK(!rpigioWriteOk(data, (data & ~BT) | 1u, DIR_OK,
	    RPIGIO_PIN_BT_ON, false));
	/* The power button (an input) moved on its own: not a conflict. */
	CHECK(rpigioWriteOk(data, data & ~(BT | PWR), DIR_OK,
	    RPIGIO_PIN_BT_ON, false));
	/* The pin itself is compared even if its direction bit says input. */
	CHECK(!rpigioWriteOk(0, 0, BT, RPIGIO_PIN_BT_ON, true));
}

static void
testDir(void)
{
	uint32_t dir = 0xefffffffu;

	CHECK(rpigioDirWord(dir, RPIGIO_PIN_BT_ON) == 0xcfffffffu);
	CHECK(rpigioDirWord(0xcfffffffu, RPIGIO_PIN_BT_ON) == 0xcfffffffu);
	/* No other pin's direction is ever changed. */
	CHECK(rpigioDirWord(dir, RPIGIO_PIN_WL_ON) == dir);
	CHECK(rpigioDirWord(dir, RPIGIO_PIN_PWR) == dir);

	CHECK(rpigioDirOk(dir, 0xcfffffffu, RPIGIO_PIN_BT_ON));
	CHECK(rpigioDirOk(0xcfffffffu, 0xcfffffffu, RPIGIO_PIN_BT_ON));
	CHECK(!rpigioDirOk(dir, dir, RPIGIO_PIN_BT_ON));	/* did not take */
	CHECK(!rpigioDirOk(dir, 0xcffffffeu, RPIGIO_PIN_BT_ON)); /* another bit */
	CHECK(!rpigioDirOk(dir, 0x8fffffffu, RPIGIO_PIN_BT_ON));
	CHECK(!rpigioDirOk(dir, 0xefffffffu & ~PWR & 0xcfffffffu,
	    RPIGIO_PIN_BT_ON));
	CHECK(!rpigioDirOk(dir, 0xffffffffu, RPIGIO_PIN_WL_ON));
	CHECK(!rpigioDirOk(dir, dir, RPIGIO_PIN_PWR));	/* no output made */
}

static void
testCaps(void)
{
	uint32_t pin;

	CHECK(rpigioPinCaps(28) == RPIGIO_CAP_OUTPUT);
	CHECK(rpigioPinCaps(29) == (RPIGIO_CAP_INPUT | RPIGIO_CAP_OUTPUT));
	CHECK(rpigioPinCaps(20) == RPIGIO_CAP_INPUT);
	for (pin = 0; pin < RPIGIO_NPINS; pin++)
		if (pin != 20 && pin != 28 && pin != 29)
			CHECK(rpigioPinCaps(pin) == 0);
	CHECK(rpigioPinCaps(RPIGIO_NPINS) == 0);

	CHECK(rpigioSetFlags(29, RPIGIO_CAP_OUTPUT) == 0);
	CHECK(rpigioSetFlags(29, RPIGIO_CAP_INPUT) == 0);
	CHECK(rpigioSetFlags(28, RPIGIO_CAP_INPUT) == EINVAL);
	CHECK(rpigioSetFlags(28, RPIGIO_CAP_OUTPUT) == 0);
	CHECK(rpigioSetFlags(20, RPIGIO_CAP_INPUT) == 0);
	CHECK(rpigioSetFlags(29, 0) == EINVAL);
	CHECK(rpigioSetFlags(29, RPIGIO_CAP_INPUT | RPIGIO_CAP_OUTPUT) == EINVAL);
	CHECK(rpigioSetFlags(29, RPIGIO_CAP_OUTPUT | 0x800) == EINVAL);
	CHECK(rpigioSetFlags(20, RPIGIO_CAP_OUTPUT) == EINVAL);
	CHECK(rpigioSetFlags(0, RPIGIO_CAP_OUTPUT) == EINVAL);
}

static void
testName(void)
{
	char name[RPIGIO_NAME_LEN];

	rpigioPinName(28, name, sizeof(name));
	CHECK(strcmp(name, "WL_ON") == 0);
	rpigioPinName(29, name, sizeof(name));
	CHECK(strcmp(name, "BT_ON") == 0);
	rpigioPinName(20, name, sizeof(name));
	CHECK(strcmp(name, "PWR_GPIO") == 0);
	rpigioPinName(7, name, sizeof(name));
	CHECK(strcmp(name, "gio7") == 0);
}

static void
testStateText(void)
{
	char buf[RPIGIO_TEXT_LEN];

	rpigioStateText(buf, sizeof(buf), RPIGIO_STATE_OK, 0x30100000u,
	    0x00100000u);
	CHECK(strcmp(buf, "attached: data 0x30100000 dir 0x00100000") == 0);
	rpigioStateText(buf, sizeof(buf), RPIGIO_STATE_CHECK, 5, 6);
	CHECK(strcmp(buf, "check mode, nothing written: "
	    "data 0x00000005 dir 0x00000006") == 0);
	rpigioStateText(buf, sizeof(buf), RPIGIO_STATE_READONLY, 1, 2);
	CHECK(strcmp(buf, "read-only, layout not as expected: "
	    "data 0x00000001 dir 0x00000002") == 0);
	rpigioStateText(buf, sizeof(buf), RPIGIO_STATE_FAILED, 3, 4);
	CHECK(strcmp(buf, "failed: before 0x00000003 after 0x00000004") == 0);
	CHECK(strlen(buf) < sizeof(buf));
	CHECK(strlen("read-only, layout not as expected: "
	    "data 0xffffffff dir 0xffffffff") < RPIGIO_TEXT_LEN);
}

int
main(void)
{

	testLayout();
	testWord();
	testWriteOk();
	testDir();
	testCaps();
	testName();
	testStateText();
	return (CHECK_DONE("test_gio"));
}
