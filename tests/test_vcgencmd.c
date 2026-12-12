/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for tools/vcprop_gencmd.c and tools/vcprop_throttled.c. */

#define	_POSIX_C_SOURCE	200809L

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "vcprop_gencmd.h"
#include "vcprop_throttled.h"

static void
testCheckAllowed(void)
{
	static const char *const ok[] = {
		"get_throttled", "measure_temp", "measure_temp pmic",
		"pmic_read_adc", "pmic_read_adc EXT5V_V",
		"pmic_read_adc a", "measure_volts", "measure_volts core",
		"measure_volts sdram_c", "measure_volts sdram_i",
		"measure_volts sdram_p", "measure_clock arm",
		"measure_clock H264", "get_config int", "get_config str",
		"version",
	};
	size_t i;

	for (i = 0; i < sizeof(ok) / sizeof(ok[0]); i++)
		CHECK(vcpropGencmdCheck(ok[i]) == 0);
}

static void
testCheckRefused(void)
{
	static const char *const bad[] = {
		"", " ", "get_throttled ", "get_throttled x",
		"get_throttled;reboot", " get_throttled", "get_throttled\n",
		"measure_temp core", "measure_temp  pmic", "measure_temp pmic ",
		"measure_temp PMIC", "pmic_read_adc ", "pmic_read_adc a b",
		"pmic_read_adc a-b", "pmic_read_adc a;b", "pmic_read_adc a\n",
		"pmic_read_adc $(x)", "pmic_read_adc a{b", "pmic_read_adc a[b", "pmic_read_adc a@b", "measure_volts usb", "measure_volts core ",
		"measure_volts core sdram_c", "measure_clock",
		"measure_clock ", "measure_clock a.b", "get_config",
		"get_config all", "get_config int str", "version 1",
		"versions", "versio", "Version", "get_throttle",
		"set_logging level=1", "otp_dump", "vcos", "bootloader_config",
		"get_config int; set_x", "reboot", "measure_temp_x",
		"measure_temp\tpmic", "set_throttled", "pmic_read_adcx",
	};
	size_t i;

	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
		CHECK(vcpropGencmdCheck(bad[i]) == EINVAL);
}

static void
testCheckLength(void)
{
	char cmd[VCPROP_GENCMD_CMD_MAX + 64];
	size_t prefix = strlen("pmic_read_adc ");

	/* A valid name exactly at the limit, one byte over, far over. */
	memcpy(cmd, "pmic_read_adc ", prefix);
	memset(cmd + prefix, 'a', VCPROP_GENCMD_CMD_MAX - prefix);
	cmd[VCPROP_GENCMD_CMD_MAX] = '\0';
	CHECK(vcpropGencmdCheck(cmd) == 0);
	cmd[VCPROP_GENCMD_CMD_MAX] = 'a';
	cmd[VCPROP_GENCMD_CMD_MAX + 1] = '\0';
	CHECK(vcpropGencmdCheck(cmd) == E2BIG);
	memset(cmd, 'x', sizeof(cmd) - 1);
	cmd[sizeof(cmd) - 1] = '\0';
	CHECK(vcpropGencmdCheck(cmd) == E2BIG);
}

static void
testBuild(void)
{
	uint32_t buf[VCPROP_GENCMD_MSG_WORDS + 4];
	char cmd[RPISOC_GENCMD_VAL_BYTES + 1];
	size_t i;

	memset(buf, 0xa5, sizeof(buf));
	CHECK(vcpropGencmdBuild(buf, VCPROP_GENCMD_MSG_WORDS,
	    "get_throttled") == 262 * 4);
	/* A leading 0 word, then the text [M: Pi 3 B firmware]. */
	CHECK(buf[0] == 1048 && buf[1] == 0 && buf[2] == 0x00030080u &&
	    buf[3] == 1024 && buf[4] == 18 && buf[5] == 0);
	CHECK(memcmp(&buf[6], "get_throttled", 14) == 0);
	for (i = 6 + 4; i < 5 + 256; i++)
		CHECK(buf[i] == 0);
	CHECK(buf[261] == 0);		/* the end tag */
	CHECK(buf[262] == 0xa5a5a5a5u);	/* nothing written past it */

	/* Longest text: the 0 word, 1019 bytes and the NUL fill the buffer. */
	memset(cmd, 'b', sizeof(cmd) - 1);
	cmd[sizeof(cmd) - 1] = '\0';
	CHECK(vcpropGencmdBuild(buf, VCPROP_GENCMD_MSG_WORDS, cmd) == 0);
	cmd[1020] = '\0';
	CHECK(vcpropGencmdBuild(buf, VCPROP_GENCMD_MSG_WORDS, cmd) == 0);
	cmd[1019] = '\0';
	CHECK(vcpropGencmdBuild(buf, VCPROP_GENCMD_MSG_WORDS, cmd) == 1048);
	CHECK(buf[4] == 1024 && buf[5] == 0 &&
	    ((char *)&buf[6])[1019] == '\0' && buf[261] == 0);

	/* Buffer too small or missing: untouched. */
	memset(buf, 0x5a, sizeof(buf));
	CHECK(vcpropGencmdBuild(buf, VCPROP_GENCMD_MSG_WORDS - 1, "version") ==
	    0 && buf[0] == 0x5a5a5a5au);
	CHECK(vcpropGencmdBuild(NULL, VCPROP_GENCMD_MSG_WORDS, "version") == 0);
}

