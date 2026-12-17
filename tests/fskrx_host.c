/* Test of src/radio/fskrx.c with the real src/radio/ax25.c and src/radio/afsk.c on the PC: a Bell 202 packet as the
 * BK4819's FIFO words (13.3 ms each at 1200 bits/s), read 7 at a time on the FIFO-almost-full flag, with the tail
 * either drained on RX-done or after the carrier timeout. Covers all four byte/bit orders the receivers try. Then the
 * wire (FSKRX_MODE_WIRE): packets as the receive-audio wire's samples, given to the tap 32 at a time as its interrupt
 * does, with the main loop polling every 20 ms or stalling. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "driver/bk4819.h"
#include "driver/system.h"
#include "driver/wire.h"
#include "radio/ax25.h"
#include "radio/fskrx.h"
#include "radio/radio.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint32_t now;
static uint16_t flags, fifo[2048];
static unsigned nfifo, rdfifo, arms;
static bool chip_on;                     /* BK4819_FskRxActive: the chip's modem has the audio */
static unsigned chip_offs, mutes, mute_ms;
static WireTap_t wtap;                   /* the wire's holder */
static bool wire_taken;                  /* someone else has the wire */
static unsigned wire_starts, wire_stops;
#if DEBUGGING
static bool carrier;
static uint16_t last_ctrl, last_pre;
static char last_event[64];
static unsigned writes58, delays;
static uint16_t last58;
static uint32_t delay_us;
#endif

uint32_t SYSTEM_Ms(void) { return now; }
void BK4819_FskRxOn(const BK4819_FskRxCfg_t *cfg, uint16_t hi, uint16_t lo, uint8_t len, uint8_t full)
{
	(void)cfg; (void)hi; (void)lo; (void)len; (void)full;
#if DEBUGGING
	last_ctrl = cfg->rx_ctrl;
	last_pre = cfg->rx_preamble;
#endif
	arms++;
	chip_on = true;
}
void BK4819_FskRxOff(void)
{
	chip_offs++;
	chip_on = false;
}
bool BK4819_FskRxActive(void) { return chip_on; }
void RADIO_MuteRx(uint16_t ms)
{
	mutes++;
	mute_ms = ms;
}
bool WIRE_Start(WireTap_t tap)
{
	if (wire_taken || wtap)
		return false;
	wtap = tap;
	wire_starts++;
	return true;
}
void WIRE_Stop(void)
{
	if (wtap)
		wire_stops++;
	wtap = 0;
}
bool BK4819_FskRxArmed(void) { return true; }
uint16_t BK4819_TakeFlags(uint16_t mask)
{
	uint16_t f = flags & mask;
	flags &= (uint16_t)~mask;
	return f;
}
uint16_t BK4819_FskRead(void) { return rdfifo < nfifo ? fifo[rdfifo++] : 0xFFFFu; }

#if DEBUGGING
/* the debug build's extras (FSKRX_SetReg, the re-arm timer, the carrier and sync events) */
#include "app/monitor.h"
bool RADIO_Carrier(void) { return carrier; }
uint16_t BK4819_GetRSSI(void) { return 123; }
void BK4819_WriteRegister(uint8_t reg, uint16_t v)
{
	if (reg == BK4819_REG_58) {
		writes58++;
		last58 = v;
	}
}
void SYSTEM_DelayUs(uint32_t us)
{
	delays++;
	delay_us = us;
}
void MON_Event(const char *kind, const char *text)
{
	snprintf(last_event, sizeof last_event, "%s %s", kind, text);
}
#endif

/* 16 tone-level bits as one FIFO word, in the serialization receiver k expects (word() in fskrx.c) */
static uint16_t pack16(const uint8_t *b, unsigned k)
{
	uint8_t half[2];

	for (unsigned s = 0; s < 2; s++) {
		uint8_t v = 0;
		for (unsigned i = 0; i < 8; i++) {
			unsigned pos = (k & 1) ? i : 7u - i;
			v |= (uint8_t)(b[s * 8u + i] << pos);
		}
		half[(k & 2) ? s : 1u - s] = v;   /* low byte first if k bit 1 */
	}
	return (uint16_t)(half[1] << 8 | half[0]);
}

