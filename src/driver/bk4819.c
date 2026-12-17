/* Open-UV5R-Mini: BK4819 RF transceiver driver.
 *
 * Bus timing, init values and mode values are the ones the stock UV-5R Mini firmware uses
 * (sub_01E409C4 read, sub_01E3E0B2 write, sub_01E46F3E init, sub_01E3FC64 mode switch).
 */
#include "driver/bk4819.h"
#include "board.h"
#include "variant.h"
#include "driver/gpio.h"
#include "driver/system.h"
#include "store/calib.h"

#define BUS_DELAY() SYSTEM_DelayUs(1) /* stock: sub_01E3E042(5) */

static void BK4819_WriteU8(uint8_t data)
{
	for (uint8_t bit = 0x80; bit; bit >>= 1) {
		GPIO_ClearBit(PIN_BK4819_SCK);
		GPIO_Write(PIN_BK4819_SDATA, data & bit);
		BUS_DELAY();
		GPIO_SetBit(PIN_BK4819_SCK);
		BUS_DELAY();
	}
}

uint16_t BK4819_ReadRegister(uint8_t reg)
{
	uint16_t value = 0;

	GPIO_ClearBit(PIN_BK4819_SCN);
	BUS_DELAY();
	BK4819_WriteU8(reg | 0x80);           /* bit 7 = read */
	GPIO_ClearBit(PIN_BK4819_SCK);
	BUS_DELAY();
	GPIO_SetInput(PIN_BK4819_SDATA);
	GPIO_SetBit(PIN_BK4819_SDATA);        /* as stock sub_01E409C4: input, then the output latch high */
	BUS_DELAY();
	for (uint16_t bit = 0x8000; bit; bit >>= 1) {
		GPIO_SetBit(PIN_BK4819_SCK);
		value <<= 1;
		BUS_DELAY();
		if (GPIO_CheckBit(PIN_BK4819_SDATA))
			value |= 1;
		GPIO_ClearBit(PIN_BK4819_SCK);
		BUS_DELAY();
	}
	GPIO_SetOutput(PIN_BK4819_SDATA);
	GPIO_SetBit(PIN_BK4819_SCN);
	BUS_DELAY();
	GPIO_ClearBit(PIN_BK4819_SCK);
	GPIO_ClearBit(PIN_BK4819_SDATA);
	return value;
}

void BK4819_WriteRegister(uint8_t reg, uint16_t value)
{
	GPIO_ClearBit(PIN_BK4819_SCN);
	BUS_DELAY();
	BK4819_WriteU8(reg);
	BK4819_WriteU8(value >> 8);
	BK4819_WriteU8(value & 0xFF);
	BUS_DELAY();
	GPIO_SetBit(PIN_BK4819_SCN);
	BUS_DELAY();
	GPIO_ClearBit(PIN_BK4819_SCK);
	GPIO_ClearBit(PIN_BK4819_SDATA);
}

/* Init sequence in the order the stock firmware writes it (sub_01E46F3E, 0x01E46FFA..0x01E471C8). */
static const uint16_t AGC_TABLE[16] = {
	0x006F, 0x106B, 0x2067, 0x3062, 0x4050, 0x5047, 0x603A, 0x702C,
	0x8041, 0x9037, 0xA025, 0xB017, 0xC0E4, 0xD0CB, 0xE0B5, 0xF09F,
};

