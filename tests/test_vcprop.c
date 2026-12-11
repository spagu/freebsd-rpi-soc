/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for tools/vcprop_msg.c. */

#define	_POSIX_C_SOURCE	200809L

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "rpipower_prop.h"
#include "vcprop_gencmd.h"
#include "vcprop_msg.h"

static void
testTags(void)
{
	const struct vcpropTag *t;
	size_t i;

	for (i = 0; vcpropTagAt(i) != NULL; i++)
		CHECK(vcpropTagFind(vcpropTagAt(i)->name) == vcpropTagAt(i));
	CHECK(i == 17);

	t = vcpropTagFind("get_power_state");
	CHECK(t != NULL && t->tag == RPIPOWER_TAG_GET_POWER_STATE);
	CHECK(vcpropTagFind("0x20001") == t);
	CHECK(vcpropTagFind("131073") == t);
	CHECK(vcpropTagFind("get_timing")->tag == 0x00020002u);
	CHECK(vcpropTagFind("1")->tag == 0x00000001u);

	/* Board and customer OTP read tags, vendor numbers. */
	CHECK(vcpropTagFind("get_board_model")->tag == 0x00010001u);
	CHECK(vcpropTagFind("get_board_revision")->tag == 0x00010002u);
	CHECK(vcpropTagFind("get_board_mac")->tag == 0x00010003u);
	CHECK(vcpropTagFind("0x10004")->tag == 0x00010004u);
	CHECK(vcpropTagFind("get_customer_otp")->tag == 0x00030021u);
	CHECK(vcpropTagFind("get_customer_otp")->valWords == 0);
	CHECK(vcpropTagFind("get_board_serial")->valWords ==
	    VCPROP_FIXED_WORDS);

	/* Write tags, unknown names, numbers out of range. */
	CHECK(vcpropTagFind("0x28001") == NULL);
	CHECK(vcpropTagFind("set_power_state") == NULL);
	CHECK(vcpropTagFind("0x30058") == NULL);
	/* No OTP write, lock or customer MAC set tag, by number or name. */
	CHECK(vcpropTagFind("0x38021") == NULL);
	CHECK(vcpropTagFind("0x00038021") == NULL);
	CHECK(vcpropTagFind("0x38082") == NULL);
	CHECK(vcpropTagFind("set_customer_otp") == NULL);
	CHECK(vcpropTagFind("") == NULL);
	CHECK(vcpropTagFind("-1") == NULL);
	CHECK(vcpropTagFind("+1") == NULL);
	CHECK(vcpropTagFind("0x100000001") == NULL);
	CHECK(vcpropTagFind("99999999999999999999999") == NULL);
	CHECK(vcpropTagFind("1x") == NULL);
}