/* The wire: the radio chip's audio at 24 kHz as driver/wire.c hands it out ((reading - 512) * 16), to the tap a block
 * at a time, FSKRX_Poll every 20 ms unless the main loop stalls; the frames it returns are kept. */
static uint32_t w_samples;               /* since the test began: the clock */
static int16_t  w_blk[WIRE_BLOCK];
static unsigned w_n, w_poll_every = 480; /* samples between polls: 20 ms */
static uint8_t  w_got[8][256];
static unsigned w_got_len[8], w_ngot;
static uint64_t w_rand = 5;

static double w_gauss(void)
{
	double u, v;

	w_rand = w_rand * 6364136223846793005ull + 1442695040888963407ull;
	u = ((double)(w_rand >> 11) + 0.5) / 9007199254740992.0;
	w_rand = w_rand * 6364136223846793005ull + 1442695040888963407ull;
	v = ((double)(w_rand >> 11) + 0.5) / 9007199254740992.0;
	return sqrt(-2 * log(u)) * cos(2 * M_PI * v);
}

static void w_sample(double x)
{
	int r = (int)lround(470 + x / 16 + w_gauss() * 40);   /* the rest, the audio, and the receiver's noise */

	if (r < 0)
		r = 0;
	if (r > 1023)
		r = 1023;
	w_blk[w_n++] = (int16_t)((r - 512) * 16);
	w_samples++;
	now = w_samples / 24u;
	if (w_n == WIRE_BLOCK) {
		w_n = 0;
		if (wtap)
			wtap(w_blk, WIRE_BLOCK);
	}
	if (w_poll_every && w_samples % w_poll_every == 0) {
		const uint8_t *got = 0;
		unsigned n = FSKRX_Poll(&got);

		if (n && w_ngot < 8u) {
			memcpy(w_got[w_ngot], got, n);
			w_got_len[w_ngot++] = n;
		}
	}
}

static void w_quiet(unsigned ms)
{
	for (unsigned i = 0; i < ms * 24u; i++)
		w_sample(0);
}

/* a frame as Bell 202, 16 flags before, 2 after, the tones 3000 wire units (about 190 ADC steps) at the peak */
static void w_frame(const uint8_t *frame, unsigned len)
{
	static double ph;
	Ax25Tx_t t;
	double t_bit = 0;
	int lv;

	AX25_TxStart(&t, frame, len, 16, 2);
	while ((lv = AX25_TxNext(&t)) >= 0)
		for (t_bit += 20.0; t_bit >= 1.0; t_bit -= 1.0) {
			w_sample(3000 * sin(ph));
			ph += 2 * M_PI * (lv ? 1200.0 : 2200.0) / 24000.0;
		}
}

static unsigned tones(uint8_t *out, const uint8_t *frame, unsigned len, unsigned pre, unsigned post)
{
	Ax25Tx_t t;
	unsigned n = 0;
	int lv;

	AX25_TxStart(&t, frame, len, pre, post);
	while ((lv = AX25_TxNext(&t)) >= 0)
		out[n++] = (uint8_t)lv;
	return n;
}

static unsigned wordize(uint8_t *bits, unsigned nbits, unsigned k, uint16_t *words)
{
	unsigned nw = (nbits + 15u) / 16u;

	for (unsigned w = 0; w < nw; w++) {
		uint8_t b[16];
		for (unsigned i = 0; i < 16; i++) {
			unsigned at = w * 16u + i;
			b[i] = at < nbits ? bits[at] : 0;
		}
		words[w] = pack16(b, k);
	}
	return nw;
}