void BK4819_Init(void)
{
	GPIO_ConfigOutput(PIN_BK4819_SCN, true);
	GPIO_ConfigOutput(PIN_BK4819_SCK, false);
	GPIO_ConfigOutput(PIN_BK4819_SDATA, false);
	/* Stock board init (sub_01E485EC) keeps the pull-up on PC0, the only output pin with one. The BK4819 seems to
	 * only pull SDATA low when it answers a read: without the pull-up the 1-bits float, and on a radio
	 * (2026-11-21) the RSSI read as about 6 (-157 dBm) with a strong signal and the squelch only blinked open. */
	GPIO_SetPullUp(PIN_BK4819_SDATA, true);
	/* The PA is off before any radio setting or app runs. A reset must not leave the previous session's PA
	 * keyed; this is the hardware default the app API relies on. */
	BK4819_SetPa(0, 0);

	BK4819_WriteRegister(BK4819_REG_00, 0x8000);
	BK4819_WriteRegister(BK4819_REG_00, 0x0000);
	BK4819_WriteRegister(BK4819_REG_37, gVariant.reg37);
	BK4819_WriteRegister(BK4819_REG_13, 0x03BE);
	BK4819_WriteRegister(BK4819_REG_12, 0x037B);
	BK4819_WriteRegister(BK4819_REG_11, 0x027B);
	BK4819_WriteRegister(BK4819_REG_10, 0x007A);
	BK4819_WriteRegister(BK4819_REG_14, 0x0019);
	BK4819_WriteRegister(BK4819_REG_49, 0x2A38);
	BK4819_WriteRegister(BK4819_REG_7B, 0x8420);
	BK4819_WriteRegister(BK4819_REG_19, 0x1041);
	BK4819_WriteRegister(BK4819_REG_2A, 0x4F18);
	for (unsigned i = 0; i < 16; i++)
		BK4819_WriteRegister(BK4819_REG_09, AGC_TABLE[i]);
	BK4819_WriteRegister(BK4819_REG_21, 0x06D8);
	BK4819_WriteRegister(BK4819_REG_72, 0x3065);
	BK4819_WriteRegister(BK4819_REG_5C, 0x5665);
	BK4819_WriteRegister(BK4819_REG_5D, 0x0F00);
	/* TX deviation, as stock (0x01E47142): REG_40 = (REG_40 & 0xF000) | 0x04D2 (0x050A on NRFB, stock V0.04), the top 4
	 * bits kept from the chip's reset value. Bit 12 there switches TX deviation on (UV-K5 notes). A plain write of 0x04D2
	 * (until 2026-11-24) cleared it, and on a radio transmit sent a bare carrier: no voice, no CTCSS/DCS. */
	BK4819_WriteRegister(BK4819_REG_40, (uint16_t)((BK4819_ReadRegister(BK4819_REG_40) & 0xF000u) | gVariantRf.reg40));
	BK4819_WriteRegister(BK4819_REG_75, 0xD42D);
	BK4819_WriteRegister(BK4819_REG_54, 0x91C1);
	BK4819_WriteRegister(BK4819_REG_55, 0x3040);
	BK4819_WriteRegister(BK4819_REG_28, 0x6B38);
	BK4819_WriteRegister(BK4819_REG_7D, 0xE952);
	BK4819_WriteRegister(BK4819_REG_48, 0xB3BF);
	BK4819_WriteRegister(BK4819_REG_1F, 0x5454);
	BK4819_WriteRegister(BK4819_REG_3E, 0xA037);
	BK4819_WriteRegister(BK4819_REG_77, 0x88EF);
	BK4819_WriteRegister(BK4819_REG_4F, 0x3732);
	BK4819_WriteRegister(BK4819_REG_26, 0x13A0);
	/* The registers only this kind's stock init writes (variant/nrfb.c for V0.04): the V0.27-derived sequence above
	 * has no values for them, and the chip stayed at its reset state, which is not how the radio's own firmware has
	 * it. */
	for (unsigned i = 0; i < gVariantInitExtraN; i++)
		BK4819_WriteRegister(gVariantInitExtra[i][0], gVariantInitExtra[i][1]);
	/* The board's RF chip comes in two versions, told apart by REG_00 (read after the soft reset above): 0x4819 and
	 * 0x4829 (FD6818B). On the 0x4829, FSK from the other version never synced with REG_73 at 0x6681 (NRFB's init, stock
	 * V0.04's) and did with 0x4682 (one radio pair, 2026-11-19). Chosen by the chip ID, not by the kind of radio, and
	 * after the kind's init list so that its write cannot win. Nothing writes REG_73 to a fixed value after this: the
	 * AM/USB path changes bit 4 only (radio.c). */
	if (BK4819_ReadRegister(BK4819_REG_00) == BK4819_CHIP_4829)
		BK4819_WriteRegister(BK4819_REG_73, 0x4682);
}

/* REG_4F, the squelch's noise thresholds, by band at every receive set-up, as stock V0.04 does with REG_78 (NRFB
 * only). */
void BK4819_RxBand(uint32_t freq_10hz)
{
	VARIANT_RxBand(BK4819_WriteRegister, freq_10hz);
}

/* The filter sets stock V0.04 writes at power-on from the calibration bytes 0xF21B-0xF21E (NRFB only; the variant
 * file does it). Stock reads the bytes as they are, with no check of the calibration: blank bytes (0xFF) select set 7,
 * and so they do here, whether the calibration is blank or missing. Nothing writes these registers again. */
void BK4819_Filters(void)
{
	uint8_t sel[4];

	for (unsigned i = 0; i < 4; i++)
		sel[i] = CALIB_Present() ? CALIB_Byte((uint16_t)(0x21B + i)) : 0xFFu;
	VARIANT_Filters(BK4819_WriteRegister, sel);
}

void BK4819_SetMode(BK4819_Mode_t mode)
{
	static const uint16_t REG30[] = { 0x0000, 0xBFF1, 0xC1FE, 0x0302, 0xC3FA };

	BK4819_WriteRegister(BK4819_REG_30, 0x0000);
	if (mode != BK4819_MODE_OFF && mode < sizeof(REG30) / sizeof(REG30[0]))
		BK4819_WriteRegister(BK4819_REG_30, REG30[mode]);
}

void BK4819_SetFrequency(uint32_t freq_10hz)
{
	freq_10hz = CALIB_TrimFreq(freq_10hz);
	BK4819_WriteRegister(BK4819_REG_38, freq_10hz & 0xFFFF);
	BK4819_WriteRegister(BK4819_REG_39, freq_10hz >> 16);
}

uint16_t BK4819_GetRSSI(void)
{
	return BK4819_ReadRegister(BK4819_REG_67) & 0x01FF;
}

