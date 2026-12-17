/* Open-UV5R-Mini: APRS receive through the BK4819's FSK modem (experimental), or through the receive-audio wire and
 * the software demodulator (FSKRX_MODE_WIRE). See radio/fskrx.h. */
#include "radio/fskrx.h"
#include "driver/bk4819.h"
#include "driver/system.h"
#include "driver/wire.h"
#include "radio/afsk.h"
#include "radio/ax25.h"
#include "radio/radio.h"
#include "app/monitor.h"

/* The FIFO is 8 words deep. Reading exactly the almost-full threshold can leave it at the threshold when a
 * backlog has built up (e.g. 8 words queued, threshold 4, read 4), and then no further almost-full interrupt is
 * generated. Set the threshold to 7 and read 7 words: the FIFO always drops to 0 or 1 word, below the threshold,
 * and all 7 reads are real words (never an empty-FIFO stale repeat). */
#define FULL_WORDS   7u
#define TAIL_MS      400u                /* no bytes this long in a packet: it is over (the chip's byte count stops with the
                                          * carrier, so the packet's end often never comes): take what is left */
#define TAIL_WORDS   8u

/* The single receiver profile verified on the NRF V0.27 radio (BK4819 0x4819, 2026-12-15): FFSK 1200/2400,
 * 32-bit FEFE sync word, tone 1 at 2200 Hz, 1200 Hz bit clock, no chip CRC. The AF/IF values below bypass the AF Rx
 * filters and use the wide IF filter with the post-FM gain; they are kept here so gain and filter changes do not
 * touch the register sequence. A debug build can change it from the monitor (!fsk, FSKRX_SetReg). */
#if DEBUGGING
#define CFG_CONST
#else
#define CFG_CONST const
#endif
static CFG_CONST BK4819_FskRxCfg_t s_cfg = {
	.rx_ctrl = 0x33C3u,          /* FFSK 1200/2400 RX, gain 3, bits 7-6 = 3, bandwidth 1, FSK on */
	.rx_preamble = 0x0068u,      /* 7-byte preamble, 32-bit sync word */
	.rx_tone_gain = 0x0000u,     /* no tone generators needed in FFSK receive */
	.rx_tone1_word = 22714u,     /* 2200 Hz (space) */
	.rx_bitrate_word = 0x3065u,  /* 1200 Hz (mark and bit clock) */
	.rx_crc_word = 0xAA30u,      /* no CRC of the chip's own */
	.rx_if = 0x7E2Cu,            /* 9 kHz IF filter, 6 dB post-FM demod gain */
	.rx_af_gain = 0xB3FFu,       /* AF Rx gain fully open */
	.rx_af_bypass = 0x0700u,     /* disable AF Rx HPF300, LPF3K and de-emphasis */
	.rx_af_hpf_1 = 0x9009u,      /* 300 Hz AF Rx response coefficient, word 1 */
	.rx_af_hpf_2 = 0x31A9u,      /* 300 Hz AF Rx response coefficient, word 2 */
	.rx_af_lpf_3000 = 0xF50Bu,   /* 3000 Hz AF Rx response coefficient */
};

/* The wire (FSKRX_MODE_WIRE): the demodulator runs in the wire's interrupt, a block of WIRE_BLOCK samples at a time
 * summed in pairs (12 kHz), and leaves each slicer's bits in its own ring; FSKRX_Poll gives them to that slicer's
 * AX.25 receiver. A ring holds WQ_BITS bits, so the main loop may stall for that long (370 ms) without a bit lost. */
#define WQ_BYTES 56u
#define WQ_BITS  (WQ_BYTES * 8u)
#define WIRE_DUP_MS 1000u                /* the same frame again this soon: another slicer's copy, not handed out */

typedef struct {
	Afsk_t            d;
	uint8_t           q[AFSK_SLICERS][WQ_BYTES];
	volatile uint16_t head[AFSK_SLICERS];   /* the interrupt's: where the next bit goes */
	volatile uint16_t tail[AFSK_SLICERS];   /* the poll's: the next bit to take */
	volatile uint16_t lost;              /* bits dropped with a ring full */
	uint16_t          lost_seen;         /* lost when the poll last said so */
	uint16_t          fcs, len;          /* the last frame handed out */
	uint32_t          ms;                /* and when */
	uint32_t          start;             /* SYSTEM_Ms when the wire started */
	uint8_t           bits;              /* slicer 0's bits towards the next of s_st.words */
} Wire_t;

