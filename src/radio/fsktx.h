/* Open-UV5R-Mini: AX.25 frames out through the BK4819's own FSK modem (APRS transmit, experimental).
 *
 * RADIO_SendAfsk (radio.c) sends Bell 202 by switching the tone generator between 1200 and 2200 Hz at every bit. This
 * is the other way: the chip's FFSK transmitter clocks the bits out of its 128-word FIFO by itself. Its catch: the
 * modem offers only FFSK 1200/1800 and 1200/2400 (Beken's register list REG-BK4819-E02 V1.1, REG_58 bits 15-13), not
 * Bell 202's 1200/2200. On the UV-K5 (the same chip) the TA1JS APRS firmware measured 1200/1800 Hz on the air in the
 * 1200/1800 mode, and no space tone at all in the 1200/2400 mode; Dire Wolf decoded those packets on its outermost
 * slicer only and a Kenwood TH-D75 decoded none (docs/RE-NOTES.md). So this sits beside the tone generator as a
 * choice for an app, not in its place, and nothing here has been tried on a radio.
 *
 * The chip sends a preamble, its sync word, then a set number of data bytes, as raw bits: no NRZI, no bit stuffing
 * and no flags of its own. So the frame becomes line levels here (radio/ax25.c AX25_TxNext: flags, stuffing, NRZI),
 * eight levels to a byte and two bytes to a FIFO word, and the 32-bit sync word is four more flags as line levels.
 * NRZI does not care which tone is which, only where the tone changes; the order of the bits does matter. Which byte of
 * a FIFO word and which bit of a byte go out first is the "order" (0-3, numbered as the receivers in radio/fskrx.c:
 * bit 1 = low byte first, bit 0 = low bit first). Beken's list points at 0: sync byte 0 (the high byte of REG_5A) goes
 * first, and the preamble is chosen by its most significant bit. FSKRX_LearnedOrder() is the order this radio's own
 * receiver has decoded frames in, when it has: FSKTX_ORDER_AUTO takes that, else 0. */
#ifndef RADIO_FSKTX_H
#define RADIO_FSKTX_H

#include <stdbool.h>
#include <stdint.h>
#include "radio/ax25.h"

#define FSKTX_ORDER_DEFAULT 0u           /* high byte of a word first, high bit of a byte first */
#define FSKTX_ORDER_AUTO    0xFFu        /* the receiver's learned order (FSKRX_LearnedOrder), else the default */
#define FSKTX_FIFO_WORDS    128u         /* the chip's TX FIFO */
#define FSKTX_MAX_BYTES     2048u        /* REG_5D holds 11 bits of length */
#define FSKTX_PRE_BYTES     7u           /* the chip's preamble (REG_59 bits 7-4 = 6), sent before the sync word */
#define FSKTX_SYNC_BYTES    4u           /* the 32-bit sync word: four flags */
#define FSKTX_POST_FLAGS    4u           /* flags after the frame, before the carrier drops */

/* ------------------------------------------------------------------ the packet: line levels into FIFO words (no radio) */
typedef struct {
	Ax25Tx_t ax;
	uint16_t bytes;                      /* data bytes after the sync word (REG_5D) */
	uint16_t words;                      /* FIFO words that hold them: (bytes + 1) / 2 */
	uint16_t given;                      /* words handed out so far */
	uint8_t  order;                      /* 0-3 */
	uint8_t  sync;                       /* one flag as line levels, packed in this order: each sync byte */
} FskTx_t;

/* Gets the frame (with its FCS, as AX25_BuildUi makes it) ready: pre flags, the frame, post flags. False if it is
 * empty, the order is not 0-3, or the packet is longer than FSKTX_MAX_BYTES. The frame must stay put until sent. */
bool     FSKTX_Encode(FskTx_t *t, const uint8_t *frame, unsigned len, unsigned pre, unsigned post, uint8_t order);
/* What REG_5A and REG_5B both get: two flags as line levels, in the packet's order */
uint16_t FSKTX_SyncWord(const FskTx_t *t);
/* The next FIFO word; false once all of them are given */
bool     FSKTX_NextWord(FskTx_t *t, uint16_t *w);
/* The order FSKTX_ORDER_AUTO stands for now */
uint8_t  FSKTX_ResolveOrder(uint8_t order);

/* ------------------------------------------------------------------ sending (the transmitter keyed, the mic out) */
enum {
	FSKTX_NONE,                          /* nothing sent since power-on */
	FSKTX_OK,                            /* every word handed over, and the chip said "TX done" */
	FSKTX_NO_DONE,                       /* every word handed over, but no "TX done" by the packet's time + 250 ms */
	FSKTX_SHORT,                         /* "TX done" or the time limit came before every word was handed over */
	FSKTX_REFUSED,                       /* not sent: not transmitting, empty or too long */
};

typedef struct {
	uint16_t bytes;                      /* data bytes of the last packet */
	uint16_t refills;                    /* FIFO top-ups while sending (the first 128 words go in before the start) */
	uint16_t ms;                         /* from the start to "TX done" (or to the time limit) */
	uint8_t  order;                      /* the order it went in */
	uint8_t  result;                     /* FSKTX_OK ... FSKTX_REFUSED */
} FskTxStat_t;

/* Sends a frame through the chip's modem; blocks for the whole packet (about 1 s for a position report). Use
 * RADIO_SendFfsk, which keys the audio path around it. True if every word was handed to the chip. */
bool               FSKTX_Send(const uint8_t *frame, unsigned len, unsigned pre_flags, uint8_t order);
const FskTxStat_t *FSKTX_Stat(void);
void               FSKTX_Refused(void);  /* RADIO_SendFfsk refused before FSKTX_Send: the stat says so */

/* ------------------------------------------------------------------ for apps */
#define FSKTX_FEATURE_REV 1u
/* The table an app reads through SYS_Feature (module/feature.h, SYS_FEATURE_FSKTX): APRS through the chip's FFSK
 * modem, 1200/1800 Hz, beside RADIO_SendAfsk's Bell 202. send: while transmitting (RADIO_StartTx), blocks for the
 * packet; order 0-3 or FSKTX_ORDER_AUTO (0xFF). stat: how the last send went (FskTxStat_t, radio/fsktx.h). */
typedef struct {
	uint16_t size;
	uint16_t rev;                        /* FSKTX_FEATURE_REV */
	bool (*send)(const uint8_t *frame, unsigned len, unsigned pre_flags, uint8_t order);   /* RADIO_SendFfsk */
	const FskTxStat_t *(*stat)(void);    /* FSKTX_Stat */
} FskTxFeature_t;

#endif