/* Same register order as the stock sub_01E4ECB4: REG_69, REG_6A, then REG_68. */
BK4819_CssScanResult_t BK4819_GetCxCSSScanResult(uint32_t *cdcss, uint16_t *ctcss)
{
	uint16_t high = BK4819_ReadRegister(BK4819_REG_69);

	if ((high & 0x8000) == 0) {
		uint16_t low = BK4819_ReadRegister(BK4819_REG_6A);
		*cdcss = ((uint32_t)(high & 0xFFF) << 12) | (low & 0xFFF);
		return BK4819_CSS_CDCSS;
	}

	uint16_t raw = BK4819_ReadRegister(BK4819_REG_68);
	if ((raw & 0x8000) == 0) {
		*ctcss = (uint16_t)(((uint32_t)(raw & 0x1FFF) * 4843) / 10000); /* to 0.1 Hz units */
		return BK4819_CSS_CTCSS;
	}
	return BK4819_CSS_NONE;
}

/* ------------------------------------------------------------------------------------------------------------------
 * Radio functions. Register facts from the stock firmware where it has them (addresses given), else from the BK4819
 * notes of the UV-K5 open firmware (DualTachyon, Apache-2.0), used as a reference only; this code is written fresh.
 */

/* REG_47 = 0x6040 | type << 8 (V0.04: 0x6042 | type << 8); the types are the UV-K5's (BK4819_AF_t)
 * (sub_01E40AA0, table at 0x01E5DF08: 0x000 mute, 0x100 FM, 0x200, 0x300 beep, 0x600). For AM it ORs the entry
 * into 0x6640 instead of 0x6040, so AM audio is type 7. */
void BK4819_SetAF(BK4819_AF_t af)
{
	BK4819_WriteRegister(BK4819_REG_47, (uint16_t)(gVariantRf.af | ((uint16_t)af << 8)));
}

/* AF DAC gain, REG_48 bits 4..9 (stock: (vol << 4 | 0x800F) & 0x83FF; 0xB3BF at init). level 0..15. */
void BK4819_SetVolume(uint8_t level)
{
	uint16_t g = level > 15 ? 63 : (uint16_t)(level * 4u + (level ? 3u : 0u));

	BK4819_WriteRegister(BK4819_REG_48, (uint16_t)(0xB00Fu | (g << 4)) & 0xB3FFu);
}

void BK4819_SetFilterBandwidth(bool narrow)
{
	BK4819_WriteRegister(BK4819_REG_43, narrow ? gVariantRf.narrow : 0x3028);
}

/* BK4819 GPIO pins through REG_33 as the stock app drives them (sub_01E4135C): clear mask << 8 to make the pin an
 * output, then set or clear mask in the low byte. */
void BK4819_SetGpio(uint8_t mask, bool on)
{
	uint16_t r = BK4819_ReadRegister(BK4819_REG_33);

	r &= (uint16_t)~((uint16_t)mask << 8);
	if (on)
		r |= mask;
	else
		r &= (uint16_t)~mask;
	BK4819_WriteRegister(BK4819_REG_33, r);
}

/* Squelch thresholds: RSSI (REG_78), noise (REG_4F), glitch (REG_4D / REG_4E). */
void BK4819_SetupSquelch(uint8_t open_rssi, uint8_t close_rssi, uint8_t open_noise, uint8_t close_noise,
                         uint8_t open_glitch, uint8_t close_glitch)
{
	BK4819_WriteRegister(BK4819_REG_70, 0);
	BK4819_WriteRegister(BK4819_REG_4D, (uint16_t)(0xA000u | close_glitch));
	BK4819_WriteRegister(BK4819_REG_4E, (uint16_t)(0x6F00u | open_glitch));
	BK4819_WriteRegister(BK4819_REG_4F, (uint16_t)(close_noise << 8 | open_noise));
	BK4819_WriteRegister(BK4819_REG_78, (uint16_t)(open_rssi << 8 | close_rssi));
}

/* Interrupt flags (REG_02 bits, enabled in REG_3F): squelch found 3, lost 2; CTCSS found 9, lost 8 (reference). */
void BK4819_SetInterrupts(uint16_t mask)
{
	BK4819_WriteRegister(BK4819_REG_3F, mask);
}

/* Flags taken from the chip but not yet asked for: the DTMF decoder and the FSK receiver both clear REG_02, so
 * each takes only its own bits (BK4819_TakeFlags) and leaves the others here. */
static uint16_t s_flags;

/* Returns the flags of a pending interrupt (REG_0C bit 0), and clears it; 0 if none. The interrupt-request gate
 * must be honoured: if REG_02 is written and read while no interrupt is pending, the chip can keep returning a
 * stale "FIFO almost full" snapshot, which made the receiver over-read the FIFO and consume stale words. */
uint16_t BK4819_TakeInterrupts(void)
{
	uint16_t f;

	if (!(BK4819_ReadRegister(BK4819_REG_0C) & 1u))
		return 0;
	BK4819_WriteRegister(BK4819_REG_02, 0);
	f = BK4819_ReadRegister(BK4819_REG_02);
	s_flags |= f;
	return f ? f : 0x8000u;
}

uint16_t BK4819_TakeFlags(uint16_t mask)
{
	uint16_t f;

	BK4819_TakeInterrupts();
	f = s_flags & mask;
	s_flags &= (uint16_t)~mask;
	return f;
}

