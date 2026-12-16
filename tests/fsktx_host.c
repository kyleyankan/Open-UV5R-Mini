/* Test of src/radio/fsktx.c with the real src/radio/ax25.c on the PC: AX.25 frames out through a stand-in for the
 * BK4819's FSK transmitter. The stand-in takes words from a 128-word FIFO at 1200 bits/s after a 7-byte preamble and
 * the 4-byte sync word, and puts out the bytes in one of the four byte/bit orders. What it sends is decoded with the
 * real AX.25 receiver. Checked: the frame comes back in every order when the sender uses the chip's order (and not
 * when it does not), the FIFO is never overfilled nor runs dry (long frames, a chip clock 1 % off either way, a late
 * start, a slow main loop), the packet length and sync word handed to the chip, a missing "TX done", a packet too long
 * for REG_5D, and FSKTX_ORDER_AUTO. Nothing here touches a radio.
 *     python tests/fsktx_host.py */
#include <stdio.h>
#include <string.h>
#include "driver/bk4819.h"
#include "driver/system.h"
#include "radio/ax25.h"
#include "radio/fskrx.h"
#include "radio/fsktx.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* ------------------------------------------------------------------ the stand-in chip */
static struct {
	unsigned order;                      /* how this chip puts a FIFO word on the air (fsktx.h numbering) */
	unsigned step_ms;                    /* how far the clock moves at each SYSTEM_Ms: the main loop's pace */
	unsigned late_ms;                    /* the chip starts this late after TX on */
	int      ppm;                        /* the chip's bit clock against the MCU's, parts per million */
	bool     says_done;                  /* raises "TX done" at the end */
	/* what happened */
	uint32_t now, start;
	bool     on, cleared, go, off, over, dry, done_flag;
	uint32_t on_at, clear_at;            /* when FskTxOn and FskTxClear came */
	unsigned fifo_n, fifo_max, pulled, words_in;
	uint16_t fifo[FSKTX_FIFO_WORDS], sync_hi, sync_lo, len;
	uint8_t  air[FSKTX_MAX_BYTES + 2];
	unsigned nair;
	uint8_t  learned;
} c;

static void chip_reset(unsigned order)
{
	memset(&c, 0, sizeof c);
	c.order = order;
	c.step_ms = 1;
	c.says_done = true;
	c.learned = 0xFF;
}

/* the chip's work up to now: one word taken from the FIFO when its first bit is due */
static void chip_run(void)
{
	if (!c.go || c.off)
		return;
	uint64_t el = c.now > c.start + c.late_ms ? c.now - c.start - c.late_ms : 0;
	uint64_t bits = el * 1200u * (uint64_t)(1000000 + c.ppm) / 1000000000u;
	const uint64_t head = (FSKTX_PRE_BYTES + FSKTX_SYNC_BYTES) * 8u;
	unsigned words = (c.len + 1u) / 2u;

	while (c.pulled < words && bits >= head + 16u * c.pulled) {
		if (!c.fifo_n) {
			c.dry = true;
			return;
		}
		uint16_t w = c.fifo[0];
		memmove(c.fifo, c.fifo + 1, --c.fifo_n * sizeof c.fifo[0]);
		uint8_t first = (c.order & 2u) ? (uint8_t)w : (uint8_t)(w >> 8), second = (c.order & 2u) ? (uint8_t)(w >> 8) : (uint8_t)w;
		c.air[c.nair++] = first;
		if (c.nair < c.len)
			c.air[c.nair++] = second;
		c.pulled++;
	}
	if (c.says_done && bits >= head + 8u * c.len)
		c.done_flag = true;
}

uint32_t SYSTEM_Ms(void) { c.now += c.step_ms; chip_run(); return c.now; }
void SYSTEM_DelayMs(uint32_t ms) { c.now += ms; chip_run(); }
void SYSTEM_WatchdogClear(void) {}
uint8_t FSKRX_LearnedOrder(void) { return c.learned; }