int main(void)
{
	static const char info[] = "!0000.00N/00000.00W>test";
	uint8_t frame[256], bits[4096], badbits[4096];
	unsigned len, nbits, cases = 0;

	len = AX25_BuildUi(frame, sizeof frame, "APZUV5", "KD3ABW-1", "WIDE1-1,WIDE2-1",
	                   (const uint8_t *)info, sizeof info - 1u);
	CHECK(len > 18u, "built a frame (%u bytes)", len);
	nbits = tones(bits, frame, len, 16, 1);       /* one closing flag: the tail path must deliver it */

	for (unsigned k = 0; k < 4; k++) {
		for (unsigned tail = 0; tail < 2; tail++)
			for (unsigned done = 0; done < 2; done++) {
				/* play it on a clean decoder too, for the frame comparison */
				const uint8_t *got = 0;
				unsigned n;
				now = 0; flags = 0; nfifo = rdfifo = 0; arms = 0;
				unsigned frames0 = FSKRX_Stat()->frames, bad0 = FSKRX_Stat()->bad;
				FSKRX_Start(FSKRX_MODE_APRS);
				uint16_t words[2048];
				unsigned nw = wordize(bits, nbits, k, words);
				for (unsigned i = 0; i < nw; i++)
					fifo[nfifo++] = words[i];
				flags |= BK4819_INT_FSK_SYNC;
				(void)FSKRX_Poll(&got);
				unsigned limit = tail ? ((nw - 1u) / 7u) * 7u : nw;
				n = 0;
				for (unsigned at = 0; at < limit && !n; at += 7u) {
					flags |= BK4819_INT_FSK_FULL;
					now += 93;
					n = FSKRX_Poll(&got);
				}
				if (!n) {
					if (done) { flags |= BK4819_INT_FSK_RX_DONE; n = FSKRX_Poll(&got); }
					else { now += 401; n = FSKRX_Poll(&got); }
				}
				CHECK(n == len - 2u && !memcmp(got, frame, n),
				      "order %u tail %u done %u: got %u bytes", k, tail, done, n);
				CHECK(FSKRX_Stat()->frames == frames0 + 1u && FSKRX_Stat()->bad == bad0,
				      "order %u: syncs %u frames %u bad %u", k, FSKRX_Stat()->syncs,
				      FSKRX_Stat()->frames, FSKRX_Stat()->bad);
				CHECK(FSKRX_Stat()->order == k, "order decoded is %u, wanted %u", FSKRX_Stat()->order, k);
				FSKRX_Stop();
				cases++;
			}

		/* a bit wrong in the frame: no frame, one bad FCS */
		now = 0; flags = 0; nfifo = rdfifo = 0; arms = 0;
		uint8_t bad[256];
		memcpy(bad, frame, len);
		bad[18] ^= 0x02;
		unsigned bn = tones(badbits, bad, len, 16, 1);
		uint16_t words[2048];
		unsigned nw = wordize(badbits, bn, k, words);
		unsigned frames0 = FSKRX_Stat()->frames, bad0 = FSKRX_Stat()->bad;
		for (unsigned i = 0; i < nw; i++) fifo[nfifo++] = words[i];
		FSKRX_Start(FSKRX_MODE_APRS);
		flags |= BK4819_INT_FSK_SYNC;
		const uint8_t *got = 0;
		(void)FSKRX_Poll(&got);
		unsigned n = 0;
		for (unsigned at = 0; at < nw; at += 7u) {
			flags |= BK4819_INT_FSK_FULL;
			now += 93;
			n |= FSKRX_Poll(&got);
		}
		now += 401;
		n |= FSKRX_Poll(&got);
		CHECK(n == 0 && FSKRX_Stat()->frames == frames0 && FSKRX_Stat()->bad == bad0 + 1u,
		      "corrupt order %u: n %u frames %u bad %u", k, n, FSKRX_Stat()->frames, FSKRX_Stat()->bad);
		FSKRX_Stop();
		cases++;
	}

	/* RX_DONE while not in a packet must not re-arm the receiver every poll */
	now = 0; flags = 0; nfifo = rdfifo = 0; arms = 0;
	const uint8_t *got = 0;
	unsigned done0 = FSKRX_Stat()->done;
	FSKRX_Start(0);                      /* old apps pass 0; it maps to the one working profile */
	CHECK(FSKRX_Stat()->mode == FSKRX_MODE_APRS, "mode 0 did not select the APRS profile");
	for (int i = 0; i < 4; i++) {
		flags |= BK4819_INT_FSK_RX_DONE;
		(void)FSKRX_Poll(&got);
	}
	CHECK(arms == 1, "stale RX_DONE re-armed %u times", arms - 1u);
	CHECK(FSKRX_Stat()->done == done0, "stale RX_DONE counted");

	FSKRX_Stop();

#if DEBUGGING
	{
		uint16_t v = 0;

		/* a profile field set from the monitor re-arms with it; unknown registers are refused */
		now = 0; flags = 0; nfifo = rdfifo = 0; arms = 0; carrier = false;
		FSKRX_Start(FSKRX_MODE_APRS);
		CHECK(FSKRX_GetReg(0x58, &v) && v == 0x33C3u && last_ctrl == 0x33C3u, "58 starts at %04X", v);
		CHECK(FSKRX_SetReg(0x58, 0x33C7u) && arms == 2u && last_ctrl == 0x33C7u, "58 set: arms %u ctrl %04X",
		      arms, last_ctrl);
		CHECK(FSKRX_SetReg(0x59, 0xF018u) && last_pre == 0x0018u, "59 kept bits 11-0 only: %04X", last_pre);
		CHECK(!FSKRX_SetReg(0x5A, 1) && !FSKRX_GetReg(0x00, &v) && arms == 3u, "an unknown register was taken");
		CHECK(FSKRX_SetReg(0x58, 0x33C3u) && FSKRX_SetReg(0x59, 0x0068u), "profile put back");

		/* the carrier and sync events, with the time from one to the other */
		arms = 0;
		(void)FSKRX_Poll(&got);
		carrier = true; now = 1000;
		(void)FSKRX_Poll(&got);
		CHECK(!strcmp(last_event, "fsk car 1 123"), "carrier event: %s", last_event);
		now = 1250; flags |= BK4819_INT_FSK_SYNC;
		(void)FSKRX_Poll(&got);
		CHECK(!strcmp(last_event, "fsk sync 250 123"), "sync event: %s", last_event);
		now = 1700;                      /* no words: the tail path ends it and re-arms */
		(void)FSKRX_Poll(&got);
		CHECK(arms == 1u, "tail re-armed %u times", arms);
		carrier = false; now = 2000;
		(void)FSKRX_Poll(&got);
		CHECK(!strcmp(last_event, "fsk car 0 1000"), "carrier end event: %s", last_event);

		/* the re-arm timer: off by default, then every MS while no packet is read, never inside one */
		arms = 0; now = 10000;
		(void)FSKRX_Poll(&got);
		CHECK(arms == 0u, "re-armed with the timer off");
		FSKRX_SetRearm(300);
		CHECK(FSKRX_Rearm() == 300u, "rearm reads %u", FSKRX_Rearm());
		(void)FSKRX_Poll(&got);
		CHECK(arms == 1u, "timer re-armed %u times after a long wait", arms);
		now += 299; (void)FSKRX_Poll(&got);
		CHECK(arms == 1u, "re-armed before 300 ms");
		now += 1; (void)FSKRX_Poll(&got);
		CHECK(arms == 2u, "not re-armed at 300 ms (%u)", arms);
		flags |= BK4819_INT_FSK_SYNC;
		(void)FSKRX_Poll(&got);
		now += 350; (void)FSKRX_Poll(&got);
		CHECK(arms == 2u, "the timer re-armed inside a packet");
		FSKRX_SetRearm(0);
		FSKRX_Stop();
		cases++;

		/* words read twice in a row are counted (flag fill aside), and the packet's end event gives the longest
		 * time between two FIFO batches and the packet's repeats */
		static const uint16_t REP[14] = { 0xFEFE, 0xFEFE, 0x1234, 0x1234, 0x5678, 0x5678, 0x5678,
		                                  0x9ABC, 0x1111, 0x2222, 0x3333, 0x4444, 0x5555, 0x6666 };
		uint16_t reps0;

		now = 20000; flags = 0; nfifo = rdfifo = 0; arms = 0; carrier = false; delays = 0;
		FSKRX_Start(FSKRX_MODE_APRS);
		reps0 = FSKRX_Reps();
		for (unsigned i = 0; i < 14u; i++)
			fifo[nfifo++] = REP[i];
		flags |= BK4819_INT_FSK_SYNC;
		(void)FSKRX_Poll(&got);
		now += 93; flags |= BK4819_INT_FSK_FULL; (void)FSKRX_Poll(&got);
		now += 120; flags |= BK4819_INT_FSK_FULL; (void)FSKRX_Poll(&got);
		now += 401; (void)FSKRX_Poll(&got);
		CHECK((uint16_t)(FSKRX_Reps() - reps0) == 3u, "repeats counted %u, wanted 3", FSKRX_Reps() - reps0);
		CHECK(!strcmp(last_event, "fsk tail 120 3"), "end event: %s", last_event);
		CHECK(delays == 0u, "paused between FIFO reads with the gap off (%u)", delays);

		/* the pause between the FIFO reads of a batch: 6 pauses for 7 reads */
		FSKRX_SetGap(150);
		CHECK(FSKRX_Gap() == 150u, "gap reads %u", FSKRX_Gap());
		nfifo = rdfifo = 0;
		for (unsigned i = 0; i < 7u; i++)
			fifo[nfifo++] = REP[7u + i];
		flags |= BK4819_INT_FSK_SYNC; (void)FSKRX_Poll(&got);
		now += 93; flags |= BK4819_INT_FSK_FULL; (void)FSKRX_Poll(&got);
		CHECK(delays == 6u && delay_us == 150u, "pauses %u of %u us", delays, (unsigned)delay_us);
		now += 401; (void)FSKRX_Poll(&got);
		FSKRX_SetGap(0);

		/* re-arm when a signal comes: not by default; with ONSET, without and with the modem turned off first; never
		 * when the sync came in the same poll */
		arms = 0; writes58 = 0; now += 1000;
		carrier = true; (void)FSKRX_Poll(&got);
		CHECK(arms == 0u, "re-armed at a signal with the option off");
		carrier = false; now += 10; (void)FSKRX_Poll(&got);
		FSKRX_SetOpt(FSKRX_OPT_ONSET);
		CHECK(FSKRX_Opt() == FSKRX_OPT_ONSET, "opt reads %u", FSKRX_Opt());
		carrier = true; now += 10; (void)FSKRX_Poll(&got);
		CHECK(arms == 1u && writes58 == 0u, "ONSET: arms %u, REG_58 writes %u", arms, writes58);
		now += 10; (void)FSKRX_Poll(&got);
		CHECK(arms == 1u, "ONSET re-armed again while the signal stayed");
		carrier = false; now += 10; (void)FSKRX_Poll(&got);
		FSKRX_SetOpt(FSKRX_OPT_ONSET | FSKRX_OPT_RESET);
		carrier = true; now += 10; (void)FSKRX_Poll(&got);
		CHECK(arms == 2u && writes58 == 1u && last58 == 0x33C2u, "ONSET+RESET: arms %u, REG_58 writes %u (%04X)",
		      arms, writes58, last58);
		carrier = false; now += 10; (void)FSKRX_Poll(&got);
		carrier = true; now += 10; flags |= BK4819_INT_FSK_SYNC; (void)FSKRX_Poll(&got);
		CHECK(arms == 2u, "ONSET re-armed over a sync in the same poll");
		now += 401; (void)FSKRX_Poll(&got);  /* the tail ends that packet: one arm */
		carrier = false; now += 10; (void)FSKRX_Poll(&got);

		/* CARRIER: the re-arm timer runs only while a signal is there */
		FSKRX_SetOpt(FSKRX_OPT_CARRIER);
		FSKRX_SetRearm(300);
		arms = 0; writes58 = 0; now += 1000; (void)FSKRX_Poll(&got);
		CHECK(arms == 0u, "CARRIER: re-armed with no signal");
		carrier = true; now += 10; (void)FSKRX_Poll(&got);
		CHECK(arms == 1u && writes58 == 0u, "CARRIER: arms %u with a signal, REG_58 writes %u", arms, writes58);
		FSKRX_SetRearm(0);
		FSKRX_SetOpt(0);
		carrier = false; now += 10; (void)FSKRX_Poll(&got);
		FSKRX_Stop();
		cases++;
	}
#endif

	{
		/* the wire: two frames and the first again 2 s later, each handed out once (three slicers decode them) */
		static const char info2[] = ">another station's status";
		uint8_t frame2[256];
		unsigned len2 = AX25_BuildUi(frame2, sizeof frame2, "APDW17", "K3YLE", "",
		                             (const uint8_t *)info2, sizeof info2 - 1u);
		unsigned arms0, frames0, words0;

		flags = 0; nfifo = rdfifo = 0; arms = 0; chip_on = false; chip_offs = mutes = 0;
		wire_starts = wire_stops = 0;
		arms0 = arms;
		frames0 = FSKRX_Stat()->frames;
		words0 = FSKRX_Stat()->words;
		FSKRX_Start(FSKRX_MODE_WIRE);
		CHECK(FSKRX_Stat()->mode == FSKRX_MODE_WIRE && wtap && wire_starts == 1u, "the wire did not start (mode %u)",
		      FSKRX_Stat()->mode);
		CHECK(arms == arms0 && !chip_on && mutes == 0u, "the chip's modem was armed with the wire (arms %u)", arms);
		w_ngot = 0;
		w_quiet(300);
		w_frame(frame, len);
		w_quiet(200);
		w_frame(frame2, len2);
		w_quiet(2000);
		w_frame(frame, len);
		w_quiet(300);
		CHECK(w_ngot == 3u, "the wire handed out %u frames, wanted 3", w_ngot);
		CHECK(w_got_len[0] == len - 2u && !memcmp(w_got[0], frame, len - 2u), "wire frame 1 wrong (%u bytes)",
		      w_got_len[0]);
		CHECK(w_got_len[1] == len2 - 2u && !memcmp(w_got[1], frame2, len2 - 2u), "wire frame 2 wrong (%u bytes)",
		      w_got_len[1]);
		CHECK(w_got_len[2] == len - 2u && !memcmp(w_got[2], frame, len - 2u), "wire frame 3 wrong (%u bytes)",
		      w_got_len[2]);
		CHECK(FSKRX_Stat()->frames == frames0 + 3u && FSKRX_Stat()->order < 3u, "wire counts: frames %u order %u",
		      FSKRX_Stat()->frames - frames0, FSKRX_Stat()->order);
		CHECK(FSKRX_Stat()->words > words0, "the wire's bits were not counted");
#if DEBUGGING
		CHECK(!strncmp(last_event, "fsk frame ", 10), "wire frame event: %s", last_event);
		CHECK(FSKRX_Lost() == 0u, "bits lost with the loop polling every 20 ms: %u", FSKRX_Lost());
#endif

		/* the profile and the sync word change nothing on the wire */
		FSKRX_SetSync(0x1234, 0x5678);
		FSKRX_SetSync(0, 0);
		CHECK(arms == arms0 && !chip_on, "FSKRX_SetSync armed the chip's modem on the wire");
#if DEBUGGING
		CHECK(FSKRX_SetReg(0x58, 0x33C3u) && arms == arms0 && !chip_on, "FSKRX_SetReg armed the chip on the wire");
#endif

		/* the main loop stalls 600 ms in a frame: that frame is lost, bits are counted lost, the next one decodes */
		w_ngot = 0;
		w_quiet(100);
		w_poll_every = 0;
		w_frame(frame2, len2);
		w_quiet(200);
		w_poll_every = 480;
		w_quiet(300);
		w_frame(frame, len);
		w_quiet(300);
		CHECK(w_ngot >= 1u && w_got_len[w_ngot - 1u] == len - 2u && !memcmp(w_got[w_ngot - 1u], frame, len - 2u),
		      "after a stall: %u frames", w_ngot);
#if DEBUGGING
		CHECK(FSKRX_Lost() > 0u, "a 600 ms stall lost no bits");
		CHECK(!strncmp(last_event, "fsk frame ", 10), "event after the stall: %s", last_event);
#endif

		/* stopped: the wire is given back, the chip untouched */
		FSKRX_Stop();
		CHECK(!wtap && wire_stops == 1u && chip_offs == 0u, "stop: wire %p, stops %u, chip offs %u", (void *)wtap,
		      wire_stops, chip_offs);

		/* someone else has the wire: the chip's modem instead */
		wire_taken = true;
		arms0 = arms;
		FSKRX_Start(FSKRX_MODE_WIRE);
		CHECK(FSKRX_Stat()->mode == FSKRX_MODE_APRS && arms == arms0 + 1u && chip_on && !wtap,
		      "the wire taken: mode %u, arms %u", FSKRX_Stat()->mode, arms - arms0);
		wire_taken = false;

		/* from the chip's modem to the wire: the chip off, the audio back through the radio's mute */
		FSKRX_Start(FSKRX_MODE_WIRE);
		CHECK(FSKRX_Stat()->mode == FSKRX_MODE_WIRE && wtap && !chip_on && chip_offs == 1u && mutes == 1u &&
		      mute_ms == 10u, "chip to wire: mode %u, chip offs %u, mutes %u (%u ms)", FSKRX_Stat()->mode, chip_offs,
		      mutes, mute_ms);
		/* started again on the wire: the wire is taken back, not refused for being its own */
		FSKRX_Start(FSKRX_MODE_WIRE);
		CHECK(FSKRX_Stat()->mode == FSKRX_MODE_WIRE && wtap && wire_starts == 3u, "wire restarted: mode %u, starts %u",
		      FSKRX_Stat()->mode, wire_starts);
		/* and back to the chip's modem */
		FSKRX_Start(FSKRX_MODE_APRS);
		CHECK(FSKRX_Stat()->mode == FSKRX_MODE_APRS && !wtap && chip_on, "wire to chip: mode %u",
		      FSKRX_Stat()->mode);
		FSKRX_Stop();
		cases++;

#if DEBUGGING
		/* !fsk wire 1: the wire at once (the audio the chip muted brought back), and for every start whatever is
		 * asked; !fsk wire 0: the chip again */
		FSKRX_Start(FSKRX_MODE_APRS);
		mutes = 0;
		FSKRX_SetOpt(FSKRX_OPT_WIRE);
		CHECK(FSKRX_Stat()->mode == FSKRX_MODE_WIRE && wtap && !chip_on && mutes == 1u, "opt WIRE: mode %u, mutes %u",
		      FSKRX_Stat()->mode, mutes);
		FSKRX_Start(FSKRX_MODE_APRS);
		CHECK(FSKRX_Stat()->mode == FSKRX_MODE_WIRE && wtap, "opt WIRE: an app's start took the chip");
		w_ngot = 0;
		w_frame(frame2, len2);
		w_quiet(300);
		CHECK(w_ngot == 1u && w_got_len[0] == len2 - 2u, "opt WIRE: %u frames", w_ngot);
		FSKRX_SetOpt(0);
		CHECK(FSKRX_Stat()->mode == FSKRX_MODE_APRS && !wtap && chip_on, "opt 0: mode %u", FSKRX_Stat()->mode);
		FSKRX_Stop();
		FSKRX_SetOpt(FSKRX_OPT_WIRE);    /* stopped: nothing starts */
		CHECK(!wtap && !chip_on, "opt WIRE started a stopped receiver");
		FSKRX_SetOpt(0);
		cases++;
#endif
	}
	(void)cases;
	printf(fails ? "FAIL (%d)\n" : "PASS: %u mocked FIFO captures and wire runs\n", fails ? fails : (int)cases);
	return fails ? 1 : 0;
}