/* FSK receiver (APRS, Sean 2026-11-27). The stock app never uses the chip's FSK modem, so nothing here is from
 * stock: the register meanings are the ones the UV-K5 community found for the same chip. Verified on the NRF
 * V0.27 radio (BK4819 0x4819, 2026-12-15): FFSK 1200/2400 receives a Bell 202 APRS beacon from KD3ABW-1.
 *   REG_70          tone 1 enable/gain and tone 2/FSK tuning gain (profile)
 *   REG_71          tone 1, the 2200 Hz space reference (profile)
 *   REG_72          bit rate as a tone word: 1200 bits/s = 0x3065 (profile)
 *   REG_58          bits 15-13 TX mode, 12-10 RX mode (4 = FFSK 1200/2400), 9-8 RX gain,
 *                   4 preamble type, 3-1 RX bandwidth, 0 FSK on (profile)
 *   REG_59          15 clear TX FIFO, 14 clear RX FIFO, 13 scramble, 12 RX on, 11 TX on, 10 invert RX data,
 *                   7-4 preamble length, 3 sync word 32 bits (else 16) (profile)
 *   REG_5A, REG_5B  the sync word (high, low)
 *   REG_5C          CRC option, 0xAA30 = no CRC of its own (profile)
 *   REG_5D          the packet length in bytes, high byte
 *   REG_5E          the RX FIFO "almost full" level (words) in the low bits
 *   REG_5F          the FIFO, 16 bits a read
 *   REG_02 / 3F     15 FSK TX done, 14 FIFO almost empty, 13 FSK RX done, 12 FIFO almost full, 1 FSK sync found
 *   REG_2B/43/48/54/55/75  AF and IF aids for the modem (profile, saved and restored around reception) */
static uint16_t s_fsk_af_save[6];
static bool s_fsk_af_saved;

static void fsk_af(bool on, const BK4819_FskRxCfg_t *cfg)
{
	static const uint8_t regs[6] = { BK4819_REG_2B, BK4819_REG_43, BK4819_REG_48, BK4819_REG_54, BK4819_REG_55, BK4819_REG_75 };

	if (on) {
		BK4819_SetAF(BK4819_AF_MUTE); /* keep the speaker quiet while the FSK modem owns the receiver */
		if (!s_fsk_af_saved) {
			for (unsigned i = 0; i < 6; i++)
				s_fsk_af_save[i] = BK4819_ReadRegister(regs[i]);
			s_fsk_af_saved = true;
		}
		BK4819_WriteRegister(BK4819_REG_2B, (uint16_t)(BK4819_ReadRegister(BK4819_REG_2B) | cfg->rx_af_bypass));
		BK4819_WriteRegister(BK4819_REG_43, cfg->rx_if);
		BK4819_WriteRegister(BK4819_REG_48, cfg->rx_af_gain);
		BK4819_WriteRegister(BK4819_REG_54, cfg->rx_af_hpf_1);
		BK4819_WriteRegister(BK4819_REG_55, cfg->rx_af_hpf_2);
		BK4819_WriteRegister(BK4819_REG_75, cfg->rx_af_lpf_3000);
	} else if (s_fsk_af_saved) {
		for (unsigned i = 0; i < 6; i++)
			BK4819_WriteRegister(regs[i], s_fsk_af_save[i]);
		s_fsk_af_saved = false;
	}
}

void BK4819_FskRxOn(const BK4819_FskRxCfg_t *cfg, uint16_t sync_hi, uint16_t sync_lo, uint8_t len,
                    uint8_t full_words)
{
	BK4819_WriteRegister(BK4819_REG_70, cfg->rx_tone_gain);
	BK4819_WriteRegister(BK4819_REG_71, cfg->rx_tone1_word);
	BK4819_WriteRegister(BK4819_REG_72, cfg->rx_bitrate_word);
	BK4819_WriteRegister(BK4819_REG_58, cfg->rx_ctrl);
	BK4819_WriteRegister(BK4819_REG_5A, sync_hi);
	BK4819_WriteRegister(BK4819_REG_5B, sync_lo);
	BK4819_WriteRegister(BK4819_REG_5C, cfg->rx_crc_word);
	BK4819_WriteRegister(BK4819_REG_5D, (uint16_t)((len - 1u) << 8));
	BK4819_WriteRegister(BK4819_REG_5E, (uint16_t)(64u << 3 | (full_words & 7u)));
	fsk_af(true, cfg);
	BK4819_WriteRegister(BK4819_REG_59, (uint16_t)(0x4000u | cfg->rx_preamble));  /* RX off, clear FIFO */
	BK4819_WriteRegister(BK4819_REG_02, 0);              /* clear any old interrupt and its vector */
	(void)BK4819_ReadRegister(BK4819_REG_02);
	s_flags &= (uint16_t)~BK4819_INT_FSK_RX;
	BK4819_WriteRegister(BK4819_REG_3F, (uint16_t)(BK4819_ReadRegister(BK4819_REG_3F) | BK4819_INT_FSK_RX));
	BK4819_WriteRegister(BK4819_REG_59, (uint16_t)(0x1000u | cfg->rx_preamble));  /* FSK RX on */
}

