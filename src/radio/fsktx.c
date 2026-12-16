/* Open-UV5R-Mini: APRS out through the BK4819's FFSK modem (experimental). See radio/fsktx.h. */
#include "radio/fsktx.h"
#include "driver/bk4819.h"
#include "driver/system.h"
#include "radio/fskrx.h"

/* The FIFO is topped up by the clock, not by the chip's "almost empty" interrupt, whose behaviour on this radio is
 * unknown (on receive, the "almost full" one needed care: radio/fskrx.c). At 1200 bits/s the chip takes a word every
 * 13.3 ms. Counting only words it has surely taken (START_MS late, rounded down), the FIFO is topped up to TOP_WORDS
 * once at most LOW_WORDS can be left in it: it never holds more than 128 words, and never runs dry while the main
 * loop is this one. */
#define LOW_WORDS   64u                  /* about 850 ms of bits still queued */
#define TOP_WORDS   120u                 /* 8 words (107 ms) of room left for a clock that runs fast */
#define START_MS    20u                  /* the chip's start may be this late */
#define LATE_MS     250u                 /* past the packet's own time: stop waiting for "TX done" */

/* The transmit profile: the UV-K5 community's values for this chip's FFSK transmitter (MDC1200 and AIRCOPY in the
 * open UV-K5 firmwares, Apache-2.0; values only) read with Beken's register list. Not tried on this radio. */
static const BK4819_FskTxCfg_t s_cfg = {
	.tx_ctrl = 0x20C3u,                  /* REG_58: TX FFSK 1200/1800 (bits 15-13 = 1), bits 7-6 = 3, bandwidth 1, on */
	.tx_preamble = 0x0068u,              /* REG_59: 7-byte preamble, 32-bit sync word */
	.tx_gain = 0x00E0u,                  /* REG_70: tone 2/FSK on, tuning gain 96: the deviation */
	.tx_tone_word = 0x3065u,             /* REG_72: 1200 Hz (12389 = 1200 x 10.32444) */
	.tx_crc_word = 0xAA30u,              /* REG_5C: no CRC of the chip's own */
};

static FskTxStat_t s_st;

/* eight line levels, the oldest first, as one byte in this order (bit 0: the oldest in the low bit) */
static uint8_t pack8(const uint8_t lv[8], uint8_t order)
{
	uint8_t v = 0;

	for (unsigned i = 0; i < 8u; i++)
		v |= (uint8_t)(lv[i] << ((order & 1u) ? i : 7u - i));
	return v;
}

/* the next line level; after the last flag the line alternates (NRZI zeros: no flag, no abort) to fill the byte */
static uint8_t level(FskTx_t *t)
{
	int lv = AX25_TxNext(&t->ax);

	if (lv >= 0)
		return (uint8_t)lv;
	t->ax.level = !t->ax.level;
	return t->ax.level ? 1u : 0u;
}

bool FSKTX_Encode(FskTx_t *t, const uint8_t *frame, unsigned len, unsigned pre, unsigned post, uint8_t order)
{
	Ax25Tx_t dry;
	uint8_t first[8];
	uint32_t bits = 0;
	int lv;

	if (!frame || !len || order > 3u)
		return false;
	AX25_TxStart(&dry, frame, len, pre, post);
	while ((lv = AX25_TxNext(&dry)) >= 0) {
		if (bits < 8u)
			first[bits] = (uint8_t)lv;   /* AX25_TxStart sends one flag first at least */
		if (++bits > FSKTX_MAX_BYTES * 8u)
			return false;
	}
	t->bytes = (uint16_t)((bits + 7u) / 8u);
	t->words = (uint16_t)((t->bytes + 1u) / 2u);
	t->given = 0;
	t->order = order;
	/* A flag leaves the line where it found it, so four of them as the sync word end on the level the frame's line
	 * starts from: the receiver sees one run of flags. */
	t->sync = pack8(first, order);
	AX25_TxStart(&t->ax, frame, len, pre, post);
	return true;
}