void BK4819_FskTxOn(const BK4819_FskTxCfg_t *cfg, uint16_t sync_hi, uint16_t sync_lo, uint16_t len)
{
	CHECK(cfg->tx_ctrl >> 13 == 1u && (cfg->tx_ctrl & 1u), "the profile: FFSK 1200/1800 TX, FSK on (REG_58 %04X)",
	      cfg->tx_ctrl);
	CHECK((cfg->tx_preamble >> 4 & 15u) + 1u == FSKTX_PRE_BYTES && (cfg->tx_preamble & 8u),
	      "the profile: the preamble FSKTX_PRE_BYTES long and a 32-bit sync word (REG_59 %04X)", cfg->tx_preamble);
	CHECK(len >= 1u && len <= FSKTX_MAX_BYTES, "a length REG_5D can hold: %u", len);
	c.on = true;
	c.on_at = c.now;
	c.sync_hi = sync_hi;
	c.sync_lo = sync_lo;
	c.len = len;
	c.fifo_n = 0;
}

void BK4819_FskTxClear(const BK4819_FskTxCfg_t *cfg)
{
	(void)cfg;
	CHECK(c.on && !c.cleared && c.fifo_n == 0u, "the FIFO cleared once, after FskTxOn and before any word");
	CHECK(c.now - c.on_at >= 30u, "30 ms between the modem set and the FIFO clear, as TEXT (%u)",
	      (unsigned)(c.now - c.on_at));
	c.cleared = true;
	c.clear_at = c.now;
}

void BK4819_FskTxWrite(uint16_t w)
{
	CHECK(c.on && !c.off, "a FIFO word only between FskTxOn and FskTxOff");
	CHECK(c.cleared && (c.go || c.now - c.clear_at >= 20u), "20 ms between the FIFO clear and the first word");
	if (c.fifo_n >= FSKTX_FIFO_WORDS) {
		c.over = true;
		return;
	}
	c.fifo[c.fifo_n++] = w;
	c.words_in++;
	if (c.fifo_n > c.fifo_max)
		c.fifo_max = c.fifo_n;
}

void BK4819_FskTxGo(const BK4819_FskTxCfg_t *cfg)
{
	(void)cfg;
	CHECK(c.on && !c.go, "TX on once, after FskTxOn");
	c.go = true;
	c.start = c.now;
}

void BK4819_FskTxOff(void) { c.off = true; }

uint16_t BK4819_TakeFlags(uint16_t mask)
{
	uint16_t f = (uint16_t)(c.done_flag ? BK4819_INT_FSK_TX_DONE : 0u) & mask;

	if (f)
		c.done_flag = false;
	return f;
}

/* ------------------------------------------------------------------ what a station hears */
static void put_byte(uint8_t *lv, unsigned *n, uint8_t b, unsigned order)
{
	for (unsigned i = 0; i < 8u; i++)
		lv[(*n)++] = (uint8_t)((order & 1u) ? b >> i & 1u : b >> (7u - i) & 1u);
}

/* The preamble, the sync word and the data as line levels, through the AX.25 receiver: the frame's length (FCS left
 * off) if exactly one good frame and no bad one came out, else 0. */
static unsigned hear(uint8_t *out)
{
	static uint8_t lv[(FSKTX_MAX_BYTES + 16u) * 8u];
	unsigned n = 0, got = 0, frames = 0;
	uint8_t sync[4] = { (uint8_t)(c.sync_hi >> 8), (uint8_t)c.sync_hi, (uint8_t)(c.sync_lo >> 8), (uint8_t)c.sync_lo };
	/* Beken: 0xAA or 0x55 by the top bit of sync byte 0, as sent */
	uint8_t first = (c.order & 1u) ? (uint8_t)(sync[0] & 1u) : (uint8_t)(sync[0] >> 7);
	Ax25Rx_t r;

	memset(&r, 0, sizeof r);               /* AX25_RxInit leaves the counts alone */
	for (unsigned i = 0; i < FSKTX_PRE_BYTES; i++)
		put_byte(lv, &n, first ? 0x55u : 0xAAu, 0);   /* alternating, ending opposite the sync's first bit */
	for (unsigned i = 0; i < 4u; i++)
		put_byte(lv, &n, sync[i], c.order);
	for (unsigned i = 0; i < c.nair; i++)
		put_byte(lv, &n, c.air[i], c.order);
	AX25_RxInit(&r);
	for (unsigned i = 0; i < n; i++) {
		unsigned k = AX25_RxBit(&r, lv[i] != 0);
		if (k) {
			frames++;
			got = k;
			memcpy(out, r.buf, k);
		}
	}
	return frames == 1u && r.bad_fcs == 0u ? got : 0u;
}

/* ------------------------------------------------------------------ the cases */
static uint8_t frame[AX25_MAX_FRAME];
static unsigned flen;

