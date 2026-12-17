/* Test of src/radio/fskrx.c with the real src/radio/ax25.c on the PC: a Bell 202 packet as the BK4819's FIFO
 * words (13.3 ms each at 1200 bits/s), read 7 at a time on the FIFO-almost-full flag, with the tail either drained
 * on RX-done or after the carrier timeout. Covers all four byte/bit orders the receivers try. */
#include <stdio.h>
#include <string.h>
#include "driver/bk4819.h"
#include "driver/system.h"
#include "radio/ax25.h"
#include "radio/fskrx.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint32_t now;
static uint16_t flags, fifo[2048];
static unsigned nfifo, rdfifo, arms;
#if DEBUGGING
static bool carrier;
static uint16_t last_ctrl, last_pre;
static char last_event[64];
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
}
void BK4819_FskRxOff(void) {}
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
#include "radio/radio.h"
bool RADIO_Carrier(void) { return carrier; }
uint16_t BK4819_GetRSSI(void) { return 123; }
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
	}
#endif
	(void)cases;
	printf("PASS: %u mocked FIFO captures\n", cases);
	return fails ? 1 : 0;
}