uint16_t FSKTX_SyncWord(const FskTx_t *t)
{
	return (uint16_t)(t->sync << 8 | t->sync);
}

bool FSKTX_NextWord(FskTx_t *t, uint16_t *w)
{
	uint8_t lv[8], b[2];

	if (t->given >= t->words)
		return false;
	for (unsigned s = 0; s < 2u; s++) {  /* the last word's second byte may be past the length: the chip leaves it */
		for (unsigned i = 0; i < 8u; i++)
			lv[i] = level(t);
		b[s] = pack8(lv, t->order);
	}
	*w = (t->order & 2u) ? (uint16_t)(b[1] << 8 | b[0]) : (uint16_t)(b[0] << 8 | b[1]);
	t->given++;
	return true;
}

uint8_t FSKTX_ResolveOrder(uint8_t order)
{
	if (order <= 3u)
		return order;
	order = FSKRX_LearnedOrder();
	return order <= 3u ? order : (uint8_t)FSKTX_ORDER_DEFAULT;
}

/* words the chip has surely taken by ms after the start: none during the preamble and the sync word */
static uint32_t taken(uint32_t ms)
{
	const uint32_t head = (FSKTX_PRE_BYTES + FSKTX_SYNC_BYTES) * 8u * 1000u;   /* in 1/1200 ms */

	ms = ms > START_MS ? ms - START_MS : 0u;
	return ms * 1200u <= head ? 0u : (ms * 1200u - head) / 16000u;
}

bool FSKTX_Send(const uint8_t *frame, unsigned len, unsigned pre_flags, uint8_t order)
{
	FskTx_t t;
	uint16_t w, sync;
	uint32_t t0, el, limit;
	unsigned n;
	bool done = false;

	s_st.bytes = s_st.refills = s_st.ms = 0;
	s_st.order = order = FSKTX_ResolveOrder(order);
	s_st.result = FSKTX_REFUSED;
	if (!FSKTX_Encode(&t, frame, len, pre_flags, FSKTX_POST_FLAGS, order))
		return false;
	s_st.bytes = t.bytes;
	sync = FSKTX_SyncWord(&t);
	BK4819_FskTxOn(&s_cfg, sync, sync, t.bytes);
	SYSTEM_DelayMs(30);                  /* TEXT's waits (app/textcore.c), kept as they are known to work */
	BK4819_FskTxClear(&s_cfg);
	SYSTEM_DelayMs(20);
	for (n = 0; n < FSKTX_FIFO_WORDS && FSKTX_NextWord(&t, &w); n++)
		BK4819_FskTxWrite(w);
	BK4819_FskTxGo(&s_cfg);
	t0 = SYSTEM_Ms();
	/* preamble, sync word and data at 1200 bits/s, 20/3 ms a byte */
	limit = ((uint32_t)t.bytes + FSKTX_PRE_BYTES + FSKTX_SYNC_BYTES) * 20u / 3u + LATE_MS;
	for (;;) {
		el = (uint32_t)(SYSTEM_Ms() - t0);
		if (BK4819_TakeFlags(BK4819_INT_FSK_TX_DONE)) {
			done = true;
			break;
		}
		if (el > limit)
			break;
		if (t.given < t.words) {
			uint32_t gone = taken(el), left = t.given > gone ? t.given - gone : 0u;

			if (left <= LOW_WORDS) {
				for (n = left; n < TOP_WORDS && FSKTX_NextWord(&t, &w); n++)
					BK4819_FskTxWrite(w);
				s_st.refills++;
			}
		}
		SYSTEM_WatchdogClear();
	}
	s_st.ms = (uint16_t)(SYSTEM_Ms() - t0);
	BK4819_FskTxOff();
	s_st.result = t.given < t.words ? FSKTX_SHORT : done ? FSKTX_OK : FSKTX_NO_DONE;
	return t.given >= t.words;
}

const FskTxStat_t *FSKTX_Stat(void)
{
	return &s_st;
}

void FSKTX_Refused(void)
{
	s_st.bytes = s_st.refills = s_st.ms = 0;
	s_st.result = FSKTX_REFUSED;
}
