/* Open-UV5R-Mini: software AFSK demodulator. See radio/afsk.h. */
#include "radio/afsk.h"

/* one turn of a sine, Q15 */
static const int16_t SIN[256] = {
	     0,    804,   1608,   2410,   3212,   4011,   4808,   5602,
	  6393,   7179,   7962,   8739,   9512,  10278,  11039,  11793,
	 12539,  13279,  14010,  14732,  15446,  16151,  16846,  17530,
	 18204,  18868,  19519,  20159,  20787,  21403,  22005,  22594,
	 23170,  23731,  24279,  24811,  25329,  25832,  26319,  26790,
	 27245,  27683,  28105,  28510,  28898,  29268,  29621,  29956,
	 30273,  30571,  30852,  31113,  31356,  31580,  31785,  31971,
	 32137,  32285,  32412,  32521,  32609,  32678,  32728,  32757,
	 32767,  32757,  32728,  32678,  32609,  32521,  32412,  32285,
	 32137,  31971,  31785,  31580,  31356,  31113,  30852,  30571,
	 30273,  29956,  29621,  29268,  28898,  28510,  28105,  27683,
	 27245,  26790,  26319,  25832,  25329,  24811,  24279,  23731,
	 23170,  22594,  22005,  21403,  20787,  20159,  19519,  18868,
	 18204,  17530,  16846,  16151,  15446,  14732,  14010,  13279,
	 12539,  11793,  11039,  10278,   9512,   8739,   7962,   7179,
	  6393,   5602,   4808,   4011,   3212,   2410,   1608,    804,
	     0,   -804,  -1608,  -2410,  -3212,  -4011,  -4808,  -5602,
	 -6393,  -7179,  -7962,  -8739,  -9512, -10278, -11039, -11793,
	-12539, -13279, -14010, -14732, -15446, -16151, -16846, -17530,
	-18204, -18868, -19519, -20159, -20787, -21403, -22005, -22594,
	-23170, -23731, -24279, -24811, -25329, -25832, -26319, -26790,
	-27245, -27683, -28105, -28510, -28898, -29268, -29621, -29956,
	-30273, -30571, -30852, -31113, -31356, -31580, -31785, -31971,
	-32137, -32285, -32412, -32521, -32609, -32678, -32728, -32757,
	-32767, -32757, -32728, -32678, -32609, -32521, -32412, -32285,
	-32137, -31971, -31785, -31580, -31356, -31113, -30852, -30571,
	-30273, -29956, -29621, -29268, -28898, -28510, -28105, -27683,
	-27245, -26790, -26319, -25832, -25329, -24811, -24279, -23731,
	-23170, -22594, -22005, -21403, -20787, -20159, -19519, -18868,
	-18204, -17530, -16846, -16151, -15446, -14732, -14010, -13279,
	-12539, -11793, -11039, -10278,  -9512,  -8739,  -7962,  -7179,
	 -6393,  -5602,  -4808,  -4011,  -3212,  -2410,  -1608,   -804,
};

/* the space tone's gain in each slicer, Q8 */
static const int16_t GAIN[AFSK_SLICERS] = { 180, 360, 720 };

#define INC_MARK  ((uint32_t)(((uint64_t)1200u << 32) / AFSK_RATE))
#define INC_SPACE ((uint32_t)(((uint64_t)2200u << 32) / AFSK_RATE))
#define PLL_STEP  ((uint32_t)(((uint64_t)1u << 32) / AFSK_N))   /* one turn a bit */
#define QUIET     600                    /* mark + space magnitudes below this: no audio (a tone of about 4 of the
                                          * wire's ADC steps; its noise with the squelch open is about 50 times that) */

void AFSK_Init(Afsk_t *d)
{
	d->dc = 0;
	for (unsigned k = 0; k < 4u; k++)
		d->sum[k] = 0;
	d->ph[0] = d->ph[1] = 0;
	for (unsigned k = 0; k < AFSK_SLICERS; k++)
		d->pll[k] = 0;
	for (unsigned i = 0; i < AFSK_N; i++)
		d->win[i] = 0;
	d->pos = 0;
	d->level = 0;
}

/* |I + jQ|, within 7 % (the larger part plus 3/8 of the smaller) */
static int32_t mag(int32_t i, int32_t q)
{
	if (i < 0)
		i = -i;
	if (q < 0)
		q = -q;
	return i > q ? i + (q * 3 >> 3) : q + (i * 3 >> 3);
}

unsigned AFSK_Sample(Afsk_t *d, int16_t x)
{
	int32_t v, old, m, s;
	unsigned got = 0;

	d->dc += ((int32_t)x * 128 - d->dc) >> 6;   /* about 30 Hz */
	v = (int32_t)x - (d->dc >> 7);
	if (v > 32767)
		v = 32767;
	if (v < -32767)
		v = -32767;
	old = d->win[d->pos];
	d->win[d->pos] = (int16_t)v;
	if (++d->pos >= AFSK_N)
		d->pos = 0;
	for (unsigned t = 0; t < 2u; t++) {
		uint32_t inc = t ? INC_SPACE : INC_MARK, p = d->ph[t], q = p - inc * AFSK_N;   /* q: the leaving sample's */
		uint8_t a = (uint8_t)(p >> 24), b = (uint8_t)(q >> 24);

		d->sum[t * 2u] += (v * SIN[(uint8_t)(a + 64u)] >> 15) - (old * SIN[(uint8_t)(b + 64u)] >> 15);
		d->sum[t * 2u + 1u] += (v * SIN[a] >> 15) - (old * SIN[b] >> 15);
		d->ph[t] = p + inc;
	}
	m = mag(d->sum[0], d->sum[1]);
	s = mag(d->sum[2], d->sum[3]);
	for (unsigned k = 0; k < AFSK_SLICERS; k++) {
		int32_t was = d->pll[k];
		uint8_t bit = (uint8_t)(1u << k);

		if (m + s >= QUIET) {
			uint8_t lv = m * 256 > s * GAIN[k] ? bit : 0;

			if (lv != (d->level & bit)) {   /* a change belongs half way between two middles of a bit */
				d->level ^= bit;
				was -= was >> 2;
			}
		}
		d->pll[k] = (int32_t)((uint32_t)was + PLL_STEP);
		if (was >= 0 && d->pll[k] < 0)
			got |= bit;
	}
	return got;
}