/* The RAM region is full (AGENTS.md), so the wire takes the place of the fourth FIFO receiver: only the chip's modem
 * uses four, and only one of the two runs at a time. */
static union {
	Ax25Rx_t rx[4];                      /* the chip's modem: one receiver for each byte and bit order */
	struct {
		Ax25Rx_t rx[AFSK_SLICERS];       /* the wire: one receiver for each slicer */
		Wire_t   w;
	} wire;
} s_u;
#define s_rx (s_u.rx)
_Static_assert(sizeof s_u == 4u * sizeof(Ax25Rx_t), "the wire's state must fit in the fourth FIFO receiver");
_Static_assert(WIRE_BLOCK % 2u == 0u, "the wire's blocks are summed in pairs");
_Static_assert(WQ_BITS <= 0xFFFFu, "ring positions are 16 bits");

static uint8_t     s_out[AX25_MAX_FRAME];
static FskRxStat_t s_st;
static bool        s_on, s_in_packet;
static uint16_t    s_got;                /* words of this packet */
static uint32_t    s_t;                  /* SYSTEM_Ms of the last arming or sync */
static uint16_t    s_raw[FSKRX_RAW];
static uint8_t     s_raw_i, s_raw_n;
static uint16_t    s_fix_hi, s_fix_lo;   /* a fixed sync word (debug), 0 = the AX.25 flags */
static uint8_t     s_learned = 0xFF;     /* FSKRX_LearnedOrder */
#if DEBUGGING
static uint16_t    s_rearm_ms;           /* FSKRX_SetRearm */
static bool        s_car;                /* RADIO_Carrier at the last poll */
static uint32_t    s_car_t;              /* SYSTEM_Ms when it came */
static uint8_t     s_opt;                /* FSKRX_SetOpt */
static uint16_t    s_gap_us;             /* FSKRX_SetGap */
static uint16_t    s_prev_w;             /* the packet's word before, for the repeat count */
static uint16_t    s_reps, s_pkt_reps;   /* a word read twice in a row: since power-on, in this packet */
static uint32_t    s_batch_t;            /* SYSTEM_Ms of this packet's last FIFO batch, 0 none yet */
static uint16_t    s_gap_max;            /* the longest time between two FIFO batches of this packet */
#endif

static void arm(void)
{
	if (s_fix_hi || s_fix_lo)
		BK4819_FskRxOn(&s_cfg, s_fix_hi, s_fix_lo, (uint8_t)FSKRX_LEN, FULL_WORDS);
	else
		BK4819_FskRxOn(&s_cfg, 0xFEFEu, 0xFEFEu, (uint8_t)FSKRX_LEN, FULL_WORDS);
	s_in_packet = false;
	s_got = 0;
	s_t = SYSTEM_Ms();
	for (int k = 0; k < 4; k++)
		AX25_RxInit(&s_rx[k]);
}

/* one bit of slicer k into its ring, in the wire's interrupt; dropped (and counted) if the ring is full */
static void wire_put(Wire_t *w, unsigned k, unsigned bit)
{
	uint16_t h = w->head[k], next = (uint16_t)(h + 1u == WQ_BITS ? 0u : h + 1u);
	uint8_t m = (uint8_t)(1u << (h & 7u));

	if (next == w->tail[k]) {
		w->lost++;
		return;
	}
	if (bit)
		w->q[k][h >> 3] |= m;
	else
		w->q[k][h >> 3] &= (uint8_t)~m;
	w->head[k] = next;
}

/* the wire's tap (driver/wire.h): in its interrupt, every WIRE_BLOCK samples at 24 kHz */
static void wire_tap(const int16_t *x, uint32_t n)
{
	Wire_t *w = &s_u.wire.w;

	for (uint32_t i = 0; i + 1u < n; i += 2u) {
		unsigned m = AFSK_Sample(&w->d, (int16_t)(x[i] + x[i + 1u]));   /* each is +-8192: the sum fits */

		for (unsigned k = 0; m; k++, m >>= 1)
			if (m & 1u)
				wire_put(w, k, w->d.level >> k & 1u);
	}
}