/* A reply as the device returns it: status word, then the text. */
static void
fillReply(uint32_t *buf, uint32_t status, const char *text)
{
	vcpropGencmdBuild(buf, VCPROP_GENCMD_MSG_WORDS, "version");
	memset(&buf[5], 0, RPISOC_GENCMD_VAL_BYTES);
	buf[1] = RPIFREQ_CODE_RESPONSE_OK;
	buf[5] = status;
	memcpy(&buf[6], text, strlen(text) + 1);
	buf[4] = (uint32_t)strlen(text) + 5;	/* bit 31 cleared by kernel */
}

static void
testDecode(void)
{
	uint32_t buf[VCPROP_GENCMD_MSG_WORDS];
	struct rpisocGencmdReply rp;

	fillReply(buf, 0, "throttled=0x50005\n");
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == 0);
	CHECK(rp.status == 0 && !rp.truncated &&
	    strcmp(rp.text, "throttled=0x50005\n") == 0);

	/* Status word carried, response bit still set is fine too. */
	fillReply(buf, 0x1234, "error=1 error_msg=\"x\"");
	buf[4] |= 0x80000000u;
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == 0);
	CHECK(rp.status == 0x1234 && strcmp(rp.text, "error=1 error_msg=\"x\"")
	    == 0);

	/* Empty answer, length word zero (kernel cleared it all). */
	fillReply(buf, 0, "");
	buf[4] = 0;
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == 0 &&
	    rp.text[0] == '\0' && !rp.truncated);

	/* No NUL anywhere: cut at the value buffer, flagged. */
	fillReply(buf, 0, "x");
	memset(&buf[6], 'z', RPISOC_GENCMD_VAL_BYTES - 4);
	buf[4] = 0;
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == 0);
	CHECK(rp.truncated && strlen(rp.text) == RPISOC_GENCMD_VAL_BYTES - 4 &&
	    rp.text[0] == 'z' && rp.text[RPISOC_GENCMD_VAL_BYTES - 5] == 'z');

	/*
	 * The length word does not bound the text: the Pi 3 B firmware
	 * answers 4 (the status word only) with the text after it [M].
	 */
	fillReply(buf, 0, "abcdefgh");
	buf[4] = 4;
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == 0);
	CHECK(strcmp(rp.text, "abcdefgh") == 0 && !rp.truncated);
	buf[4] = 2;
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == 0);
	CHECK(strcmp(rp.text, "abcdefgh") == 0);

	/* Code, tag, sizes. */
	fillReply(buf, 0, "v");
	buf[1] = 0x80000001u;
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == EIO);
	buf[1] = RPIFREQ_CODE_RESPONSE_OK;
	buf[2] = 0x00030081u;
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == EPROTO);
	buf[2] = RPISOC_GENCMD_TAG;
	CHECK(vcpropGencmdDecode(buf, 5, &rp) == EINVAL);
	buf[0] = 1049;
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == EINVAL);
	buf[0] = 20;
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == EINVAL);
	buf[0] = 1052;
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == EINVAL);
	buf[0] = 1048;
	buf[3] = 1028;		/* does not fit the declared size */
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == EINVAL);
	buf[3] = 3;		/* shorter than the status word */
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == EINVAL);
	buf[3] = 0;
	CHECK(vcpropGencmdDecode(buf, VCPROP_GENCMD_MSG_WORDS, &rp) == EINVAL);
	/* A value buffer over 1024 bytes (message sized to hold it). */
	{
		uint32_t big[VCPROP_GENCMD_MSG_WORDS + 4];

		memset(big, 0, sizeof(big));
		big[0] = sizeof(big);
		big[1] = RPIFREQ_CODE_RESPONSE_OK;
		big[2] = RPISOC_GENCMD_TAG;
		big[3] = RPISOC_GENCMD_VAL_BYTES + 4;
		CHECK(vcpropGencmdDecode(big, VCPROP_GENCMD_MSG_WORDS + 4,
		    &rp) == EINVAL);
	}
}