void BK4819_FskRxOff(void)
{
	BK4819_WriteRegister(BK4819_REG_59, 0x4000);
	BK4819_WriteRegister(BK4819_REG_58, 0);
	BK4819_WriteRegister(BK4819_REG_70, 0);
	fsk_af(false, 0);
	BK4819_WriteRegister(BK4819_REG_3F, (uint16_t)(BK4819_ReadRegister(BK4819_REG_3F) & ~BK4819_INT_FSK_RX));
	BK4819_WriteRegister(BK4819_REG_02, 0);
	(void)BK4819_ReadRegister(BK4819_REG_02);
	s_flags &= (uint16_t)~BK4819_INT_FSK_RX;
}

/* the FSK interrupts are still enabled (RADIO_Apply and the DTMF decoder write REG_3F) */
bool BK4819_FskRxArmed(void)
{
	return (BK4819_ReadRegister(BK4819_REG_3F) & BK4819_INT_FSK_RX) == BK4819_INT_FSK_RX &&
	       (BK4819_ReadRegister(BK4819_REG_58) & 1u);
}

bool BK4819_FskRxActive(void)
{
	return s_fsk_af_saved;
}

uint16_t BK4819_FskRead(void)
{
	return BK4819_ReadRegister(BK4819_REG_5F);
}

/* FSK transmitter (APRS through the modem, experimental). Nothing here is from stock either: the register meanings
 * are Beken's register list (REG-BK4819-E02 V1.1) and the UV-K5 community's FFSK transmit code (MDC1200, AIRCOPY):
 *   REG_58 15-13  TX mode: 0 FSK 1.2K/2.4K (direct FM, no tones), 1 FFSK 1200/1800, 3 FFSK 1200/2400, 5 NOAA SAME
 *   REG_59 15     clear the TX FIFO; 11 TX on; 9 invert the TX data; 7-4 preamble bytes - 1; 3 sync word 32 bits
 *   REG_5D        the data length - 1: bits 15-8 its low 8 bits, 7-5 its high 3 bits (up to 2048 bytes)
 *   REG_5E 9-3    the TX FIFO's "almost empty" level (of 128 words); 2-0 the RX FIFO's "almost full" level
 *   REG_5F        the FIFO, 16 bits a write
 *   REG_02 / 3F   15 FSK TX done, 14 TX FIFO almost empty
 * The chip sends the preamble (0xAA or 0x55, picked by the top bit of sync byte 0), the sync word (REG_5A high byte
 * first), then the data from the FIFO, as raw bits. Only "TX done" is used: radio/fsktx.c tops the FIFO up by the
 * clock. The order of the writes is that of TEXT's transmitter (app/textcore.c transmit()), which sends this chip's
 * FSK packets on radios: the modem set (FskTxOn), 30 ms, the FIFO cleared (FskTxClear), 20 ms, the words, TX on. The
 * two waits are the caller's (radio/fsktx.c), so this driver keeps to register writes. */
void BK4819_FskTxOn(const BK4819_FskTxCfg_t *cfg, uint16_t sync_hi, uint16_t sync_lo, uint16_t len)
{
	uint16_t n = (uint16_t)(len - 1u);

	BK4819_WriteRegister(BK4819_REG_70, cfg->tx_gain);
	BK4819_WriteRegister(BK4819_REG_72, cfg->tx_tone_word);
	BK4819_WriteRegister(BK4819_REG_58, cfg->tx_ctrl);
	BK4819_WriteRegister(BK4819_REG_5A, sync_hi);
	BK4819_WriteRegister(BK4819_REG_5B, sync_lo);
	BK4819_WriteRegister(BK4819_REG_5C, cfg->tx_crc_word);
	BK4819_WriteRegister(BK4819_REG_5D, (uint16_t)((n & 0xFFu) << 8 | (n >> 8 & 7u) << 5));
	BK4819_WriteRegister(BK4819_REG_5E, (uint16_t)(64u << 3 | 4u));
}

void BK4819_FskTxClear(const BK4819_FskTxCfg_t *cfg)
{
	BK4819_WriteRegister(BK4819_REG_59, (uint16_t)(0x8000u | cfg->tx_preamble));   /* clear the TX FIFO */
	BK4819_WriteRegister(BK4819_REG_59, cfg->tx_preamble);
}

void BK4819_FskTxWrite(uint16_t w)
{
	BK4819_WriteRegister(BK4819_REG_5F, w);
}

void BK4819_FskTxGo(const BK4819_FskTxCfg_t *cfg)
{
	BK4819_WriteRegister(BK4819_REG_02, 0);              /* clear any old interrupt and its vector */
	(void)BK4819_ReadRegister(BK4819_REG_02);
	s_flags &= (uint16_t)~BK4819_INT_FSK_TX_DONE;
	BK4819_WriteRegister(BK4819_REG_3F, (uint16_t)(BK4819_ReadRegister(BK4819_REG_3F) | BK4819_INT_FSK_TX_DONE));
	BK4819_WriteRegister(BK4819_REG_59, (uint16_t)(0x0800u | cfg->tx_preamble));   /* FSK TX on */
}