static bool wire_start(void)
{
	Wire_t *w = &s_u.wire.w;

	if (BK4819_FskRxActive()) {          /* the chip's modem has the audio muted: back in 10 ms if the squelch is open */
		BK4819_FskRxOff();
		RADIO_MuteRx(10);
	}
	AFSK_Init(&w->d);
	for (unsigned k = 0; k < AFSK_SLICERS; k++) {
		w->head[k] = w->tail[k] = 0;
		AX25_RxInit(&s_u.wire.rx[k]);
	}
	w->lost = w->lost_seen = 0;
	w->fcs = w->len = 0;
	w->ms = 0;
	w->start = SYSTEM_Ms();
	w->bits = 0;
	return WIRE_Start(wire_tap);         /* false: someone else has the wire */
}

void FSKRX_Start(uint8_t mode)
{
	if (s_on && s_st.mode == FSKRX_MODE_WIRE)
		WIRE_Stop();
	s_st.order = 0xFF;
	s_on = true;
#if DEBUGGING
	if (s_opt & FSKRX_OPT_WIRE)
		mode = FSKRX_MODE_WIRE;
#endif
	if (mode == FSKRX_MODE_WIRE && wire_start()) {
		s_st.mode = FSKRX_MODE_WIRE;
		s_in_packet = false;
		return;
	}
	s_st.mode = FSKRX_MODE_APRS;         /* any other value, or the wire taken: the chip's modem */
	arm();
}

void FSKRX_Stop(void)
{
	if (s_on) {
		if (s_st.mode == FSKRX_MODE_WIRE)
			WIRE_Stop();
		else
			BK4819_FskRxOff();
	}
	s_on = false;
	s_in_packet = false;
	s_got = 0;
}

const FskRxStat_t *FSKRX_Stat(void)
{
	return &s_st;
}

unsigned FSKRX_Raw(uint16_t *out)
{
	unsigned start = (s_raw_i + FSKRX_RAW - s_raw_n) % FSKRX_RAW;
	for (unsigned k = 0; k < s_raw_n; k++)
		out[k] = s_raw[(start + k) % FSKRX_RAW];
	return s_raw_n;
}

void FSKRX_SetSync(uint16_t hi, uint16_t lo)
{
	s_fix_hi = hi;
	s_fix_lo = lo;
	if (s_on && s_st.mode != FSKRX_MODE_WIRE)
		arm();
}

bool FSKRX_Inverted(void)
{
	return false;
}

uint8_t FSKRX_LearnedOrder(void)
{
	return s_learned;
}

#if DEBUGGING
static uint16_t *field(uint8_t reg)
{
	switch (reg) {
	case 0x58: return &s_cfg.rx_ctrl;
	case 0x59: return &s_cfg.rx_preamble;
	case 0x70: return &s_cfg.rx_tone_gain;
	case 0x71: return &s_cfg.rx_tone1_word;
	case 0x72: return &s_cfg.rx_bitrate_word;
	case 0x5C: return &s_cfg.rx_crc_word;
	case 0x43: return &s_cfg.rx_if;
	case 0x48: return &s_cfg.rx_af_gain;
	case 0x2B: return &s_cfg.rx_af_bypass;
	case 0x54: return &s_cfg.rx_af_hpf_1;
	case 0x55: return &s_cfg.rx_af_hpf_2;
	case 0x75: return &s_cfg.rx_af_lpf_3000;
	default: return 0;
	}
}

bool FSKRX_GetReg(uint8_t reg, uint16_t *v)
{
	uint16_t *f = field(reg);

	if (!f)
		return false;
	*v = *f;
	return true;
}

bool FSKRX_SetReg(uint8_t reg, uint16_t v)
{
	uint16_t *f = field(reg);

	if (!f)
		return false;
	if (reg == 0x59)
		v &= 0x0FFFu;                    /* bits 15-12 are the driver's: RX on, FIFO clear */
	*f = v;
	if (s_on && s_st.mode != FSKRX_MODE_WIRE)
		arm();
	return true;
}

void FSKRX_SetRearm(uint16_t ms)
{
	s_rearm_ms = ms;
}

uint16_t FSKRX_Rearm(void)
{
	return s_rearm_ms;
}

void FSKRX_SetOpt(uint8_t opt)
{
	bool wire = (s_opt & FSKRX_OPT_WIRE) != 0;

	s_opt = opt;
	if (s_on && wire != ((opt & FSKRX_OPT_WIRE) != 0))   /* at once: the wire, or the chip's modem (not stopped
	                                                      * first: FSKRX_Start brings back the audio the chip muted) */
		FSKRX_Start((opt & FSKRX_OPT_WIRE) ? FSKRX_MODE_WIRE : FSKRX_MODE_APRS);
}