static void
testParseArgs(void)
{
	struct vcpropRequest rq;
	char *none[] = { "get_power_state" };
	char *one[] = { "get_power_state", "3" };
	char *two[] = { "0x20001", "8", "0xffffffff" };
	char *three[] = { "get_power_state", "1", "2", "3" };
	char *bad[] = { "get_power_state", "x" };
	char *big[] = { "get_power_state", "0x100000000" };
	char *unknown[] = { "set_power_state", "3", "1" };
	char *otp[] = { "get_customer_otp", "2", "3" };
	char *otpAll[] = { "0x30021", "0", "8" };
	char *otpLast[] = { "get_customer_otp", "7", "1" };
	char *otpNone[] = { "get_customer_otp" };
	char *otpOne[] = { "get_customer_otp", "0" };
	char *otpRows0[] = { "get_customer_otp", "0", "0" };
	char *otpRows9[] = { "get_customer_otp", "0", "9" };
	char *otpOver[] = { "get_customer_otp", "6", "3" };
	char *otpStart[] = { "get_customer_otp", "9", "1" };
	char *otpHuge[] = { "get_customer_otp", "0xffffffff", "2" };

	CHECK(vcpropParseArgs(0, none, &rq) == EINVAL);
	CHECK(vcpropParseArgs(1, none, &rq) == 0);
	CHECK(rq.tag == 0x00020001u && rq.reqWords == 0 &&
	    rq.valWords == VCPROP_FIXED_WORDS);
	CHECK(vcpropParseArgs(2, one, &rq) == 0);
	CHECK(rq.reqWords == 1 && rq.req[0] == 3 && rq.req[1] == 0);
	CHECK(vcpropParseArgs(3, two, &rq) == 0);
	CHECK(rq.reqWords == 2 && rq.req[0] == 8 &&
	    rq.req[1] == 0xffffffffu);
	CHECK(vcpropParseArgs(4, three, &rq) == E2BIG);
	CHECK(vcpropParseArgs(2, bad, &rq) == EINVAL);
	CHECK(vcpropParseArgs(2, big, &rq) == EINVAL);
	CHECK(vcpropParseArgs(3, unknown, &rq) == ENOENT);

	/* Customer OTP: start and rows, the buffer is 2 + rows words. */
	CHECK(vcpropParseArgs(3, otp, &rq) == 0);
	CHECK(rq.tag == 0x00030021u && rq.reqWords == 2 &&
	    rq.req[0] == 2 && rq.req[1] == 3 && rq.valWords == 5);
	CHECK(vcpropParseArgs(3, otpAll, &rq) == 0 && rq.valWords == 10);
	CHECK(vcpropParseArgs(3, otpLast, &rq) == 0 && rq.valWords == 3);
	CHECK(vcpropParseArgs(1, otpNone, &rq) == EINVAL);
	CHECK(vcpropParseArgs(2, otpOne, &rq) == EINVAL);
	CHECK(vcpropParseArgs(3, otpRows0, &rq) == EINVAL);
	CHECK(vcpropParseArgs(3, otpRows9, &rq) == EINVAL);
	CHECK(vcpropParseArgs(3, otpOver, &rq) == EINVAL);
	CHECK(vcpropParseArgs(3, otpStart, &rq) == EINVAL);
	CHECK(vcpropParseArgs(3, otpHuge, &rq) == EINVAL);
}

/* A reply as the kernel hands it back: response bit 31 of len cleared. */
static void
fillReply(uint32_t *buf, uint32_t tag, uint32_t id, uint32_t state)
{
	uint32_t req[1] = { id };

	CHECK(rpifreqPropBuild(buf, VCPROP_MSG_WORDS, tag, req, 1,
	    VCPROP_FIXED_WORDS) == 32);
	buf[1] = RPIFREQ_CODE_RESPONSE_OK;
	buf[4] = 8;
	buf[5] = id;
	buf[6] = state;
}

static void
testDecode(void)
{
	uint32_t buf[24];
	struct vcpropReply rp;

	fillReply(buf, 0x00020001u, 3, 1);
	CHECK(vcpropDecode(buf, VCPROP_MSG_WORDS, &rp) == 0);
	CHECK(rp.tag == 0x00020001u && rp.code == 0x80000000u);
	CHECK(rp.valBytes == 8 && rp.len == 8 && rp.valWords == 2);
	CHECK(rp.val[0] == 3 && rp.val[1] == 1);

	/* One-word value buffer; a longer one is cut to VCPROP_VAL_WORDS. */
	buf[3] = 4;
	CHECK(vcpropDecode(buf, VCPROP_MSG_WORDS, &rp) == 0 &&
	    rp.valWords == 1 && rp.val[0] == 3 && rp.val[1] == 0);
	buf[0] = 48;
	buf[3] = 20;
	CHECK(vcpropDecode(buf, 12, &rp) == 0 && rp.valWords == 5);
	buf[0] = 96;
	buf[3] = 48;
	CHECK(vcpropDecode(buf, 24, &rp) == 0 &&
	    rp.valWords == VCPROP_VAL_WORDS);

	/* Sizes that do not fit. */
	memset(buf, 0, sizeof(buf));
	fillReply(buf, 0x00020001u, 3, 1);
	CHECK(vcpropDecode(buf, RPIFREQ_HDR_WORDS, &rp) == EINVAL);
	buf[0] = 30;
	CHECK(vcpropDecode(buf, VCPROP_MSG_WORDS, &rp) == EINVAL);
	buf[0] = 20;
	CHECK(vcpropDecode(buf, VCPROP_MSG_WORDS, &rp) == EINVAL);
	buf[0] = 68;
	CHECK(vcpropDecode(buf, VCPROP_MSG_WORDS, &rp) == EINVAL);
	buf[0] = 32;
	buf[3] = 12;
	CHECK(vcpropDecode(buf, VCPROP_MSG_WORDS, &rp) == EINVAL);
}

