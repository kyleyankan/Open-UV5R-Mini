/* Open-UV5R-Mini: APRS receive through the BK4819's own FSK modem (experimental, Sean asked 2026-11-27), or through the
 * receive-audio wire (FSKRX_MODE_WIRE, below).
 *
 * Without the wire the receive audio doesn't reach the MCU, so the chip has to find the bits. Its modem is made
 * for its own packets (preamble, sync word, fixed length), not for AX.25, so it is used this way:
 *   - FFSK 1200/2400 receive, with the chip's FSK sync word set to the AX.25 flags as they sound after NRZI:
 *     0xFEFEFEFE (seven bits of one tone and one of the other);
 *   - a packet of FSKRX_LEN bytes after it is read from the FIFO and fed, as line levels, to the AX.25 receiver.
 *     Which byte of a FIFO word comes first, and which bit, isn't known, so four receivers each take one order.
 * The receiver profile was verified on the NRF V0.27 radio (BK4819 0x4819, 2026-12-15) against a 1200-baud Bell 202
 * APRS beacon. FSKRX_MODE_APRS is the only chip profile. The counts on the APRS screen say how far it gets.
 *
 * On NRFB it syncs only at the very start of a signal and loses or repeats FIFO words (docs/RE-NOTES.md, 2026-12-17),
 * so few frames come through. FSKRX_MODE_WIRE takes a radio with the wire (docs/RX-WIRE.md) instead: the audio is
 * read 24 000 times a second (driver/wire.h) and demodulated in software (radio/afsk.h), with three slicers, each with
 * its own AX.25 receiver; a frame that more than one of them decodes is handed out once. Decoding follows the
 * radio's own audio, so it hears what the squelch lets through (squelch 0: everything). Nothing of the chip's modem
 * runs then. If someone else has the wire (an app's analog pin, AUDIO LINK), the chip's modem runs instead.
 */
#ifndef RADIO_FSKRX_H
#define RADIO_FSKRX_H

#include <stdbool.h>
#include <stdint.h>

#define FSKRX_LEN 250u                   /* bytes after the sync word: about 1.7 s */
#define FSKRX_MODE_APRS 1u               /* the chip's modem: FFSK 1200/2400 receiver profile */
#define FSKRX_MODE_WIRE 2u               /* the receive-audio wire and the software demodulator (2026-12-17) */

typedef struct {
	uint16_t syncs;                      /* sync words found (the chip's modem) */
	uint16_t done;                       /* packets read to the end (the chip's modem) */
	uint16_t words;                      /* FIFO words read; on the wire, 16 bits of a slicer */
	uint16_t frames;                     /* good AX.25 frames (on the wire, each once) */
	uint16_t bad;                        /* frames with a bad FCS */
	uint8_t  mode;                       /* what runs: FSKRX_MODE_APRS or FSKRX_MODE_WIRE */
	uint8_t  order;                      /* which of the four orders (on the wire, of the three slicers) decoded the last
	                                      * frame, 0xFF none yet */
	uint16_t last[4];                    /* the first FIFO words of the last packet */
} FskRxStat_t;

void FSKRX_Start(uint8_t mode);          /* FSKRX_MODE_WIRE: the wire if it is free; any other value: the chip's modem */
void FSKRX_Stop(void);
/* Every main-loop tick. Returns the length of an AX.25 frame just received (FCS left off) and sets *frame. */
unsigned FSKRX_Poll(const uint8_t **frame);
const FskRxStat_t *FSKRX_Stat(void);
/* the last FSKRX_RAW FIFO words, oldest first; returns how many */
#define FSKRX_RAW 32u
unsigned FSKRX_Raw(uint16_t *out);
/* a fixed sync word instead of the AX.25 flags (0, 0 = the flags again); takes effect at once */
void FSKRX_SetSync(uint16_t hi, uint16_t lo);
bool FSKRX_Inverted(void);               /* retained for app ABI; the inverted sync word is not used */
/* The byte/bit order (0-3, as FskRxStat_t.order) of the last good frame since power-on, 0xFF none: what FSKRX_Start
 * does not clear. radio/fsktx.c sends in it (FSKTX_ORDER_AUTO): the chip's FIFO is likely the same both ways. */
uint8_t FSKRX_LearnedOrder(void);

#if DEBUGGING
/* Debug builds only (the monitor's !fsk, app/monitor.c), to tune the receiver on the air. A field of the receive
 * profile by the register it goes to: 58 59 70 71 72 5C 43 48 2B 54 55 75 (for 2B, the bits ORed in while receiving;
 * for 59, bits 11-0). Setting one re-arms the receiver at once; false: no such field. FSKRX_SetRearm: re-arm this many
 * ms after the last arming while no packet is being read, 0 = never (the default). These builds also send
 * "#fsk car 1 RSSI" / "#fsk car 0 MS" when a signal comes and goes, and "#fsk sync MS RSSI" (MS since it came). */
bool     FSKRX_GetReg(uint8_t reg, uint16_t *v);
bool     FSKRX_SetReg(uint8_t reg, uint16_t v);
void     FSKRX_SetRearm(uint16_t ms);
uint16_t FSKRX_Rearm(void);
/* Tests of the sync search and of the FIFO (2026-12-17), all off by default:
 *   FSKRX_OPT_ONSET    re-arm when a signal comes (RADIO_Carrier rises) and no packet is being read
 *   FSKRX_OPT_RESET    every test re-arm (the timer, ONSET) turns the modem off first (REG_58 bit 0), not just RX
 *   FSKRX_OPT_CARRIER  the re-arm timer runs only while a signal is there
 * FSKRX_SetGap: a pause of this many us between the FIFO reads of a batch, 0 none. FSKRX_Reps: FIFO words read twice
 * in a row (flag fill aside) since power-on; a word repeated this way stands in for a word lost (2026-12-17 log). The
 * packet's end event says "done G R" / "tail G R": G the longest ms between two FIFO batches, R its repeated words.
 *   FSKRX_OPT_WIRE     every FSKRX_Start takes the wire, whatever the app asks (the monitor's !fsk wire 1); setting
 *                      or clearing it starts the wire or the chip's modem at once if the receiver runs
 * On the wire, FSKRX_Lost: bits dropped since it started (its rings full: the main loop stalled), and the event
 * "#fsk lost N" when that grows; FSKRX_WireMs: ms since it started, 0 off the wire (against WIRE_Count, the samples
 * taken: 24 a ms if the interrupt keeps up). A frame is "#fsk frame K N" there too, K the slicer. */
#define FSKRX_OPT_ONSET   1u
#define FSKRX_OPT_RESET   2u
#define FSKRX_OPT_CARRIER 4u
#define FSKRX_OPT_WIRE    8u
void     FSKRX_SetOpt(uint8_t opt);
uint8_t  FSKRX_Opt(void);
void     FSKRX_SetGap(uint16_t us);
uint16_t FSKRX_Gap(void);
uint16_t FSKRX_Reps(void);
uint16_t FSKRX_Lost(void);
uint32_t FSKRX_WireMs(void);
#endif

#endif
