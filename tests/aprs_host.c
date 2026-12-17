/* Host test for src/radio/ax25.c, aprs.c and afsk.c (run by tests/aprs_host.py):
 *   - the FCS check value, frames built and printed back, settings packed and unpacked;
 *   - heard packets described: plain, compressed and Mic-E positions (the APRS 1.01 examples), messages;
 *   - distance and bearing;
 *   - our beacon sent as Bell 202 audio (phase-continuous tones from the AX.25 bit stream) as the receive-audio wire
 *     gives it (24 000 samples a second, the ADC's 10-bit steps around its rest, summed in pairs as radio/fskrx.c
 *     does), with noise, one tone louder than the other, a bit rate off, through the software demodulator's slicers,
 *     decoded back; and noise or a muted receiver alone, which must give no frame. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "radio/afsk.h"
#include "radio/aprs.h"
#include "radio/ax25.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int fails;

#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* the same numbers on every PC */
static uint64_t s_rand = 1;

static double urand(void)
{
	s_rand = s_rand * 6364136223846793005ull + 1442695040888963407ull;
	return ((double)(s_rand >> 11) + 0.5) / 9007199254740992.0;
}

static double gauss(void)
{
	double u = urand(), v = urand();
	return sqrt(-2 * log(u)) * cos(2 * M_PI * v);
}

/* the demodulator and one AX.25 receiver for each slicer, fed as radio/fskrx.c feeds them from the wire */
static Afsk_t   s_d;
static Ax25Rx_t s_rx[AFSK_SLICERS];
static int32_t  s_pair;
static unsigned s_half, s_frames;
static const uint8_t *s_want;
static unsigned s_want_len;
static bool     s_got;                   /* this copy decoded (by any slicer) */
static unsigned s_changes;               /* line level changes, any slicer */

static void demod_reset(void)
{
	AFSK_Init(&s_d);
	for (unsigned k = 0; k < AFSK_SLICERS; k++)
		AX25_RxInit(&s_rx[k]);
	s_pair = 0;
	s_half = 0;
}

/* one sample of the radio chip's audio (wire units: one ADC step is 16) at 24 kHz */
static void wire24(double x)
{
	int r = (int)lround(470 + x / 16);   /* the wire rests at about 470 of 1023 */
	uint8_t was = s_d.level;
	unsigned m;

	if (r < 0)
		r = 0;
	if (r > 1023)
		r = 1023;
	s_pair += (r - 512) * 16;
	if (++s_half < 2u)
		return;
	m = AFSK_Sample(&s_d, (int16_t)s_pair);
	s_pair = 0;
	s_half = 0;
	if (s_d.level != was)
		s_changes++;
	for (unsigned k = 0; k < AFSK_SLICERS; k++)
		if (m >> k & 1u) {
			unsigned n = AX25_RxBit(&s_rx[k], (s_d.level >> k & 1u) != 0);
			if (n) {
				s_frames++;
				if (s_want && n == s_want_len - 2u && !memcmp(s_rx[k].buf, s_want, n))
					s_got = true;
			}
		}
}

static void noise24(unsigned n, double sigma)
{
	while (n--)
		wire24(gauss() * sigma);
}

/* the frame as audio, copies times, through the demodulator; returns how many copies were decoded back unchanged.
 * amp: the 1200 Hz tone's peak in wire units; twist: the 2200 Hz tone's level against it in dB; rate: the bit rate's
 * error (0.01 = 1 % fast); snr: tone power against noise power in the 12 kHz the wire takes, in dB. */
static int afsk_round(const uint8_t *frame, unsigned len, double amp, double twist_db, double rate, double snr_db,
                      int copies)
{
	Ax25Tx_t t;
	double ph = urand() * 2 * M_PI, a_space = amp * pow(10, twist_db / 20), spb = 24000.0 / (1200.0 * (1 + rate));
	double sigma = amp / sqrt(2) / pow(10, snr_db / 20);
	int good = 0;

	demod_reset();
	s_want = frame;
	s_want_len = len;
	noise24(4800, sigma);
	for (int c = 0; c < copies; c++) {
		double t_bit = urand();
		int lv;

		s_got = false;
		AX25_TxStart(&t, frame, len, 12 + c * 3, 3);
		while ((lv = AX25_TxNext(&t)) >= 0) {
			double f = lv ? 1200.0 : 2200.0, a = lv ? amp : a_space;
			t_bit += spb;
			while (t_bit >= 1.0) {
				wire24(a * sin(ph) + gauss() * sigma);
				ph += 2 * M_PI * f / 24000.0;
				t_bit -= 1.0;
			}
		}
		noise24(2400, sigma);
		good += s_got;
	}
	s_want = 0;
	return good;
}

