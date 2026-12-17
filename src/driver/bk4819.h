/* Open-UV5R-Mini: BK4819 RF transceiver driver. */
#ifndef DRIVER_BK4819_H
#define DRIVER_BK4819_H

#include <stdbool.h>
#include <stdint.h>
#include "driver/bk4819-regs.h"

/* REG_00 reads the chip ID: the 0x4829 version (FD6818B) wants REG_73 = 0x4682 for FSK (BK4819_Init). */
#define BK4819_CHIP_4829 0x4829u

/* Modes of REG_30 as switched by the stock firmware (sub_01E3FC64). */
typedef enum {
	BK4819_MODE_OFF = 0,
	BK4819_MODE_RX  = 1, /* REG_30 = 0xBFF1 */
	BK4819_MODE_TX  = 2, /* REG_30 = 0xC1FE */
	BK4819_MODE_3   = 3, /* REG_30 = 0x0302, purpose unknown */
	BK4819_MODE_TONE = 4, /* REG_30 = 0xC3FA, assumed tone/DTMF TX */
} BK4819_Mode_t;

typedef enum {
	BK4819_CSS_NONE = 0,
	BK4819_CSS_CTCSS,
	BK4819_CSS_CDCSS,
} BK4819_CssScanResult_t;

typedef enum {
	BK4819_AF_MUTE = 0,
	BK4819_AF_FM   = 1,
	BK4819_AF_BEEP = 3,
	BK4819_AF_BB2  = 5,  /* the second baseband, which with the IF at 0 is what single sideband sounds like */
	BK4819_AF_AM   = 7,  /* AM: stock ORs its AM base 0x6640 with FM's 0x100 (sub_01E40AA0). 6 is the CTCSS
	                      * low-frequency line: muffled, popping airband (issue #60) */
} BK4819_AF_t;

typedef enum { BK4819_TONE_OFF = 0, BK4819_TONE_CTCSS, BK4819_TONE_DCS_N, BK4819_TONE_DCS_I } BK4819_Tone_t;

/* REG_02 / REG_3F interrupt bits */
#define BK4819_INT_SQUELCH_LOST  (1u << 2)
#define BK4819_INT_SQUELCH_FOUND (1u << 3)
#define BK4819_INT_CTCSS_LOST    (1u << 8)
#define BK4819_INT_CTCSS_FOUND   (1u << 9)

/* BK4819 GPIO masks the stock band switch uses (sub_01E41382) */
#define BK4819_GPIO_TX_VHF 0x08u
#define BK4819_GPIO_TX_UHF 0x10u
#define BK4819_GPIO_RX_UHF 0x20u

/* Beken BK4819 v3 register description: separate synthesizer, PA and modulation controls. Keeping PLL/VCO enabled is
 * necessary for CW keying (RADIO_CwPrepare, radio/radio.c); RF leakage and chirp still need measurement. */
#define BK4819_REG30_VCO_CAL       (1u << 15)
#define BK4819_REG30_PA_GAIN       (1u << 3)
#define BK4819_REG30_MIC_ADC       (1u << 2)
#define BK4819_REG30_AF_DAC        (1u << 9)
#define BK4819_REG30_TX_ON         0xC1FEu
#define BK4819_REG30_TX_TONE       ((BK4819_REG30_TX_ON | BK4819_REG30_AF_DAC) & ~BK4819_REG30_MIC_ADC)   /* 0xC3FA */
#define BK4819_REG30_PLL_VCO       0x01F0u
#define BK4819_REG40_TX_DEVIATION  (1u << 12)

void     BK4819_Init(void);
void     BK4819_RxBand(uint32_t freq_10hz);   /* REG_4F for the band, at every receive set-up (NRFB; NRF none) */
void     BK4819_Filters(void);      /* once at power-on, after the calibration is read: NRFB's per-radio filter sets */
uint16_t BK4819_ReadRegister(uint8_t reg);
void     BK4819_WriteRegister(uint8_t reg, uint16_t value);

void     BK4819_SetMode(BK4819_Mode_t mode);
void     BK4819_SetFrequency(uint32_t freq_10hz);
uint16_t BK4819_GetRSSI(void);
BK4819_CssScanResult_t BK4819_GetCxCSSScanResult(uint32_t *cdcss, uint16_t *ctcss);

void     BK4819_SetAF(BK4819_AF_t af);
void     BK4819_SetVolume(uint8_t level);            /* 0..15 */
void     BK4819_SetFilterBandwidth(bool narrow);
void     BK4819_SetGpio(uint8_t mask, bool on);
void     BK4819_SetupSquelch(uint8_t open_rssi, uint8_t close_rssi, uint8_t open_noise, uint8_t close_noise,
                             uint8_t open_glitch, uint8_t close_glitch);
void     BK4819_SetInterrupts(uint16_t mask);
uint16_t BK4819_TakeInterrupts(void);
uint16_t BK4819_TakeFlags(uint16_t mask);            /* only these flags, taken now or by an earlier call */
#define BK4819_INT_FSK_RX_DONE   (1u << 13)
#define BK4819_INT_FSK_FULL      (1u << 12)
#define BK4819_INT_FSK_SYNC      (1u << 1)
#define BK4819_INT_FSK_RX        (BK4819_INT_FSK_RX_DONE | BK4819_INT_FSK_FULL | BK4819_INT_FSK_SYNC)
/* FSK receiver audio/register profile. The values are kept together so a gain, filter or mode change does not
 * need edits inside the register sequence; radio/fskrx.c holds the profile verified on the NRF V0.27 radio. */