static void
testFormat(void)
{
	struct vcpropReply rp = {
		.tag = 0x00020001u, .code = 0x80000000u, .valBytes = 8,
		.len = 8, .val = { 3, 1 }, .valWords = 2,
	};
	const char *full = "tag=0x00020001 code=0x80000000 size=8 "
	    "len=0x00000008 val=0x00000003 0x00000001";
	char out[128];

	CHECK(vcpropFormat(&rp, out, sizeof(out)) == 0);
	CHECK(strcmp(out, full) == 0);
	rp.valWords = 0;
	CHECK(vcpropFormat(&rp, out, sizeof(out)) == 0);
	CHECK(strcmp(out, "tag=0x00020001 code=0x80000000 size=8 "
	    "len=0x00000008 val=") == 0);

	/* Too short: in the header, in the values, one byte short. */
	rp.valWords = 2;
	CHECK(vcpropFormat(&rp, out, 10) == ENOSPC);
	CHECK(vcpropFormat(&rp, out, 70) == ENOSPC);
	CHECK(vcpropFormat(&rp, out, strlen(full)) == ENOSPC);
	CHECK(vcpropFormat(&rp, out, strlen(full) + 1) == 0);
}

static void
testDescribe(void)
{
	struct vcpropReply rp;
	char out[64], line[256];
	uint8_t mac[8] = { 0xd8, 0x3a, 0xdd, 0x01, 0x02, 0x0f, 0, 0 };

	memset(&rp, 0, sizeof(rp));
	rp.tag = VCPROP_TAG_GET_BOARD_MAC;
	rp.valWords = 2;
	memcpy(rp.val, mac, sizeof(mac));
	CHECK(vcpropDescribe(&rp, out, sizeof(out)) == 0);
	CHECK(strcmp(out, "mac=d8:3a:dd:01:02:0f") == 0);

	rp.tag = VCPROP_TAG_GET_BOARD_SERIAL;
	rp.val[0] = 0x1234abcdu;
	rp.val[1] = 0;
	CHECK(vcpropDescribe(&rp, out, sizeof(out)) == 0);
	CHECK(strcmp(out, "serial=00000000" "1234abcd") == 0);

	rp.tag = 0x00020001u;
	CHECK(vcpropDescribe(&rp, out, sizeof(out)) == ENOENT);
	rp.tag = VCPROP_TAG_GET_BOARD_MAC;
	rp.valWords = 1;
	CHECK(vcpropDescribe(&rp, out, sizeof(out)) == ENOENT);

	/* The longest reply line fits the buffer vcpropRun() uses. */
	memset(&rp, 0, sizeof(rp));
	rp.valWords = VCPROP_VAL_WORDS;
	rp.valBytes = VCPROP_VAL_WORDS * 4;
	CHECK(vcpropFormat(&rp, line, sizeof(line)) == 0);
	CHECK(strlen(line) < 180);
}

/* What the fake transfer does with the message. */
struct fakeXfer {
	int		error;		/* returned when not 0 */
	uint32_t	size;		/* word 0 of the reply */
	uint32_t	code;
	uint32_t	tagXor;		/* flips the tag in the reply */
	bool		useVals;	/* reply words 5 and 6 are v0, v1 */
	uint32_t	v0, v1;
	uint32_t	sent[VCPROP_MSG_WORDS];
	int		calls;
};

static int
fakeXfer(void *ctx, uint32_t *buf)
{
	struct fakeXfer *f = ctx;

	f->calls++;
	memcpy(f->sent, buf, sizeof(f->sent));
	if (f->error != 0)
		return (f->error);
	buf[0] = f->size;
	buf[1] = f->code;
	buf[2] ^= f->tagXor;
	buf[4] = 8;
	buf[6] = 2;
	if (f->useVals) {
		buf[5] = f->v0;
		buf[6] = f->v1;
	}
	return (0);
}

struct runOut {
	char	*out;
	char	*err;
	int	rc;
};

static void
runFree(struct runOut *r)
{

	free(r->out);
	free(r->err);
}

static struct runOut
run(int argc, char **argv, struct fakeXfer *f)
{
	struct runOut r;
	size_t outLen, errLen;
	FILE *out, *err;

	out = open_memstream(&r.out, &outLen);
	err = open_memstream(&r.err, &errLen);
	r.rc = vcpropRun(argc, argv, out, err, fakeXfer, f);
	fclose(out);
	fclose(err);
	return (r);
}