void BK4819_FskTxOff(void)
{
	BK4819_WriteRegister(BK4819_REG_59, 0x8000);         /* TX off, the FIFO cleared */
	BK4819_WriteRegister(BK4819_REG_59, 0);
	BK4819_WriteRegister(BK4819_REG_58, 0);
	BK4819_WriteRegister(BK4819_REG_70, 0);
	BK4819_WriteRegister(BK4819_REG_3F, (uint16_t)(BK4819_ReadRegister(BK4819_REG_3F) & ~BK4819_INT_FSK_TX_DONE));
	BK4819_WriteRegister(BK4819_REG_02, 0);
	(void)BK4819_ReadRegister(BK4819_REG_02);
	s_flags &= (uint16_t)~BK4819_INT_FSK_TX_DONE;
}

/* Receive on: REG_37 0x1D0F, 0x9D1F on NRFB (stock sub_01E40D34), REG_30 off then 0xBFF1 (stock mode 1). */
void BK4819_RxOn(void)
{
	BK4819_WriteRegister(BK4819_REG_37, gVariant.reg37);
	BK4819_WriteRegister(BK4819_REG_30, 0x0000);
	BK4819_WriteRegister(BK4819_REG_30, 0xBFF1);
}

/* Everything off, as the stock TX/RX switch does for power saving: REG_30 = 0, REG_37 = 0x1D00. */
void BK4819_Sleep(void)
{
	BK4819_WriteRegister(BK4819_REG_30, 0x0000);
	BK4819_WriteRegister(BK4819_REG_37, 0x1D00);
}

/* Sub-audio, CTCSS. The same setting serves transmit (the tone is sent) and receive (REG_0C bit 10 says the tone
 * is heard), as stock sub_01E4D97A: REG_51 = (level | 0x9000) & 0x907F, REG_07 = tenths * 206489 / 100000 (CTC1),
 * REG_07 = 0x21CD (CTC2, the squelch-tail tone), REG_52 = 0x0292 (NRFB: from the tone, and REG_25: variant file).
 * level is the radio's own (calibration 0xF211). */
void BK4819_SetCtcss(uint16_t tenths, uint8_t level)
{
	BK4819_WriteRegister(BK4819_REG_51, (uint16_t)((level | 0x9000u) & 0x907Fu));
	BK4819_WriteRegister(BK4819_REG_07, (uint16_t)(((uint32_t)tenths * 206489u) / 100000u));
	BK4819_WriteRegister(BK4819_REG_07, 0x21CD);
	VARIANT_Css(BK4819_WriteRegister, VARIANT_CSS_CTCSS, tenths);
}

/* Sub-audio, DCS, as stock sub_01E4D880: REG_51 = 0x8000 (normal) or 0xA000 (inverted) | level (calibration
 * 0xF212, bit 7 cleared; the other way round in V0.04, so on NRFB), REG_07 = 2775, then the 23-bit word in two halves
 * through REG_08. Receive: REG_0C bit 14 (normal) or 15 (inverted) says the code is heard. */
void BK4819_SetDcs(uint32_t word, bool inverted, uint8_t level)
{
	BK4819_WriteRegister(BK4819_REG_51, (uint16_t)((inverted ? gVariantRf.dcs_i : gVariantRf.dcs_n) | (level & 0x7Fu)));
	BK4819_WriteRegister(BK4819_REG_07, 2775);
	BK4819_WriteRegister(BK4819_REG_08, (uint16_t)(word & 0xFFFu));
	BK4819_WriteRegister(BK4819_REG_08, (uint16_t)(0x8000u | (word >> 12 & 0xFFFu)));
	VARIANT_Css(BK4819_WriteRegister, VARIANT_CSS_DCS, 0);
}

/* Squelch tail elimination when transmit ends, as stock sub_01E4D7BA(1): with no tone or CTCSS, a 55 Hz tone
 * (REG_51 = (level | 0x9000) & 0x907F, REG_07 = 1137 = 55.06 Hz) and REG_52 bits 13-15 cleared; with DCS, REG_52 bit
 * 15 set (bits 13-14 cleared). */
void BK4819_TailTone(bool dcs, uint8_t level)
{
	uint16_t r52 = BK4819_ReadRegister(BK4819_REG_52) & 0x1FFFu;

	if (dcs)
		r52 |= 0x8000u;
	else {
		BK4819_WriteRegister(BK4819_REG_51, (uint16_t)((level | 0x9000u) & 0x907Fu));
		BK4819_WriteRegister(BK4819_REG_07, 1137);
	}
	BK4819_WriteRegister(BK4819_REG_52, r52);
}

/* Sub-audio scan (stock: mode off, REG_51 = 0x0300, mode RX; the 0x01E4FCE6 path of the tone scan). */
void BK4819_CssScanStart(void)
{
	BK4819_WriteRegister(BK4819_REG_30, 0x0000);
	BK4819_WriteRegister(BK4819_REG_51, 0x0300);
	BK4819_WriteRegister(BK4819_REG_30, 0xBFF1);
}

/* What the scan heard, as stock sub_01E4ECB4 reads it: REG_69 bit 15 clear = a DCS word (REG_69 low 12 bits above
 * REG_6A low 12 bits); else REG_68 bit 15 clear = a CTCSS frequency, returned here in 0.1 Hz (stock: raw * 100000 /
 * 206489, the inverse of BK4819_SetCtcss). */
