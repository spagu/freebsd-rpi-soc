/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/common/rpisoc_fwtext.c. */

#include <string.h>

#include "check.h"
#include "rpisoc_fwtext.h"

static int
temp(const char *text, int32_t *dK)
{

	return (rpisocTempParse(text, dK));
}

static void
testTemp(void)
{
	int32_t dK = -1;

	/* The Pi 3 B answer [M]: 49.4 C = 322.55 K, rounds to 3226 dK. */
	CHECK(temp("temp=49.4'C", &dK) == 0 && dK == 3226);
	CHECK(temp("temp=49.4'C\n", &dK) == 0 && dK == 3226);
	CHECK(temp("temp=0.0'C", &dK) == 0 && dK == 2732);
	CHECK(temp("temp=50'C", &dK) == 0 && dK == 3232);
	CHECK(temp("temp=50.25'C", &dK) == 0 && dK == 3234);
	CHECK(temp("temp=50.123456'C", &dK) == 0 && dK == 3233);
	CHECK(temp("temp=-10.5'C", &dK) == 0 && dK == 2627);
	CHECK(temp("temp=-273.15'C", &dK) == 0 && dK == 0);
	CHECK(temp("temp=1000'C", &dK) == 0 && dK == 12732);
	CHECK(temp("temp=1000.001'C", &dK) == EINVAL);
	CHECK(temp("temp=1001'C", &dK) == EINVAL);
	CHECK(temp("temp=-273.16'C", &dK) == EINVAL);
	CHECK(temp("temp=-300'C", &dK) == EINVAL);
	CHECK(temp("temp=99999999'C", &dK) == EINVAL);
	CHECK(temp("", &dK) == EINVAL);
	CHECK(temp("tmp=49.4'C", &dK) == EINVAL);
	CHECK(temp("temp=", &dK) == EINVAL);
	CHECK(temp("temp=-", &dK) == EINVAL);
	CHECK(temp("temp=.5'C", &dK) == EINVAL);
	CHECK(temp("temp=49.'C", &dK) == EINVAL);
	CHECK(temp("temp=49.4", &dK) == EINVAL);
	CHECK(temp("temp=49.4'F", &dK) == EINVAL);
	CHECK(temp("temp=49.4'Cx", &dK) == EINVAL);
	CHECK(temp("temp=a'C", &dK) == EINVAL);
	CHECK(temp("temp=1.a'C", &dK) == EINVAL);
	CHECK(temp("temp=1.#'C", &dK) == EINVAL);
	CHECK(temp("temp=#'C", &dK) == EINVAL);
	CHECK(temp("temp=49.4'C \r\n\t", &dK) == 0 && dK == 3226);
}

/* A plausible answer; the real text is [U] until read on a Pi 5. */
static const char adcText[] =
    "  3V7_WL_SW_A current(0)=0.00293A\n"
    "   3V3_SYS_A current(1)=0.09284A\n"
    "  1V8_SYS_A current(2)=0.15000A\n"
    " 3V3_SYS_V volt(8)=3.31200V\n"
    "EXT5V_V volt(24)=4.96480V\n"
    "BATT_V volt(25)=0.00000V\n";

static void
testAdcParse(void)
{
	struct rpisocAdcRail rails[RPISOC_ADC_RAILS_MAX];
	size_t n = 99;

	CHECK(rpisocAdcParse(adcText, rails, RPISOC_ADC_RAILS_MAX, &n) == 0);
	CHECK(n == 6);
	CHECK(strcmp(rails[0].name, "3V7_WL_SW_A") == 0 &&
	    rails[0].kind == RPISOC_ADC_CURRENT && rails[0].milli == 3);
	CHECK(rails[1].milli == 93 && rails[2].milli == 150);
	CHECK(strcmp(rails[3].name, "3V3_SYS_V") == 0 &&
	    rails[3].kind == RPISOC_ADC_VOLT && rails[3].milli == 3312);
	CHECK(strcmp(rails[4].name, "EXT5V_V") == 0 && rails[4].milli == 4965);
	CHECK(rails[5].milli == 0);

	/* Room for two only: the rest is dropped, not an error. */
	CHECK(rpisocAdcParse(adcText, rails, 2, &n) == 0 && n == 2);
	CHECK(rpisocAdcParse(adcText, rails, 0, &n) == EINVAL && n == 0);
}

