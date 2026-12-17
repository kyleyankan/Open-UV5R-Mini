/* Open-UV5R-Mini: a software Bell 202 AFSK demodulator (1200 bits/s, 1200 / 2200 Hz), for APRS.
 *
 * It reads the receive-audio wire (docs/RX-WIRE.md, driver/wire.h): radio/fskrx.c sums the wire's 24 000 samples a
 * second in pairs and gives them here, in the wire's interrupt (FSKRX_MODE_WIRE). On a radio without the wire, APRS is
 * received through the BK4819's own FSK modem instead (radio/fskrx.h). tests/aprs_host.py and tests/fskrx_host.py test
 * it on the PC.
 *
 * How: two quadrature correlators over one bit's samples (10 at 12 kHz), one at 1200 Hz and one at 2200 Hz. The
 * window holds the input samples only; the product that leaves it is made again from the same sample and phase, so the
 * sums never drift. Their magnitudes go to AFSK_SLICERS slicers, each comparing mark against space at its own gain, so
 * one of them still reads the levels right when the receive path makes one tone louder (pre-emphasis without
 * de-emphasis, or the other way round). Each slicer has its own bit clock, a PLL pulled a quarter of the way to each
 * level change, which samples its level in the middle of each bit. A level change with almost no audio (the receiver
 * muted) is not taken, so silence gives a steady line and no frames. Integer only, no RAM but the struct. */
#ifndef RADIO_AFSK_H
#define RADIO_AFSK_H

#include <stdint.h>

#define AFSK_RATE    12000u              /* samples a second */
#define AFSK_N       10u                 /* samples a bit */
#define AFSK_SLICERS 3u                  /* space gains 0.7, 1.4 and 2.8 (afsk.c) */

typedef struct {
	int32_t  dc;                         /* the input's average, << 7 */
	int32_t  sum[4];                     /* mark I, Q, space I, Q over the window */
	uint32_t ph[2];                      /* the two reference oscillators (mark, space) */
	int32_t  pll[AFSK_SLICERS];          /* each slicer's bit clock: it turns negative at the middle of a bit */
	int16_t  win[AFSK_N];                /* the last bit's samples, DC removed */
	uint8_t  pos;                        /* the oldest of them */
	uint8_t  level;                      /* each slicer's line level, bit k (1 = mark, 1200 Hz) */
} Afsk_t;

void     AFSK_Init(Afsk_t *d);
/* One sample at AFSK_RATE (full scale +-32767). Returns a mask of the slicers whose bit clock is in the middle of a
 * bit now (bit k: slicer k); their line levels are the same bits of d->level. */
unsigned AFSK_Sample(Afsk_t *d, int16_t x);

#endif