struct fakeXfer {
	int		error;
	uint32_t	code;
	uint32_t	tag;
	uint32_t	size;
	uint32_t	status;
	const char	*text;
	bool		noNul;
	uint32_t	sent[VCPROP_GENCMD_MSG_WORDS];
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
	buf[2] = f->tag;
	buf[4] = 0;
	buf[5] = f->status;
	memset(&buf[6], f->noNul ? 'q' : 0, RPISOC_GENCMD_VAL_BYTES - 4);
	if (!f->noNul)
		memcpy(&buf[6], f->text, strlen(f->text) + 1);
	return (0);
}

static struct fakeXfer
fakeOk(const char *text)
{
	struct fakeXfer f;

	memset(&f, 0, sizeof(f));
	f.size = VCPROP_GENCMD_MSG_WORDS * 4;
	f.code = RPIFREQ_CODE_RESPONSE_OK;
	f.tag = RPISOC_GENCMD_TAG;
	f.text = text;
	return (f);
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
	r.rc = vcpropGencmdRun(argc, argv, out, err, fakeXfer, f);
	fclose(out);
	fclose(err);
	return (r);
}

static void
testRun(void)
{
	char *throttled[] = { "get_throttled" };
	char *temp[] = { "measure_temp", "pmic" };
	char *adc[] = { "pmic_read_adc EXT5V_V" };
	char *set[] = { "set_logging", "level=1" };
	char *chain[] = { "get_throttled", ";", "reboot" };
	char *empty[] = { "" };
	char *twoSpaces[] = { "measure_temp", "", "pmic" };
	char *longWord[1];
	char *manyWords[600];
	struct fakeXfer f;
	struct runOut r;
	char *big;
	int i;

	/* get_throttled: raw line, status, then named flags. */
	f = fakeOk("throttled=0x50005\n");
	r = run(1, throttled, &f);
	CHECK(r.rc == 0 && r.err[0] == '\0');
	CHECK(strcmp(r.out, "throttled=0x50005\nstatus=0x00000000\n"
	    "now: under-voltage=yes arm-frequency-capped=no throttled=yes "
	    "soft-temperature-limit=no\n"
	    "since-boot: under-voltage=yes arm-frequency-capped=no "
	    "throttled=yes soft-temperature-limit=no\n") == 0);
	CHECK(f.calls == 1 && f.sent[0] == 1048 && f.sent[2] == 0x00030080u &&
	    f.sent[3] == 1024 && f.sent[4] == 18 && f.sent[5] == 0 &&
	    memcmp(&f.sent[6], "get_throttled", 14) == 0);
	runFree(&r);

	/* Words joined by one space; text without newline gets one. */
	f = fakeOk("temp=47.2'C");
	f.status = 7;
	r = run(2, temp, &f);
	CHECK(r.rc == 0 && strcmp(r.out, "temp=47.2'C\nstatus=0x00000007\n") ==
	    0);
	CHECK(f.sent[5] == 0 && memcmp(&f.sent[6], "measure_temp pmic", 18) == 0);
	runFree(&r);

	/* A word with a space inside is one command too; empty text. */
	f = fakeOk("");
	r = run(1, adc, &f);
	CHECK(r.rc == 0 && strcmp(r.out, "status=0x00000000\n") == 0);
	runFree(&r);

	/* get_throttled answer that is not "throttled=0x...": raw only. */
	f = fakeOk("something else\n");
	r = run(1, throttled, &f);
	CHECK(r.rc == 0 && strcmp(r.out, "something else\nstatus=0x00000000\n")
	    == 0);
	CHECK(strstr(r.err, "not \"throttled=0x...\"") != NULL);
	runFree(&r);

	/* Answer without NUL: printed cut, warned. */
	f = fakeOk("");
	f.noNul = true;
	r = run(1, temp, &f);
	CHECK(r.rc == 0 && strstr(r.out, "qqqq") != NULL);
	CHECK(strstr(r.err, "no NUL") != NULL);
	runFree(&r);

	/* Refused before the device is touched: exit 2. */
	f = fakeOk("x");
	r = run(0, NULL, &f);
	CHECK(r.rc == 2 && strstr(r.err, "usage: vcprop gencmd") != NULL);
	runFree(&r);
	r = run(2, set, &f);
	CHECK(r.rc == 2 && strstr(r.err, "not a read-only command") != NULL);
	runFree(&r);
	r = run(3, chain, &f);
	CHECK(r.rc == 2);
	runFree(&r);
	r = run(1, empty, &f);
	CHECK(r.rc == 2);
	runFree(&r);
	r = run(3, twoSpaces, &f);
	CHECK(r.rc == 2);
	runFree(&r);
	big = malloc(2000);
	memset(big, 'a', 1999);
	big[1999] = '\0';
	longWord[0] = big;
	r = run(1, longWord, &f);
	CHECK(r.rc == 2 && strstr(r.err, "too long") != NULL);
	runFree(&r);
	memcpy(big, "pmic_read_adc ", 14);
	big[1000] = '\0';		/* 1000 bytes: the limit, allowed */
	r = run(1, longWord, &f);
	CHECK(r.rc == 0);
	runFree(&r);
	big[1001] = 'a';
	big[1001 + 1] = '\0';
	big[1000] = 'a';		/* 1002 bytes */
	r = run(1, longWord, &f);
	CHECK(r.rc == 2);
	runFree(&r);
	free(big);
	for (i = 0; i < 600; i++)
		manyWords[i] = "pmic_read_adc";
	f = fakeOk("x");
	f.calls = 0;
	r = run(600, manyWords, &f);
	CHECK(r.rc == 2 && strstr(r.err, "too long") != NULL && f.calls == 0);
	runFree(&r);

	/* Device answers: EIO is exit 3, another error exit 1. */
	f = fakeOk("x");
	f.error = EIO;
	r = run(1, throttled, &f);
	CHECK(r.rc == 3 && r.out[0] == '\0' && strstr(r.err, "EIO") != NULL);
	runFree(&r);
	f.error = EACCES;
	r = run(1, throttled, &f);
	CHECK(r.rc == 1 && strstr(r.err, "0x00030080: ") != NULL);
	runFree(&r);

	/* Reply broken: sizes, code, tag. */
	f = fakeOk("x");
	f.size = 3;
	r = run(1, throttled, &f);
	CHECK(r.rc == 1 && strstr(r.err, "do not fit") != NULL &&
	    r.out[0] == '\0');
	runFree(&r);
	f = fakeOk("x");
	f.code = 0x80000001u;
	r = run(1, throttled, &f);
	CHECK(r.rc == 1 && strstr(r.err, "not success") != NULL);
	runFree(&r);
	f = fakeOk("x");
	f.tag = 0x00030081u;
	r = run(1, throttled, &f);
	CHECK(r.rc == 1 && strstr(r.err, "tag differs") != NULL);
	runFree(&r);
}