typedef struct {
	uint16_t rx_ctrl;        /* REG_58: mode, RX gain, preamble polarity, bandwidth and FSK enable */
	uint16_t rx_preamble;    /* REG_59: preamble length and sync word length */
	uint16_t rx_tone_gain;   /* REG_70: tone 1 enable/gain and tone 2/FSK tuning gain */
	uint16_t rx_tone1_word;  /* REG_71: tone 1, the 2200 Hz space reference */
	uint16_t rx_bitrate_word;/* REG_72: bit clock, 1200 Hz */
	uint16_t rx_crc_word;    /* REG_5C: CRC option, 0xAA30 = no CRC */
	uint16_t rx_if;          /* REG_43: IF bandwidth and post-FM demod gain */
	uint16_t rx_af_gain;     /* REG_48: AF Rx gain */
	uint16_t rx_af_bypass;   /* REG_2B bits set while the FSK modem is active */
	uint16_t rx_af_hpf_1;    /* REG_54: 300 Hz AF Rx response coefficient, word 1 */
	uint16_t rx_af_hpf_2;    /* REG_55: 300 Hz AF Rx response coefficient, word 2 */
	uint16_t rx_af_lpf_3000; /* REG_75: 3000 Hz AF Rx response coefficient */
} BK4819_FskRxCfg_t;

/* The profile above is applied for the whole receive; len bytes follow the sync word and the "almost full"
 * interrupt fires at full_words 16-bit words. */
void     BK4819_FskRxOn(const BK4819_FskRxCfg_t *cfg, uint16_t sync_hi, uint16_t sync_lo, uint8_t len,
                        uint8_t full_words);
void     BK4819_FskRxOff(void);
bool     BK4819_FskRxArmed(void);                        /* the chip still has FSK RX enabled */
bool     BK4819_FskRxActive(void);                       /* our FSK receive has not been stopped */
uint16_t BK4819_FskRead(void);
/* FSK transmitter (APRS through the modem, experimental: radio/fsktx.c holds the profile; not tried on a radio). */
#define BK4819_INT_FSK_TX_DONE   (1u << 15)
typedef struct {
	uint16_t tx_ctrl;        /* REG_58: TX mode (bits 15-13: 1 = FFSK 1200/1800, 3 = 1200/2400), bits 7-6, FSK on */
	uint16_t tx_preamble;    /* REG_59: preamble length (bits 7-4) and sync word length (bit 3) */
	uint16_t tx_gain;        /* REG_70: tone 2/FSK enable (bit 7) and tuning gain (bits 6-0): the deviation */
	uint16_t tx_tone_word;   /* REG_72: TONE2/FSK frequency control word (1200 Hz) */
	uint16_t tx_crc_word;    /* REG_5C: CRC option, 0xAA30 = no CRC */
} BK4819_FskTxCfg_t;
/* Set up a packet of len bytes (1-2048) after the preamble and sync word; wait 30 ms, BK4819_FskTxClear (the TX
 * FIFO emptied), wait 20 ms; then up to 128 words with BK4819_FskTxWrite, BK4819_FskTxGo to send, BK4819_INT_FSK_TX_DONE (BK4819_TakeFlags) when it has gone out,
 * BK4819_FskTxOff after. The transmitter must be keyed. */
void     BK4819_FskTxOn(const BK4819_FskTxCfg_t *cfg, uint16_t sync_hi, uint16_t sync_lo, uint16_t len);
void     BK4819_FskTxClear(const BK4819_FskTxCfg_t *cfg);
void     BK4819_FskTxWrite(uint16_t w);
void     BK4819_FskTxGo(const BK4819_FskTxCfg_t *cfg);
void     BK4819_FskTxOff(void);
void     BK4819_RxOn(void);
void     BK4819_Sleep(void);
void     BK4819_SetCtcss(uint16_t tenths, uint8_t level);
void     BK4819_SetDcs(uint32_t word, bool inverted, uint8_t level);
void     BK4819_CssOff(void);
void     BK4819_DtmfRxOn(void);
void     BK4819_DtmfRxOff(void);
int      BK4819_DtmfTake(void);                      /* 0-15 or -1 */
uint16_t BK4819_ToneWord(uint16_t hz);               /* REG_71 / REG_72 value */
void     BK4819_TailTone(bool dcs, uint8_t level);  /* squelch tail elimination at TX end */
void     BK4819_TxTonesOn(bool dual);                /* dual: DTMF generator; else one tone */
void     BK4819_TxTonePair(uint16_t w1, uint16_t w2);
void     BK4819_TxTonesOff(void);
void     BK4819_TxMonitor(bool on);                  /* tone heard locally, mic out (stock TX mode 4); REG_48 left */
void     BK4819_CssScanStart(void);
/* BK4819_TONE_DCS_N: *value = the 23-bit word heard; BK4819_TONE_CTCSS: *value = 0.1 Hz; BK4819_TONE_OFF: nothing */
BK4819_Tone_t BK4819_CssScanRead(uint32_t *value);
bool     BK4819_CssHeard(BK4819_Tone_t kind);
void     BK4819_SetPa(uint8_t bias, uint8_t gain);
void     BK4819_TxMute(bool on);
void     BK4819_SetMicGain(uint8_t gain);           /* 0..31, 0..63 on NRFB */
void     BK4819_TxOn(void);
void     BK4819_TxPrepare(bool pll_only);          /* start the synthesizer with the PA gate closed */
void     BK4819_Beep(uint16_t hz);
uint8_t  BK4819_GetNoise(void);
uint16_t BK4819_GetVoiceLevel(void);         /* REG_64 */
bool     BK4819_SquelchOpen(void);   /* REG_0C bit 1: the chip's squelch is open */

#endif