BK4819_Tone_t BK4819_CssScanRead(uint32_t *value)
{
	uint16_t hi = BK4819_ReadRegister(BK4819_REG_69), r;

	if (!(hi & 0x8000u)) {
		*value = (uint32_t)(hi & 0xFFFu) << 12 | (BK4819_ReadRegister(BK4819_REG_6A) & 0xFFFu);
		return BK4819_TONE_DCS_N;
	}
	r = BK4819_ReadRegister(BK4819_REG_68);
	if (!(r & 0x8000u)) {
		*value = (uint32_t)(r & 0x1FFFu) * 100000u / 206489u;
		return BK4819_TONE_CTCSS;
	}
	return BK4819_TONE_OFF;
}

/* DTMF decoder on receive, as stock sub_01E4D40A: REG_24 = 0x8A7F (V0.04: 0x87FF), REG_3F = 0x0800 (only the "DTMF
 * found" interrupt). Off as stock sub_01E4111C: REG_24 bit 5 cleared. */
void BK4819_DtmfRxOn(void)
{
	BK4819_WriteRegister(BK4819_REG_24, gVariantRf.dtmf_rx);
	BK4819_WriteRegister(BK4819_REG_3F, 0x0800);
}

void BK4819_DtmfRxOff(void)
{
	BK4819_WriteRegister(BK4819_REG_24, (uint16_t)(BK4819_ReadRegister(BK4819_REG_24) & ~0x20u));
	BK4819_WriteRegister(BK4819_REG_3F, 0x0000);
}

/* Tones sent while transmitting, the stock way.
 * - DTMF generator on (stock sub_01E4D40A(1)): REG_24 = 0x8A7F, REG_70 = 0xE0E0 (both tone generators, gain 0x60),
 *   REG_3F = 0x0800. A pair goes in REG_71 / REG_72 (sub_01E4D44C). Off as the DTMF decoder (REG_24 bit 5 cleared,
 *   sub_01E4111C), and REG_70 = 0.
 * - One tone (sub_01E40B24(1)): REG_70 = (REG_70 | 0xBC00) & 0xFCFF; REG_71 from sub_01E40B52.
 * - Frequency word: Hz x 10.32444 rounded, as stock's table at 0x01E66136 (941 Hz = 0x25F3, 770 Hz = 0x1F0E).
 * - Local monitor (stock mode 4 and SetAF(241), sub_01E3FC64 / sub_01E40AA0): REG_30 = 0 then 0xC3FA (the mic is
 *   left out), REG_47 = 0x6140 (AF out) and REG_48 = 0xB8A2 (a fixed AF gain). Back: REG_30 = 0xC1FE.
 *   Ours leaves REG_48 alone and writes REG_30 straight, without the 0 first. On an NRFB V0.05 radio (2026-12-16, a
 *   test app keying 1000 Hz with one change at a time, heard on a second radio): REG_48 = 0xB8A2 while transmitting
 *   made the tone fade out, faster with the mic out, and stock's whole sequence left a silent carrier (APRS, DTMF with
 *   SIDETONE on). Each of these alone was heard in full: AF DAC on, the mic out, 0xC3FA written straight, REG_30 = 0
 *   and back, AF = FM, AF = beep. REG_48 keeps the volume setting's value meanwhile (docs/RE-NOTES.md).
 */
uint16_t BK4819_ToneWord(uint16_t hz)
{
	return (uint16_t)(((uint32_t)hz * 1032444u + 50000u) / 100000u);
}

void BK4819_TxTonesOn(bool dual)
{
	if (dual) {
		BK4819_WriteRegister(BK4819_REG_24, gVariantRf.dtmf_tx);
		BK4819_WriteRegister(BK4819_REG_70, 0xE0E0);
		BK4819_WriteRegister(BK4819_REG_3F, 0x0800);
	} else
		BK4819_WriteRegister(BK4819_REG_70,
		                     (uint16_t)((BK4819_ReadRegister(BK4819_REG_70) | 0xBC00u) & 0xFCFFu));
}

void BK4819_TxTonePair(uint16_t w1, uint16_t w2)
{
	BK4819_WriteRegister(BK4819_REG_71, w1);
	BK4819_WriteRegister(BK4819_REG_72, w2);
}

void BK4819_TxTonesOff(void)
{
	BK4819_TxTonePair(0, 0);
	BK4819_WriteRegister(BK4819_REG_24, (uint16_t)(BK4819_ReadRegister(BK4819_REG_24) & ~0x20u));
	BK4819_WriteRegister(BK4819_REG_70, 0);
}

void BK4819_TxMonitor(bool on)
{
	BK4819_WriteRegister(BK4819_REG_30, on ? BK4819_REG30_TX_TONE : BK4819_REG30_TX_ON);
	BK4819_SetAF(on ? BK4819_AF_FM : BK4819_AF_MUTE);
}

/* A DTMF code heard since the last call (0-15: 0-9, A, B, C, D, *, #), or -1. Stock: REG_02 cleared, then the code
 * in REG_0B bits 8-11 (0x01E53CC0). */