int main(void)
{
	uint8_t f[AX25_MAX_FRAME], packed[APRS_PACK_LEN];
	char text[400];
	unsigned n;
	AprsConf_t c, u;
	AprsHeard_t h;

	/* CRC-16/X-25 check value */
	CHECK(AX25_Fcs((const uint8_t *)"123456789", 9) == 0x906E, "fcs %04X", AX25_Fcs((const uint8_t *)"123456789", 9));

	/* our beacon */
	memset(&c, 0, sizeof c);
	strcpy(c.call, "KJ7ABC");
	c.ssid = 7;
	c.lat = 41 * 6000 + 42 * 100 + 80;           /* 41 42.80 N (W1AW, Newington CT) */
	c.lon = -(72 * 6000 + 43 * 100 + 60);        /* 72 43.60 W */
	c.icon = 1;
	c.every = 2;
	n = APRS_BuildBeacon(&c, f, sizeof f);
	CHECK(n > 0, "beacon not built");
	AX25_ToText(f, n - 2, text, sizeof text);
	printf("beacon: %s\n", text);
	CHECK(!strcmp(text, "KJ7ABC-7>APZUV5,WIDE1-1,WIDE2-1:=4142.80N/07243.60W>Open-UV5R-Mini"), "beacon text");
	CHECK(AX25_Fcs(f, n - 2) == (uint16_t)(f[n - 2] | f[n - 1] << 8), "beacon fcs");

	/* settings: packed and back (kept to 1/10 minute) */
	APRS_Pack(&c, packed);
	memset(&u, 0x55, sizeof u);
	APRS_Unpack(packed, &u);
	CHECK(!strcmp(u.call, "KJ7ABC") && u.ssid == 7 && u.lat == c.lat && u.lon == c.lon && u.icon == 1 && u.every == 2,
	      "unpack %s %u %d %d %u %u", u.call, u.ssid, (int)u.lat, (int)u.lon, u.icon, u.every);
	c.lat = -(33 * 6000 + 51 * 100 + 37);        /* 33 51.37 S: to 1/10 minute -> 33 51.40 */
	c.lon = 151 * 6000 + 12 * 100 + 94;
	APRS_Pack(&c, packed);
	APRS_Unpack(packed, &u);
	CHECK(u.lat == -(33 * 6000 + 5140) && u.lon == 151 * 6000 + 1290, "unpack south/east %d %d", (int)u.lat, (int)u.lon);
	memset(packed, 0, sizeof packed);
	APRS_Unpack(packed, &u);
	CHECK(!u.call[0] && u.lat == 0 && u.lon == 0, "unpack blank");
	CHECK(!APRS_BuildBeacon(&u, f, sizeof f), "beacon without a call sign");

	/* call signs */
	{
		char cs[7];
		uint8_t s;
		CHECK(AX25_ParseCall("n0call-15", cs, &s) && !strcmp(cs, "N0CALL") && s == 15, "parse call");
		CHECK(!AX25_ParseCall("N0CALL-16", cs, &s), "ssid 16");
		CHECK(!AX25_ParseCall("TOOLONG1", cs, &s), "7 letters");
		CHECK(!AX25_ParseCall("", cs, &s), "empty");
	}

	/* a frame with a digipeater that has repeated it */
	n = AX25_BuildUi(f, sizeof f, "APRS", "W1AW", "N7XYZ-3,WIDE2-1", (const uint8_t *)">hello", 6);
	f[2 * 7 + 6] |= 0x80;                         /* H bit of N7XYZ-3 (the third address) */
	AX25_ToText(f, n - 2, text, sizeof text);
	CHECK(!strcmp(text, "W1AW>APRS,N7XYZ-3*,WIDE2-1:>hello"), "digi text %s", text);

	/* heard: plain position */
	CHECK(APRS_Describe("N0CALL>APRS,WIDE2-1:!4903.50N/07201.75W-Test 001234", "KJ7ABC-7", &h), "describe");
	CHECK(!strcmp(h.from, "N0CALL") && !strcmp(h.kind, "POS") && h.has_pos && h.lat == 49 * 6000 + 350 &&
	      h.lon == -(72 * 6000 + 175) && h.sym == '-' && !strcmp(h.text, "Test 001234"),
	      "plain %s %s %d %d [%s]", h.from, h.kind, (int)h.lat, (int)h.lon, h.text);
	/* with a time stamp */
	CHECK(APRS_Describe("N0CALL>APRS:@092345z4903.50N/07201.75W>088/036", "", &h) && h.has_pos &&
	      h.lat == 49 * 6000 + 350 && h.sym == '>', "timed");
	/* compressed (APRS 1.01 chapter 9 example: 49 30' N 72 45' W) */
	CHECK(APRS_Describe("N0CALL>APRS:!/5L!!<*e7>7P[", "", &h) && h.has_pos, "compressed");
	CHECK(abs(h.lat - 49 * 6000 - 3000) <= 1 && abs(h.lon + 72 * 6000 + 4500) <= 1 && h.sym == '>',
	      "compressed %d %d %c", (int)h.lat, (int)h.lon, h.sym);
	/* Mic-E: S32UVT = 33 25.64 N, longitude +100, west; ( _ f = 12+100 degrees 07.74 */
	CHECK(APRS_Describe("N0CALL>S32UVT,WIDE1-1:`(_fn\"Oj/]comment", "", &h) && !strcmp(h.kind, "MIC-E"), "mic-e");
	CHECK(h.has_pos && h.lat == 33 * 6000 + 2564 && h.lon == -(112 * 6000 + 774) && h.sym == 'j' && h.sym_table == '/',
	      "mic-e %d %d %c%c", (int)h.lat, (int)h.lon, h.sym_table, h.sym);
	/* messages */
	CHECK(APRS_Describe("W1AW>APRS::KJ7ABC-7 :hi there{01", "KJ7ABC-7", &h) && !strcmp(h.kind, "MSG ME") &&
	      !strcmp(h.text, "hi there") && !strcmp(h.seq, "01"), "msg me %s [%s]", h.kind, h.text);
	CHECK(APRS_Describe("W1AW>APRS::BLN1     :bulletin", "KJ7ABC-7", &h) && !strcmp(h.kind, "MSG"), "msg other");
	CHECK(APRS_Describe("W1AW>APRS:>on the air", "", &h) && !strcmp(h.kind, "STATUS") && !strcmp(h.text, "on the air"),
	      "status");
	CHECK(APRS_Describe("W1AW>APRS::KJ7ABC-7 :ack07", "KJ7ABC-7", &h) && !strcmp(h.kind, "ACK") && !strcmp(h.seq, "07"), "ack");
	CHECK(APRS_Describe("W1AW>APRS::KJ7ABC-7 :acknowledged, thanks", "KJ7ABC-7", &h) && !strcmp(h.kind, "MSG ME"), "a text that starts with ack");
	CHECK(APRS_Describe("W1AW>APRS::KJ7ABC-7 :hi{AB}07", "KJ7ABC-7", &h) && !strcmp(h.seq, "AB"), "reply-ack");
	CHECK(APRS_Describe("W1AW>APRS::OTHER    :hi{01", "KJ7ABC-7", &h) && !strcmp(h.kind, "MSG"), "to someone else");
	CHECK(APRS_Describe("W1AW>APRS::KJ7ABC-7 :no number", "KJ7ABC-7", &h) && !h.seq[0] && !strcmp(h.text, "no number"), "no number");
	{
		AprsConf_t m = { .call = "KJ7ABC", .ssid = 7 };
		n = APRS_BuildMessage(&m, "W1AW-9", "Hello there", "03", f, sizeof f);
		CHECK(n && AX25_ToText(f, n - 2, text, sizeof text) && !strcmp(text, "KJ7ABC-7>APZUV5,WIDE1-1,WIDE2-1::W1AW-9   :Hello there{03"), "message %s", text);
		CHECK(APRS_Describe(text, "W1AW-9", &h) && !strcmp(h.kind, "MSG ME") && !strcmp(h.from, "KJ7ABC-7") && !strcmp(h.text, "Hello there") &&
		      !strcmp(h.seq, "03"), "and read again");
		CHECK(!APRS_BuildMessage(&m, "NOT A CALL", "x", "", f, sizeof f) && !APRS_BuildMessage(&m, "W1AW", "", "", f, sizeof f), "not to nobody, not nothing");
	}
	CHECK(APRS_Describe("W1AW>APRS::KJ7ABC-7 :1234567890123456789012345678901234567890123456789012345678901234567{12", "KJ7ABC-7", &h) &&
	      strlen(h.text) == 67 && !strcmp(h.seq, "12"), "the longest text, with its number");
	CHECK(!APRS_Describe("garbage", "", &h), "garbage");

	/* distance: W1AW (41 42.80 N, 72 43.60 W) to New York (40 42.77 N, 74 0.36 W): about 154 km, bearing ~224 */
	{
		uint16_t b;
		uint32_t d = APRS_Distance(41 * 6000 + 4280, -(72 * 6000 + 4360), 40 * 6000 + 4277, -(74 * 6000 + 36),
		                           false, &b);
		printf("distance %u.%u km bearing %u\n", (unsigned)(d / 10), (unsigned)(d % 10), b);
		CHECK(d > 1500 && d < 1590 && b >= 219 && b <= 229, "distance %u bearing %u", (unsigned)d, b);
		d = APRS_Distance(0, 0, 6000, 0, true, &b);      /* one degree north: 69 miles */
		CHECK(d >= 685 && d <= 695 && b == 0, "1 degree %u %u", (unsigned)d, b);
		d = APRS_Distance(0, 0, -6000, -6000, false, &b);
		CHECK(b >= 223 && b <= 227, "south-west bearing %u", b);
	}

	/* over the air: AFSK from the wire through the demodulator */
	c.lat = 41 * 6000 + 4280;
	c.lon = -(72 * 6000 + 4360);
	n = APRS_BuildBeacon(&c, f, sizeof f);
	{
		static const struct { double amp, twist, rate, snr; int copies, min; const char *what; } T[] = {
			{ 2000,  0,     0,     20, 5,  5,  "clean" },
			{ 2000,  9,     0,     15, 5,  5,  "2200 Hz 9 dB louder" },   /* pre-emphasis heard flat */
			{ 2000, -9,     0,     15, 5,  5,  "2200 Hz 9 dB weaker" },   /* flat audio de-emphasised */
			{ 2000, -12,    0,     20, 5,  5,  "2200 Hz 12 dB weaker" },
			{ 2000,  0,     0.01,  10, 5,  5,  "bit rate 1 % fast" },
			{ 2000,  0,    -0.01,  10, 5,  5,  "bit rate 1 % slow" },
			{ 2000,  0,     0.02,  15, 5,  3,  "bit rate 2 % fast" },     /* a frame lost now and then */
			{ 2000,  0,    -0.02,  15, 5,  3,  "bit rate 2 % slow" },
			{ 2000,  0,     0,     10, 10, 9,  "10 dB" },
			{ 2000, -6,     0,     8,  10, 8,  "8 dB, 2200 Hz 6 dB weaker" },
			{ 200,   0,     0,     20, 5,  5,  "a small signal: 12 ADC steps" },
			{ 12000, 0,     0,     20, 5,  5,  "clipped at the ADC's ends" },
		};
		for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) {
			int g = afsk_round(f, n, T[i].amp, T[i].twist, T[i].rate, T[i].snr, T[i].copies);
			printf("afsk %s: %d/%d\n", T[i].what, g, T[i].copies);
			CHECK(g >= T[i].min, "afsk %s: %d of %d", T[i].what, g, T[i].copies);
		}
	}
	{
		/* a minute of the open squelch's noise, then of a muted receiver (the ADC's own noise, about 1.5 steps):
		 * no frame; muted, the silence gate keeps the levels still */
		demod_reset();
		s_frames = 0;
		noise24(24000u * 60u, 3200);
		printf("afsk noise, 60 s: %u frames\n", s_frames);
		CHECK(s_frames == 0, "afsk frames from noise: %u", s_frames);
		demod_reset();
		s_changes = 0;
		noise24(24000u * 60u, 24);
		printf("afsk muted, 60 s: %u frames, %u level changes\n", s_frames, s_changes);
		CHECK(s_frames == 0 && s_changes < 60u, "afsk muted: %u frames, %u changes", s_frames, s_changes);
	}

	printf(fails ? "FAIL (%d)\n" : "PASS\n", fails);
	return fails ? 1 : 0;
}