uint8_t FSKRX_Opt(void)
{
	return s_opt;
}

void FSKRX_SetGap(uint16_t us)
{
	s_gap_us = us;
}

uint16_t FSKRX_Gap(void)
{
	return s_gap_us;
}

uint16_t FSKRX_Reps(void)
{
	return s_reps;
}

uint16_t FSKRX_Lost(void)
{
	return s_on && s_st.mode == FSKRX_MODE_WIRE ? s_u.wire.w.lost : 0u;
}

uint32_t FSKRX_WireMs(void)
{
	return s_on && s_st.mode == FSKRX_MODE_WIRE ? SYSTEM_Ms() - s_u.wire.w.start : 0u;
}

/* the re-arm of the timer and of FSKRX_OPT_ONSET; with FSKRX_OPT_RESET the modem is turned off first (REG_58 bit 0) */
static void rearm(void)
{
	if (s_opt & FSKRX_OPT_RESET)
		BK4819_WriteRegister(BK4819_REG_58, (uint16_t)(s_cfg.rx_ctrl & ~1u));
	arm();
}

/* AX.25 flag fill (FE FE and its rotations, either polarity): the same word twice there is normal */
static bool flag_fill(uint16_t w)
{
	uint8_t b = (uint8_t)w;
	unsigned ones = 0;

	if ((w >> 8) != b)
		return false;
	for (; b; b &= (uint8_t)(b - 1u))
		ones++;
	return ones == 1u || ones == 7u;
}
#endif

#if MON_ENABLE
static const char TRACE_HEX[] = "0123456789ABCDEF";

static char *trace_hex(char *o, uint16_t v)
{
	for (int sh = 12; sh >= 0; sh -= 4)
		*o++ = TRACE_HEX[v >> sh & 15u];
	return o;
}

static char *trace_dec(char *o, unsigned v)
{
	char t[8];
	unsigned n = 0;

	do {
		t[n++] = (char)('0' + v % 10u);
		v /= 10u;
	} while (v && n < sizeof t);
	while (n)
		*o++ = t[--n];
	return o;
}

#if DEBUGGING
static char *put_s(char *o, const char *s)
{
	while (*s)
		*o++ = *s++;
	return o;
}
#endif

static void trace_words(const uint16_t *w, unsigned n)
{
	char b[80], *o = b;

	for (unsigned i = 0; i < n; i++) {
		if (i)
			*o++ = ' ';
		o = trace_hex(o, w[i]);
	}
	*o = 0;
	MON_Event("fskr", b);
}
#else
#define trace_words(w, n) ((void)0)
#endif

/* a good frame from receiver k: counted, and "#fsk frame K N" */
static void frame_event(unsigned k, unsigned got)
{
	s_st.order = (uint8_t)k;
	s_st.frames++;
#if MON_ENABLE
	{
		char b[16], *o = b;

		o = trace_dec(o, k);
		*o++ = ' ';
		o = trace_dec(o, got);
		*o = 0;
		MON_Event("fsk frame", b);
	}
#else
	(void)got;
#endif
}

/* one byte to receiver k, its bits high first (k bit 0 clear) or low first */
static unsigned feed(int k, uint8_t b)
{
	unsigned n = 0, got;
	for (int i = 0; i < 8; i++) {
		int bit = (k & 1) ? (b >> i & 1) : (b >> (7 - i) & 1);
		got = AX25_RxBit(&s_rx[k], bit != 0);
		if (got) {
			for (unsigned j = 0; j < got; j++)
				s_out[j] = s_rx[k].buf[j];
			n = got;
		}
	}
	return n;
}