static struct fakeXfer
fakeOk(void)
{
	struct fakeXfer f;

	memset(&f, 0, sizeof(f));
	f.size = VCPROP_MSG_WORDS * 4;
	f.code = RPIFREQ_CODE_RESPONSE_OK;
	return (f);
}

static void
testRun(void)
{
	char *list[] = { "-l" };
	char *help[] = { "-h" };
	char *probe[] = { "get_power_state", "11", "0xffffffff" };
	char *write[] = { "0x28001", "11", "1" };
	char *bad[] = { "get_power_state", "eleven" };
	char *unknown[] = { "unknown" };
	char *unknownWords[] = { "unknown", "1" };
	char *unknownNum[] = { "0xf0001" };
	char *setTags[] = { "0x38021", "0x38082", "set_customer_otp" };
	char *otpBad[] = { "get_customer_otp", "7", "2" };
	char *otpRead[] = { "get_customer_otp", "4", "3" };
	char *mac[] = { "get_board_mac" };
	char *serial[] = { "get_board_serial" };
	size_t i;
	struct fakeXfer f;
	struct runOut r;

	f = fakeOk();
	r = run(1, list, &f);
	CHECK(r.rc == 0 && f.calls == 0);
	CHECK(strstr(r.out, "get_power_state 0x00020001\n") != NULL);
	CHECK(strstr(r.out, "get_max_temperature 0x0003000a\n") != NULL);
	CHECK(strstr(r.out, "unknown 0x000f0001\n") != NULL);
	CHECK(strstr(r.out, "gencmd 0x00030080\n") != NULL);
	CHECK(strstr(r.out, "get_board_serial 0x00010004\n") != NULL);
	CHECK(strstr(r.out, "get_customer_otp 0x00030021\n") != NULL);
	CHECK(strstr(r.out, "0x00038021") == NULL);
	runFree(&r);

	/* Usage: no arguments, an option, a write tag, a bad word. */
	r = run(0, NULL, &f);
	CHECK(r.rc == 2 && strstr(r.err, "usage:") != NULL);
	runFree(&r);
	r = run(1, help, &f);
	CHECK(r.rc == 2 && r.out[0] == '\0');
	runFree(&r);
	r = run(3, write, &f);
	CHECK(r.rc == 2 && strstr(r.err, "not a read tag") != NULL);
	runFree(&r);
	r = run(2, bad, &f);
	CHECK(r.rc == 2 && strstr(r.err, "bad or too many") != NULL);
	runFree(&r);
	CHECK(f.calls == 0);

	/* The message sent, and the reply printed. */
	r = run(3, probe, &f);
	CHECK(r.rc == 0 && r.err[0] == '\0');
	CHECK(f.sent[0] == 32 && f.sent[1] == 0 &&
	    f.sent[2] == 0x00020001u && f.sent[3] == 8 && f.sent[4] == 8 &&
	    f.sent[5] == 11 && f.sent[6] == 0xffffffffu && f.sent[7] == 0);
	CHECK(strcmp(r.out, "tag=0x00020001 code=0x80000000 size=8 "
	    "len=0x00000008 val=0x0000000b 0x00000002\n") == 0);
	runFree(&r);

	/* OTP set, lock and customer MAC set tags are never sent. */
	f = fakeOk();
	for (i = 0; i < 3; i++) {
		char *setTag[] = { setTags[i], "0", "1" };

		r = run(3, setTag, &f);
		CHECK(r.rc == 2 && f.calls == 0 &&
		    strstr(r.err, "not a read tag") != NULL);
		runFree(&r);
	}
	r = run(3, otpBad, &f);
	CHECK(r.rc == 2 && f.calls == 0);
	runFree(&r);

	/* Customer OTP read: buffer of 2 + rows words, request {start, rows}. */
	r = run(3, otpRead, &f);
	CHECK(r.rc == 0 && f.sent[0] == 44 && f.sent[2] == 0x00030021u &&
	    f.sent[3] == 20 && f.sent[4] == 8 && f.sent[5] == 4 &&
	    f.sent[6] == 3 && f.sent[7] == 0 && f.sent[10] == 0);
	CHECK(strstr(r.out, "tag=0x00030021 code=0x80000000 size=20 ") != NULL);
	runFree(&r);

	/* MAC and serial: the raw line, then the readable one. */
	f = fakeOk();
	f.useVals = true;
	f.v0 = 0x01dd3ad8u;
	f.v1 = 0x00000f02u;
	r = run(1, mac, &f);
	CHECK(r.rc == 0 && f.sent[2] == 0x00010003u && f.sent[3] == 8);
	CHECK(strstr(r.out, "val=0x01dd3ad8 0x00000f02\n") != NULL);
	CHECK(strstr(r.out, "mac=d8:3a:dd:01:02:0f\n") != NULL);
	runFree(&r);
	f.v0 = 0x1234abcdu;
	f.v1 = 0;
	r = run(1, serial, &f);
	CHECK(r.rc == 0 && strstr(r.out, "serial=000000001234abcd\n") != NULL);
	runFree(&r);
	f = fakeOk();

	/* gencmd goes to vcprop_gencmd.c; the tag is not a table tag. */
	{
		char *gc[] = { "gencmd", "measure_temp", "pmic" };
		char *gcSet[] = { "gencmd", "set_logging" };
		char *gcNone[] = { "gencmd" };
		char *gcRaw[] = { "0x30080", "0" };

		f = fakeOk();
		f.size = VCPROP_GENCMD_MSG_WORDS * 4;
		r = run(3, gc, &f);
		CHECK(r.rc == 0 && f.calls == 1 && f.sent[2] == 0x00030080u);
		runFree(&r);
		f = fakeOk();
		r = run(2, gcSet, &f);
		CHECK(r.rc == 2 && f.calls == 0);
		runFree(&r);
		r = run(1, gcNone, &f);
		CHECK(r.rc == 2 && f.calls == 0 &&
		    strstr(r.err, "usage: vcprop gencmd") != NULL);
		runFree(&r);
		r = run(2, gcRaw, &f);
		CHECK(r.rc == 2 && f.calls == 0);
		runFree(&r);
	}

	/* The unknown probe: reply back, EIO, another error, no extras. */
	f = fakeOk();
	r = run(1, unknown, &f);
	CHECK(r.rc == 0 && f.calls == 1 && f.sent[2] == VCPROP_UNKNOWN_TAG &&
	    f.sent[4] == 0);
	CHECK(strstr(r.out, "response bit set") != NULL && r.err[0] == '\0');
	runFree(&r);
	f.error = EIO;
	r = run(1, unknown, &f);
	CHECK(r.rc == 3 && r.out[0] == '\0' && strstr(r.err, "EIO") != NULL);
	runFree(&r);
	f.error = EACCES;
	r = run(1, unknown, &f);
	CHECK(r.rc == 1 && strstr(r.err, "tag 0x000f0001: ") != NULL);
	runFree(&r);
	f = fakeOk();
	r = run(2, unknownWords, &f);
	CHECK(r.rc == 2 && f.calls == 0);
	runFree(&r);
	r = run(1, unknownNum, &f);
	CHECK(r.rc == 2 && f.calls == 0);
	runFree(&r);

	/* Transfer fails, reply sizes broken, code or tag wrong. */
	f.error = EIO;
	r = run(3, probe, &f);
	CHECK(r.rc == 1 && r.out[0] == '\0');
	CHECK(strstr(r.err, "tag 0x00020001: ") != NULL);
	runFree(&r);
	f = fakeOk();
	f.size = 3;
	r = run(3, probe, &f);
	CHECK(r.rc == 1 && strstr(r.err, "do not fit") != NULL);
	runFree(&r);
	f = fakeOk();
	f.code = 0x80000001u;
	r = run(3, probe, &f);
	CHECK(r.rc == 1 && strstr(r.out, "code=0x80000001") != NULL);
	CHECK(strstr(r.err, "code or tag differs") != NULL);
	runFree(&r);
	f = fakeOk();
	f.tagXor = 0x8000;
	r = run(3, probe, &f);
	CHECK(r.rc == 1 && strstr(r.out, "tag=0x00028001") != NULL);
	runFree(&r);
}

int
main(void)
{

	testTags();
	testParseArgs();
	testDecode();
	testFormat();
	testDescribe();
	testRun();
	return (CHECK_DONE("test_vcprop"));
}