static void
testAdcTolerance(void)
{
	struct rpisocAdcRail rails[8];
	size_t n;

	/* Unknown names are taken, junk lines and a repeat are skipped. */
	CHECK(rpisocAdcParse("garbage\n"
	    "NEW_RAIL_V volt(3)=1.5V\n"
	    "NEW_RAIL_V volt(3)=2.5V\n"
	    "\n"
	    "X current(1)=-0.5A\r\n", rails, 8, &n) == 0 && n == 2);
	CHECK(strcmp(rails[0].name, "NEW_RAIL_V") == 0 &&
	    rails[0].milli == 1500);
	CHECK(rails[1].kind == RPISOC_ADC_CURRENT && rails[1].milli == -500);
	/* A last line without a newline. */
	CHECK(rpisocAdcParse("A_V volt(1)=1V", rails, 8, &n) == 0 && n == 1 &&
	    rails[0].milli == 1000);
	/* Rounding by the fourth decimal. */
	CHECK(rpisocAdcParse("A_V volt(1)=1.0005V\nB_V volt(2)=1.0004V\n"
	    "C_V volt(3)=1.00049999V\n", rails, 8, &n) == 0 && n == 3);
	CHECK(rails[0].milli == 1001 && rails[1].milli == 1000 &&
	    rails[2].milli == 1000);
	/* Unit and word must agree; shape errors of every part. */
	CHECK(rpisocAdcParse("A_V volt(1)=1.0A\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_A current(1)=1.0V\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V amps(1)=1.0A\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(x)=1.0V\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(1)1.0V\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(1]=1.0V\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(1)=\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(1)=1.V\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(1)=-V\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(1)=1.0V junk\n", rails, 8, &n) ==
	    EINVAL);
	CHECK(rpisocAdcParse("A_V volt(1)=9999999V\n", rails, 8, &n) ==
	    EINVAL);
	CHECK(rpisocAdcParse("A_V volt(1)=x\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(1)=#\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(1)=1.x\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(a)=1V\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(#)=1V\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(1)=1.0\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V volt(1\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V \n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A_V\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("A-V volt(1)=1V\n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("   \n", rails, 8, &n) == EINVAL);
	CHECK(rpisocAdcParse("", rails, 8, &n) == EINVAL && n == 0);
	/* A name of 23 characters fits, 24 does not. */
	CHECK(rpisocAdcParse("AAAAAAAAAAAAAAAAAAAAAAA_V volt(1)=1V\n", rails,
	    8, &n) == EINVAL);
	CHECK(rpisocAdcParse("AAAAAAAAAAAAAAAAAAAAAV volt(1)=1V\n", rails, 8,
	    &n) == 0);
	/* Tab separators, a trailing blank and carriage return. */
	CHECK(rpisocAdcParse("\tA_V\tvolt(1)=1V \r\n", rails, 8, &n) == 0);
}

static void
testAdcFind(void)
{
	enum rpisocAdcKind kind;
	int32_t milli = 0;

	CHECK(rpisocAdcFind(adcText, "EXT5V_V", &kind, &milli) == 0 &&
	    kind == RPISOC_ADC_VOLT && milli == 4965);
	CHECK(rpisocAdcFind(adcText, "3V3_SYS_A", &kind, &milli) == 0 &&
	    kind == RPISOC_ADC_CURRENT && milli == 93);
	CHECK(rpisocAdcFind(adcText, "3V3_SYS", &kind, &milli) == ENOENT);
	CHECK(rpisocAdcFind(adcText, "NOPE_V", &kind, &milli) == ENOENT);
	CHECK(rpisocAdcFind(adcText, "", &kind, &milli) == EINVAL);
	CHECK(rpisocAdcFind("", "A_V", &kind, &milli) == ENOENT);
	CHECK(rpisocAdcFind("junk A_V volt(1)=1V", "A_V", &kind, &milli) ==
	    ENOENT);
}

static void
testAdcBase(void)
{
	char out[RPISOC_ADC_NAME_MAX];

	CHECK(rpisocAdcBase("3V3_SYS_V", out, sizeof(out)) == 7 &&
	    strcmp(out, "3V3_SYS") == 0);
	CHECK(rpisocAdcBase("3V3_SYS_A", out, sizeof(out)) == 7);
	CHECK(rpisocAdcBase("BATT_V", out, sizeof(out)) == 4 &&
	    strcmp(out, "BATT") == 0);
	CHECK(rpisocAdcBase("RAIL", out, sizeof(out)) == 4 &&
	    strcmp(out, "RAIL") == 0);
	CHECK(rpisocAdcBase("RAIL_X", out, sizeof(out)) == 6);
	CHECK(rpisocAdcBase("_V", out, sizeof(out)) == 2 &&
	    strcmp(out, "_V") == 0);
	CHECK(rpisocAdcBase("V", out, sizeof(out)) == 1);
	CHECK(rpisocAdcBase("3V3_SYS_V", out, 7) == 0);
	CHECK(rpisocAdcBase("3V3_SYS_V", out, 8) == 7);
	CHECK(rpisocAdcBase("ABCD", out, 4) == 0);
}

int
main(void)
{

	testTemp();
	testAdcParse();
	testAdcTolerance();
	testAdcFind();
	testAdcBase();
	return (CHECK_DONE("test_fwtext"));
}