static unsigned word(uint16_t w)
{
	unsigned n = 0, got;
	uint8_t hi = (uint8_t)(w >> 8), lo = (uint8_t)w;
	bool first;

	if (w == 0xFFFFu || w == 0x0000u)   /* FIFO empty, or no carrier: a valid HDLC tone word is never 16 equal levels */
		return 0;
#if DEBUGGING
	if (s_got && w == s_prev_w && !flag_fill(w)) {
		s_reps++;
		s_pkt_reps++;
	}
	s_prev_w = w;
#endif
	first = s_got == 0;
	if (s_got < 4u)
		s_st.last[s_got] = w;
	s_raw[s_raw_i] = w;
	s_raw_i = (uint8_t)((s_raw_i + 1u) % FSKRX_RAW);
	if (s_raw_n < FSKRX_RAW)
		s_raw_n++;
	/*
	 * The modem consumes the sync flags. If FIFO word 0 is already the AX.25 address (no opening flag is left
	 * between the sync word and the frame), start the frame here. Every AX.25 address byte has bit 0 clear, so
	 * NRZI-decoding the first tone bit as 0 seeds the bit clock. If the stream does start with flags they simply
	 * close this empty partial frame and start the real one.
	 */
	if (first && !s_fix_hi && !s_fix_lo) {
		for (int k = 0; k < 4; k++) {
			uint8_t b = (k & 2) ? lo : hi;
			bool b0 = ((k & 1) ? (b & 1u) : (b >> 7)) != 0;

			s_rx[k].in = true;
			s_rx[k].last = !b0;
		}
	}
	s_got++;
	s_st.words++;
	for (int k = 0; k < 4; k++) {        /* k bit 1: low byte first; k bit 0: low bit first within a byte */
		uint16_t bad = s_rx[k].bad_fcs;
		got = feed(k, (k & 2) ? lo : hi);
		{
			unsigned g2 = feed(k, (k & 2) ? hi : lo);   /* always both bytes */
			if (g2)
				got = g2;
		}
		if (s_rx[k].bad_fcs != bad)
			s_st.bad++;
		if (got) {
			n = got;
			s_learned = (uint8_t)k;
			frame_event((unsigned)k, got);
		}
	}
	return n;
}

/* Read the words left below the almost-full threshold at the end of a packet; the FIFO returns 0xFFFF once it is
 * empty after the modem stops. */
static unsigned drain(void)
{
	unsigned n = 0, got;

	for (unsigned i = 0; i < TAIL_WORDS; i++) {
		uint16_t w = BK4819_FskRead();
		if (w == 0xFFFFu)
			break;
		if ((got = word(w)) != 0)
			n = got;
	}
	return n;
}

#if DEBUGGING
/* "#fsk done G R" / "#fsk tail G R": the longest time in ms between two FIFO batches of the packet, and its words
 * read twice in a row */
static void end_event(const char *what)
{
	char b[32], *o = b;

	o = put_s(o, what);
	*o++ = ' ';
	o = trace_dec(o, s_gap_max);
	*o++ = ' ';
	o = trace_dec(o, s_pkt_reps);
	*o = 0;
	MON_Event("fsk", b);
}
#else
#define end_event(what) MON_Event("fsk", what)
#endif

/* the same frame as the last one handed out, this soon: another slicer's copy */
static bool wire_dup(Wire_t *w, const uint8_t *buf, unsigned n)
{
	uint16_t fcs = (uint16_t)(buf[n] | buf[n + 1u] << 8);   /* AX25_RxBit leaves the FCS after the frame */
	uint32_t now = SYSTEM_Ms();

	if (w->len == n && w->fcs == fcs && (uint32_t)(now - w->ms) < WIRE_DUP_MS)
		return true;
	w->len = (uint16_t)n;
	w->fcs = fcs;
	w->ms = now;
	return false;
}

/* The wire's bits from the interrupt to each slicer's AX.25 receiver; one new frame at most. */
static unsigned wire_poll(const uint8_t **frame)
{
	Wire_t *w = &s_u.wire.w;

#if MON_ENABLE
	if (w->lost != w->lost_seen) {       /* "#fsk lost N": bits the rings could not hold since the wire started */
		char b[16], *o = b;

		w->lost_seen = w->lost;
		o = trace_dec(o, w->lost_seen);
		*o = 0;
		MON_Event("fsk lost", b);
	}
#endif
	for (unsigned k = 0; k < AFSK_SLICERS; k++) {
		Ax25Rx_t *r = &s_u.wire.rx[k];
		uint16_t t = w->tail[k], h = w->head[k];

		while (t != h) {
			bool bit = (w->q[k][t >> 3] >> (t & 7u) & 1u) != 0;
			uint16_t bad = r->bad_fcs;
			unsigned got;

			t = (uint16_t)(t + 1u == WQ_BITS ? 0u : t + 1u);
			if (k == 0 && ++w->bits >= 16u) {
				w->bits = 0;
				s_st.words++;
			}
			got = AX25_RxBit(r, bit);
			if (r->bad_fcs != bad)
				s_st.bad++;
			if (got && !wire_dup(w, r->buf, got)) {
				w->tail[k] = t;
				for (unsigned j = 0; j < got; j++)
					s_out[j] = r->buf[j];
				frame_event(k, got);
				*frame = s_out;
				return got;
			}
		}
		w->tail[k] = t;
	}
	return 0;
}