int BK4819_DtmfTake(void)
{
	uint16_t f = BK4819_TakeFlags(0x0800u);

	if (!(f & 0x0800u))
		return -1;
	return (BK4819_ReadRegister(BK4819_REG_0B) >> 8) & 0xF;
}

void BK4819_CssOff(void)
{
	BK4819_WriteRegister(BK4819_REG_51, 0x0000);
	VARIANT_Css(BK4819_WriteRegister, VARIANT_CSS_NONE, 0);
}

/* Which sub-audio is heard now, from REG_0C as stock sub_01E4DE5E reads it. */
bool BK4819_CssHeard(BK4819_Tone_t kind)
{
	uint16_t r = BK4819_ReadRegister(BK4819_REG_0C);

	switch (kind) {
	case BK4819_TONE_CTCSS:  return (r & 0x0400u) != 0;
	case BK4819_TONE_DCS_N:  return (r & 0x4000u) != 0;
	case BK4819_TONE_DCS_I:  return (r & 0x8000u) != 0;
	default:                return true;
	}
}

/* PA: REG_36 = bias << 8 | gain byte (stock sub_01E4DA78: the gain byte comes from a table by power level, 0xFF or
 * 0xD7; bias 0 writes 0x007F = PA off). */
void BK4819_SetPa(uint8_t bias, uint8_t gain)
{
	BK4819_WriteRegister(BK4819_REG_36, bias ? (uint16_t)(bias << 8 | gain) : 0x007F);
}

/* Mic gain: REG_7D bits 0..4 on NRF and bits 0..5 on NRFB, as stock sets it when transmit starts (stock NRFB
 * 0x01E507E2: (REG_7D & ~0x3F) | (calibration 0xF210 & 0x3F); NRF 0x01E504FE the same with 0x1F). The mask is the
 * variant's: a 6-bit calibration byte cut to 5 bits made the microphone much quieter (2026-12-05). */
void BK4819_SetMicGain(uint8_t gain)
{
	uint16_t m = gVariant.mic_mask;

	BK4819_WriteRegister(BK4819_REG_7D,
		(uint16_t)((BK4819_ReadRegister(BK4819_REG_7D) & (uint16_t)~m) | (gain & m)));
}

void BK4819_TxMute(bool on)
{
	BK4819_WriteRegister(BK4819_REG_50, on ? 0xBB20 : 0x3B20);
}

/* Start the selected transmit state from idle. */
static void tx_start(uint16_t state)
{
	BK4819_WriteRegister(BK4819_REG_37, gVariant.reg37);
	VARIANT_TxStart(BK4819_WriteRegister);
	BK4819_WriteRegister(BK4819_REG_30, 0x0000);
	BK4819_WriteRegister(BK4819_REG_30, state);
}

void BK4819_TxOn(void) { tx_start(BK4819_REG30_TX_ON); }

void BK4819_TxPrepare(bool pll_only)
{
	tx_start(pll_only ? BK4819_REG30_PLL_VCO : BK4819_REG30_TX_ON & ~BK4819_REG30_PA_GAIN);
}

/* A local tone through the speaker (key beep). The tone generator only runs with the transmit audio path on: with the
 * chip left in receive (REG_30 = 0xBFF1) AF = beep gave hiss, not a tone (radio, 2026-11-24). So, as the UV-K5 open
 * firmware plays a tone: modulation muted (REG_50), AF = beep, tone 1 on (REG_70, REG_71), then REG_30 = AF DAC |
 * discriminator | TX DSP (0x0302): no VCO or PA bits, so nothing is radiated. hz 0 = off; the caller puts receive back
 * (BK4819_RxOn). */
void BK4819_Beep(uint16_t hz)
{
	if (!hz) {
		BK4819_WriteRegister(BK4819_REG_70, 0);
		BK4819_TxMute(false);
		return;
	}
	BK4819_TxMute(true);
	BK4819_SetAF(BK4819_AF_BEEP);
	BK4819_WriteRegister(BK4819_REG_70, (uint16_t)(0x8000u | 96u << 8));
	BK4819_WriteRegister(BK4819_REG_71, BK4819_ToneWord(hz));
	BK4819_WriteRegister(BK4819_REG_30, 0x0000);
	BK4819_WriteRegister(BK4819_REG_30, 0x0302);
}

/* The chip's own squelch result (RSSI, noise and glitch against REG_78 / REG_4F / REG_4D-4E): REG_0C bit 1, set
 * while open. Stock sub_01E4DE3C reads it this way. */
bool BK4819_SquelchOpen(void)
{
	return (BK4819_ReadRegister(BK4819_REG_0C) & 0x0002u) != 0;
}

uint8_t BK4819_GetNoise(void)
{
	return (uint8_t)(BK4819_ReadRegister(BK4819_REG_65) & 0x7F);
}

/* REG_64: the voice amplitude (the UV-K5 firmware reads it for VOX, on the mic). What it shows on receive is not
 * known yet: the MORSE app shows it live so it can be checked on a radio. */
uint16_t BK4819_GetVoiceLevel(void)
{
	return (uint16_t)(BK4819_ReadRegister(0x64) & 0x7FFF);
}