static void build(const uint8_t *info, unsigned n)
{
	flen = AX25_BuildUi(frame, sizeof frame, "APZUV5", "K3YLE-9", "WIDE1-1,WIDE2-1", info, n);
	CHECK(flen > AX25_MIN_FRAME, "built a frame (%u bytes)", flen);
}

/* one send (the chip in c.order); true if the station got the frame back */
static bool run(uint8_t send_order, unsigned pre, const char *what)
{
	uint8_t got[AX25_MAX_FRAME];
	bool ok = FSKTX_Send(frame, flen, pre, send_order);
	unsigned n;

	CHECK(ok, "%s: every word handed over", what);
	CHECK(c.on && c.go && c.off, "%s: on, go and off", what);
	CHECK(!c.over, "%s: the FIFO never holds more than 128 words (most %u)", what, c.fifo_max);
	CHECK(!c.dry, "%s: the FIFO never runs dry (%u of %u words out)", what, c.pulled, (c.len + 1u) / 2u);
	CHECK(c.sync_hi == c.sync_lo, "%s: the sync word is four flags (%04X %04X)", what, c.sync_hi, c.sync_lo);
	CHECK(FSKTX_Stat()->bytes == c.len && c.words_in == (c.len + 1u) / 2u, "%s: %u bytes in %u words", what, c.len,
	      c.words_in);
	n = hear(got);
	return n == flen - 2u && !memcmp(got, frame, n);
}