unsigned FSKRX_Poll(const uint8_t **frame)
{
	uint16_t f;
	unsigned n = 0, got;
#if DEBUGGING
	bool rose = false;
#endif

	if (!s_on)
		return 0;
	if (s_st.mode == FSKRX_MODE_WIRE)
		return wire_poll(frame);
	if (!BK4819_FskRxArmed()) {          /* RADIO_Apply or the DTMF decoder took the chip back */
		arm();
		return 0;
	}
#if DEBUGGING
	{
		/* "#fsk car 1 RSSI" when a signal comes and "#fsk car 0 MS" (how long it was there) when it goes */
		bool c = RADIO_Carrier();

		if (c != s_car) {
			rose = c;
			char b[24], *o = b;
			uint32_t now = SYSTEM_Ms();

			s_car = c;
			o = trace_dec(put_s(o, c ? "car 1 " : "car 0 "), c ? BK4819_GetRSSI() : (unsigned)(now - s_car_t));
			*o = 0;
			if (c)
				s_car_t = now;
			MON_Event("fsk", b);
		}
	}
#endif
	f = BK4819_TakeFlags(BK4819_INT_FSK_RX);
	if (f & BK4819_INT_FSK_SYNC) {
		s_st.syncs++;
		s_in_packet = true;
		s_got = 0;
		s_t = SYSTEM_Ms();
		for (int k = 0; k < 4; k++)
			AX25_RxInit(&s_rx[k]);
#if DEBUGGING
		s_pkt_reps = 0;
		s_gap_max = 0;
		s_batch_t = 0;
		{
			/* "#fsk sync MS RSSI": MS since the signal came (0 with none) */
			char b[24], *o = b;

			o = trace_dec(put_s(o, "sync "), s_car ? (unsigned)(s_t - s_car_t) : 0u);
			*o++ = ' ';
			o = trace_dec(o, BK4819_GetRSSI());
			*o = 0;
			MON_Event("fsk", b);
		}
#else
		MON_Event("fsk", "sync");
#endif
	}
	if (f & BK4819_INT_FSK_FULL) {
		uint16_t w[FULL_WORDS];

		s_t = SYSTEM_Ms();
#if DEBUGGING
		if (s_in_packet) {
			if (s_batch_t && s_t - s_batch_t > s_gap_max)
				s_gap_max = (uint16_t)(s_t - s_batch_t > 0xFFFFu ? 0xFFFFu : s_t - s_batch_t);
			s_batch_t = s_t;
		}
#endif
		for (unsigned i = 0; i < FULL_WORDS; i++) {
			w[i] = BK4819_FskRead();
#if DEBUGGING
			if (s_gap_us && i + 1u < FULL_WORDS)
				SYSTEM_DelayUs(s_gap_us);    /* a test: does a pause between FIFO reads change the repeats? */
#endif
			if ((got = word(w[i])) != 0)
				n = got;
		}
		if (s_in_packet)
			trace_words(w, FULL_WORDS);
	}
	if ((f & BK4819_INT_FSK_RX_DONE) && s_in_packet) {
		/* the rest of the packet still in the FIFO; RX_DONE is sticky, so ignore it when no packet is being read */
		if ((got = drain()) != 0)
			n = got;
		s_st.done++;
		end_event("done");
		arm();
	} else if (s_in_packet && (uint32_t)(SYSTEM_Ms() - s_t) > TAIL_MS) {
		if ((got = drain()) != 0)
			n = got;
		end_event("tail");
		arm();
	}
#if DEBUGGING
	else if (rose && (s_opt & FSKRX_OPT_ONSET) && !s_in_packet)
		rearm();                         /* a test: a fresh sync search as the signal comes */
	else if (!s_in_packet && s_rearm_ms && (!(s_opt & FSKRX_OPT_CARRIER) || s_car) &&
	         (uint32_t)(SYSTEM_Ms() - s_t) >= s_rearm_ms)
		rearm();                         /* the sync search starts again (a test: does a fresh start catch more?) */
#endif
	if (n)
		*frame = s_out;
	return n;
}