static void
testThrottledParse(void)
{
	uint32_t bits = 99;

	CHECK(rpisocThrottledParse("throttled=0x0", &bits) == 0 && bits == 0);
	CHECK(rpisocThrottledParse("throttled=0x50005\n", &bits) == 0 &&
	    bits == 0x50005u);
	CHECK(rpisocThrottledParse("throttled=0xFfFfFfFf \t\n", &bits) == 0 &&
	    bits == 0xffffffffu);
	bits = 7;
	CHECK(rpisocThrottledParse("", &bits) == EINVAL);
	CHECK(rpisocThrottledParse("throttled=0x", &bits) == EINVAL);
	CHECK(rpisocThrottledParse("throttled=0xg", &bits) == EINVAL);
	CHECK(rpisocThrottledParse("throttled=5", &bits) == EINVAL);
	CHECK(rpisocThrottledParse("throttled=0x 5", &bits) == EINVAL);
	CHECK(rpisocThrottledParse("throttled=0x-5", &bits) == EINVAL);
	CHECK(rpisocThrottledParse("Throttled=0x5", &bits) == EINVAL);
	CHECK(rpisocThrottledParse("throttled=0x5 x", &bits) == EINVAL);
	CHECK(rpisocThrottledParse("throttled=0x5x", &bits) == EINVAL);
	CHECK(rpisocThrottledParse("throttled=0x100000000", &bits) == EINVAL);
	CHECK(rpisocThrottledParse("throttled=0xfffffffffffffffffff", &bits) ==
	    EINVAL);
	CHECK(bits == 7);
}