int main(void)
{
	static const char beacon[] = "!4004.51N/07603.17W>Open-UV5R-Mini";
	uint8_t big[AX25_MAX_FRAME - 32u];   /* the most a UI frame with two digipeaters holds */
	FskTx_t t;
	unsigned cases = 0;

	build((const uint8_t *)beacon, sizeof beacon - 1u);

	/* the sync word is one flag (from the line's first level, mark) packed in each order */
	CHECK(FSKTX_Encode(&t, frame, flen, 1, 1, 0) && FSKTX_SyncWord(&t) == 0x0101u, "order 0 sync %04X", FSKTX_SyncWord(&t));
	CHECK(FSKTX_Encode(&t, frame, flen, 1, 1, 1) && FSKTX_SyncWord(&t) == 0x8080u, "order 1 sync %04X", FSKTX_SyncWord(&t));
	CHECK(!FSKTX_Encode(&t, frame, flen, 1, 1, 4), "order 4: refused");
	CHECK(!FSKTX_Encode(&t, frame, 0, 1, 1, 0), "an empty frame: refused");

	/* every order: the frame comes back when sender and chip agree, and not when they do not */
	for (unsigned k = 0; k < 4u; k++) {
		char what[48];

		snprintf(what, sizeof what, "beacon, order %u", k);
		chip_reset(k);
		CHECK(run((uint8_t)k, 36, what), "%s: the station decodes the frame", what);
		CHECK(FSKTX_Stat()->result == FSKTX_OK && FSKTX_Stat()->order == k && FSKTX_Stat()->refills == 0u,
		      "%s: result %u order %u refills %u", what, FSKTX_Stat()->result, FSKTX_Stat()->order, FSKTX_Stat()->refills);
		CHECK(FSKTX_Stat()->ms >= ((unsigned)c.len + 11u) * 20u / 3u, "%s: took the packet's time (%u ms)", what,
		      FSKTX_Stat()->ms);
		cases++;

		snprintf(what, sizeof what, "beacon, order %u sent as %u", k, (k + 1u) & 3u);
		chip_reset(k);
		CHECK(!run((uint8_t)((k + 1u) & 3u), 36, what), "%s: a wrong order is not heard", what);
		cases++;
	}

	/* a long frame: the FIFO is topped up while sending; with the chip's clock off, late, or a slow loop */
	for (unsigned i = 0; i < sizeof big; i++)
		big[i] = (uint8_t)(i * 37u + 11u);
	build(big, sizeof big);
	{
		static const struct { int ppm; unsigned late, step; const char *what; } V[] = {
			{ 0, 0, 1, "long" }, { 10000, 0, 1, "long, chip 1 % fast" }, { -10000, 0, 1, "long, chip 1 % slow" },
			{ 0, 19, 1, "long, chip 19 ms late" }, { 0, 0, 9, "long, a 9 ms loop" }, { -10000, 19, 9, "long, all three" },
		};
		for (unsigned v = 0; v < sizeof V / sizeof V[0]; v++)
			for (unsigned k = 0; k < 4u; k++) {
				chip_reset(k);
				c.ppm = V[v].ppm;
				c.late_ms = V[v].late;
				c.step_ms = V[v].step;
				/* 400 flags (2.7 s) first: some 660 bytes, over two and a half FIFOs' worth */
				CHECK(run((uint8_t)k, 400, V[v].what), "%s, order %u: the station decodes the frame", V[v].what, k);
				CHECK(c.len > 2u * 2u * FSKTX_FIFO_WORDS && FSKTX_Stat()->refills >= 3u && c.fifo_max >= 112u,
				      "%s: %u bytes, topped up %u times, to %u words at most", V[v].what, c.len,
				      FSKTX_Stat()->refills, c.fifo_max);
				cases++;
			}
	}

	/* all ones: the most stuffing, an odd bit count, and the padding after the last flag */
	memset(big, 0xFF, sizeof big);
	for (unsigned n = 100; n > 90u; n--) {   /* a length whose bits do not fill the last byte */
		Ax25Tx_t ax;
		unsigned bits = 0;

		build(big, n);
		AX25_TxStart(&ax, frame, flen, 9, FSKTX_POST_FLAGS);
		while (AX25_TxNext(&ax) >= 0)
			bits++;
		if (bits % 8u)
			break;
	}
	chip_reset(0);
	CHECK(run(0, 9, "all ones"), "all ones: the station decodes the frame");
	{
		/* the bits that fill the last byte alternate from the last flag's level on: NRZI zeros, no flag, no abort */
		Ax25Tx_t ax;
		unsigned bits = 0, at = 0;
		uint8_t lv[(AX25_MAX_FRAME * 2u + 64u) * 8u];
		uint16_t w;

		AX25_TxStart(&ax, frame, flen, 9, FSKTX_POST_FLAGS);
		while (AX25_TxNext(&ax) >= 0)
			bits++;
		CHECK(FSKTX_Encode(&t, frame, flen, 9, FSKTX_POST_FLAGS, 0) && t.bytes == (bits + 7u) / 8u,
		      "all ones: %u bits in %u bytes", bits, t.bytes);
		CHECK(bits % 8u != 0u, "all ones: the bits do not fill the last byte (%u)", bits);
		while (FSKTX_NextWord(&t, &w))
			for (unsigned i = 0; i < 16u; i++)
				lv[at++] = (uint8_t)(w >> (15u - i) & 1u);
		for (unsigned i = bits; i < t.bytes * 8u; i++)
			CHECK(lv[i] != lv[i - 1u], "all ones: padding bit %u keeps the level", i);
	}
	cases++;

	/* no "TX done" from the chip: every word was given, so it counts as sent, after the packet's time + 250 ms */
	build((const uint8_t *)beacon, sizeof beacon - 1u);
	chip_reset(0);
	c.says_done = false;
	CHECK(run(0, 36, "no done"), "no done: the station still decodes the frame");
	CHECK(FSKTX_Stat()->result == FSKTX_NO_DONE, "no done: result %u", FSKTX_Stat()->result);
	{
		unsigned limit = ((unsigned)c.len + 11u) * 20u / 3u + 250u;
		CHECK(FSKTX_Stat()->ms > limit && FSKTX_Stat()->ms < limit + 20u, "no done: gave up at %u ms (limit %u)",
		      FSKTX_Stat()->ms, limit);
	}
	cases++;

	/* too long for REG_5D: refused before the chip is touched */
	chip_reset(0);
	CHECK(!FSKTX_Send(frame, flen, 2100, 0) && !c.on && FSKTX_Stat()->result == FSKTX_REFUSED,
	      "2100 flags: refused (result %u)", FSKTX_Stat()->result);
	cases++;

	/* FSKTX_ORDER_AUTO: the receiver's learned order, else 0 */
	chip_reset(3);
	c.learned = 3;
	CHECK(run(FSKTX_ORDER_AUTO, 36, "auto, learned 3") && FSKTX_Stat()->order == 3u, "auto: the learned order 3");
	chip_reset(0);
	CHECK(run(FSKTX_ORDER_AUTO, 36, "auto, none learned") && FSKTX_Stat()->order == 0u, "auto: none learned, 0");
	CHECK(FSKTX_ResolveOrder(2) == 2u, "an order given is kept");
	cases += 2;

	if (fails)
		printf("FAIL: %d check(s)\n", fails);
	else
		printf("PASS: %u sends through the stand-in chip\n", cases);
	return fails ? 1 : 0;
}