static void
testThrottledFormat(void)
{
	char out[128];
	char tiny[8];
	size_t n;

	CHECK(vcpropThrottledFormat(0, 0, out, sizeof(out)) == 0);
	CHECK(strcmp(out, "now: under-voltage=no arm-frequency-capped=no "
	    "throttled=no soft-temperature-limit=no") == 0);
	/* Bits 0-3 now, 16-19 since boot; each flag alone. */
	CHECK(vcpropThrottledFormat(0x2, 0, out, sizeof(out)) == 0 &&
	    strstr(out, "arm-frequency-capped=yes") != NULL &&
	    strstr(out, "under-voltage=no") != NULL);
	CHECK(vcpropThrottledFormat(0x8, 0, out, sizeof(out)) == 0 &&
	    strstr(out, "soft-temperature-limit=yes") != NULL);
	CHECK(vcpropThrottledFormat(0x80000, 1, out, sizeof(out)) == 0 &&
	    strncmp(out, "since-boot:", 11) == 0 &&
	    strstr(out, "soft-temperature-limit=yes") != NULL);
	CHECK(vcpropThrottledFormat(0xf, 1, out, sizeof(out)) == 0 &&
	    strstr(out, "yes") == NULL);
	CHECK(vcpropThrottledFormat(0xf0000, 0, out, sizeof(out)) == 0 &&
	    strstr(out, "yes") == NULL);
	CHECK(vcpropThrottledFormat(0x10000, 1, out, sizeof(out)) == 0 &&
	    strstr(out, "under-voltage=yes") != NULL);
	CHECK(vcpropThrottledFormat(0x40000, 1, out, sizeof(out)) == 0 &&
	    strstr(out, " throttled=yes") != NULL);

	/* Output buffers too small at every length: ENOSPC, no overrun. */
	CHECK(vcpropThrottledFormat(0, 0, tiny, sizeof(tiny)) == ENOSPC);
	CHECK(vcpropThrottledFormat(0, 0, out, 0) == ENOSPC);
	CHECK(vcpropThrottledFormat(0, 0, out, sizeof(out)) == 0);
	n = strlen(out);
	CHECK(vcpropThrottledFormat(0, 0, out, n) == ENOSPC);
	CHECK(vcpropThrottledFormat(0, 0, out, n + 1) == 0);
	CHECK(vcpropThrottledFormat(0, 0, out, 5) == ENOSPC);
}
/* The value buffer alone, as the kernel sends and reads it. */
static void
testValBuffer(void)
{
	uint32_t val[RPISOC_GENCMD_VAL_WORDS + 1];
	struct rpisocGencmdReply rp;

	memset(val, 0xa5, sizeof(val));
	CHECK(rpisocGencmdValBuild(val, RPISOC_GENCMD_VAL_WORDS,
	    RPISOC_GENCMD_THROTTLED) == 18);
	CHECK(val[0] == 0 && memcmp(&val[1], "get_throttled", 14) == 0 &&
	    val[255] == 0 && val[256] == 0xa5a5a5a5u);
	memset(val, 0x5a, sizeof(val));
	CHECK(rpisocGencmdValBuild(val, RPISOC_GENCMD_VAL_WORDS - 1,
	    "version") == 0 && val[0] == 0x5a5a5a5au);
	CHECK(rpisocGencmdValBuild(NULL, RPISOC_GENCMD_VAL_WORDS,
	    "version") == 0);

	val[0] = 0;
	memcpy(&val[1], "throttled=0x50005\n", 19);
	CHECK(rpisocGencmdValDecode(val, RPISOC_GENCMD_VAL_BYTES, &rp) == 0);
	CHECK(rp.status == 0 && !rp.truncated &&
	    strcmp(rp.text, "throttled=0x50005\n") == 0);
	CHECK(rpisocGencmdValDecode(val, 3, &rp) == EINVAL);
	CHECK(rpisocGencmdValDecode(val, RPISOC_GENCMD_VAL_BYTES + 4,
	    &rp) == EINVAL);
	CHECK(rpisocGencmdValDecode(val, 4, &rp) == 0 && rp.text[0] == '\0' &&
	    !rp.truncated);
}


int
main(void)
{

	testCheckAllowed();
	testCheckRefused();
	testCheckLength();
	testBuild();
	testDecode();
	testValBuffer();
	testRun();
	testThrottledParse();
	testThrottledFormat();
	return (CHECK_DONE("test_vcgencmd"));
}
