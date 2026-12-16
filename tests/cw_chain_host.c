/* PC test of the CW seam: the real app/rf.c over the real radio/radio.c, with radio_host.c's stand-in drivers (this file
 * is radio_host.c's stub block, so keep the two in step). tests/cw_chain_host.py builds and runs it, in make check.
 * One run: grant, prepare, the sidetone before the mark, the mark's REG_30 gate and REG_36 bias, the gap's PA off, the
 * next mark, release ending the core's session, and the core's own CW refusal text reaching the app. */
/* PC test of radio/radio.c with stand-in drivers (tests/radio_host.py builds it twice: transmit off and on).
 * Checks the transmit guard (amateur bands only, never airband or AM, never with RADIO_ENABLE_TX 0), the band switch
 * outputs, and the squelch opening and closing on the RSSI. */
#include <stdio.h>
#include <string.h>
#include "radio/radio.h"
#include "app/rf.h"
#include "module/loader.h"
#include "module/map.h"
#include "app/battery.h"
#include "store/calib.h"
#include "store/channels.h"
#include "radio/dualwatch.h"
#include "radio/dtmfseq.h"
#include "radio/scan.h"
#include "radio/vox.h"
#include "radio/tones.h"
#include "radio/txlock.h"
#include "board.h"
#include "driver/bk4819.h"
#include "driver/io.h"
#include "variant.h"

bool test_pins[128];
static uint16_t rssi = 100, reg33, reg30, reg36;
static int amp, led_rx, led_tx;
static BK4819_AF_t af;

static uint16_t regs[128] = { [0x3D] = 0x2AAB, [0x73] = 0x4691, [0x7E] = 0x302E, [0x13] = 0x03BE };
static uint32_t raw_clock, pll_power_at, pll_cal_at, pll_enable_at;
static unsigned pa_gate_writes;
static bool prep_overlap, lose_lock_on_enable;
static int gain_writes;
static unsigned reg_writes, beeps, cw_polls, beep_hook_calls;
void APP_ContactPoll(void) { cw_polls++; }   /* radio.c's weak call, during the CW waits */
static bool cw_beep(uint16_t hz, uint16_t ms) { (void)hz; (void)ms; beep_hook_calls++; return true; }
static bool front;                       /* the level follows the gain: rssi is the signal's, as with the usual gain */
static int gain_db(uint16_t r)           /* as the chip's gain bits are described, against 0x03BE */
{
	static const int S[] = { -28, -24, -19, 0 }, L[] = { -24, -19, -14, -9, -6, -4, -2, 0 }, M[] = { -8, -6, -3, 0 }, P[] = { -33, -27, -21, -15, -9, -6, -3, 0 };
	return S[r >> 8 & 3] + L[r >> 5 & 7] + M[r >> 3 & 3] + P[r & 7] + 7;
}
static int level(void) { return rssi + 2 * gain_db(regs[0x13]); }
uint16_t BK4819_GetRSSI(void) { return front ? (uint16_t)(level() < 0 ? 0 : level() > 511 ? 511 : level()) : rssi; }
uint16_t BK4819_GetVoiceLevel(void) { return 0; }
static uint16_t reg78;
/* the chip's squelch as REG_0C bit 1: opens at REG_78's high byte, closes below its low byte */
static bool chip_sq;
static bool noise;                       /* loud, but the chip's squelch hears no signal */
bool BK4819_SquelchOpen(void)
{
	if (noise)
		return chip_sq = false;
	if (chip_sq ? rssi < (reg78 & 0xFFu) : rssi >= (reg78 >> 8))
		chip_sq = !chip_sq;
	return chip_sq;
}
void BK4819_WriteRegister(uint8_t r, uint16_t v)
{
	if (r == BK4819_REG_30) {
		uint16_t pll_cal = BK4819_REG30_PLL_VCO | BK4819_REG30_VCO_CAL;
		bool enabling_tx = v == (BK4819_REG30_TX_ON & ~BK4819_REG30_PA_GAIN) && regs[r] == pll_cal;

		if (v & BK4819_REG30_PA_GAIN)
			pa_gate_writes++;
		if (v == BK4819_REG30_PLL_VCO)
			pll_power_at = raw_clock;
		if (v == pll_cal)
			pll_cal_at = raw_clock;
		if (enabling_tx) {
			pll_enable_at = raw_clock;
			if (lose_lock_on_enable)
				regs[BK4819_REG_0C] = 0;
		}
		if (v == BK4819_REG30_PLL_VCO || v == pll_cal || enabling_tx) {
			prep_overlap |= (reg36 != 0x7F || !test_pins[PIN_RX_FRONT] ||
			                 !(reg33 & BK4819_GPIO_RX_UHF) || (reg33 & (BK4819_GPIO_TX_VHF | BK4819_GPIO_TX_UHF)));
		}
	}
	if (r == 0x78)
		reg78 = v;
	gain_writes += r == 0x13;
	reg_writes++;
	regs[r & 127] = v;
}
void EXTFLASH_Read(uint32_t addr, uint8_t *buf, uint32_t len) { (void)addr; while (len--) *buf++ = 0xFF; }
int EXTFLASH_Erase4K(uint32_t addr) { (void)addr; return -1; }
int EXTFLASH_Program(uint32_t addr, const uint8_t *buf, uint32_t len) { (void)addr; (void)buf; (void)len; return -1; }
uint32_t tuned_freq;
void BK4819_SetFrequency(uint32_t f) { tuned_freq = f; }
void BK4819_SetFilterBandwidth(bool n) { (void)n; }
void BK4819_SetVolume(uint8_t v) { (void)v; }
void BK4819_SetGpio(uint8_t m, bool on) { reg33 = (uint16_t)(on ? (reg33 | m) : (reg33 & ~m)); }
void BK4819_SetPa(uint8_t bias, uint8_t gain) { reg36 = bias ? (uint16_t)(bias << 8 | gain) : 0x7F; }
static uint16_t css_tenths, css_heard_mask;
static uint32_t css_word;
static int css_mode;     /* 0 off, 1 CTCSS, 2 DCS N, 3 DCS I */
void BK4819_SetCtcss(uint16_t t, uint8_t l) { (void)l; css_mode = 1; css_tenths = t; }
void BK4819_SetDcs(uint32_t w, bool inv, uint8_t l) { (void)l; css_mode = inv ? 3 : 2; css_word = w; }
void BK4819_CssOff(void) { css_mode = 0; }
void BK4819_RxBand(uint32_t f) { (void)f; }
static int dtmf_on, dtmf_code = -1;
void BK4819_DtmfRxOn(void) { dtmf_on = 1; }
void BK4819_DtmfRxOff(void) { dtmf_on = 0; }
int BK4819_DtmfTake(void) { int c = dtmf_code; dtmf_code = -1; return c; }
bool BK4819_CssHeard(BK4819_Tone_t k) { return (css_heard_mask >> k) & 1u; }
void BK4819_RxOn(void) { reg30 = 0xBFF1; }
void BK4819_Sleep(void) { reg30 = 0; }
void SYSTEM_DelayUs(uint32_t us) { (void)us; }
void SYSTEM_WaitUs(uint32_t us) { (void)us; }
uint16_t BK4819_ReadRegister(uint8_t r) { return r == 0x63 ? 0 : regs[r & 127]; }
void BK4819_TxOn(void) { reg30 = 0xC1FE; }
void BK4819_TxPrepare(bool pll_only)
{
	BK4819_WriteRegister(BK4819_REG_30, pll_only ? BK4819_REG30_PLL_VCO : BK4819_REG30_TX_ON & ~BK4819_REG30_PA_GAIN);
}
void BK4819_TxMute(bool on) { (void)on; }
static uint8_t mic_gain = 0xFF;
void BK4819_SetMicGain(uint8_t g) { mic_gain = g; }
void BK4819_SetAF(BK4819_AF_t a) { af = a; }
bool BK4819_FskRxActive(void) { return false; }
/* radio/fsktx.c's: RADIO_SendFfsk is linked, never called in the CW chain */
bool FSKTX_Send(const uint8_t *f, unsigned n, unsigned pre, uint8_t o) { (void)f; (void)n; (void)pre; (void)o; return false; }
void FSKTX_Refused(void) {}
/* tones sent while transmitting: the pairs written, in order */
static int tx_tones_on, tx_mon, tx_log_n;
static uint16_t tx_w1, tx_w2, tx_log[8][2];
static uint32_t delay_ms;
uint16_t BK4819_ToneWord(uint16_t hz) { return (uint16_t)(((uint32_t)hz * 1032444u + 50000u) / 100000u); }
void BK4819_TxTonesOn(bool dual) { tx_tones_on = dual ? 2 : 1; }
void BK4819_TxTonePair(uint16_t a, uint16_t b)
{
	tx_w1 = a; tx_w2 = b;
	if (tx_log_n < 8) { tx_log[tx_log_n][0] = a; tx_log[tx_log_n][1] = b; tx_log_n++; }
}
void BK4819_TxTonesOff(void) { tx_tones_on = 0; tx_w1 = tx_w2 = 0; }
void BK4819_TxMonitor(bool on) { tx_mon = on; reg30 = on ? 0xC3FA : 0xC1FE; }
void SYSTEM_DelayMs(uint32_t ms) { delay_ms += ms; }
static uint32_t raw_step = 50u;
static bool     clock_frozen;
static uint32_t tps = 375000u;
uint32_t SYSTEM_Raw(void) { return clock_frozen ? raw_clock : (raw_clock += raw_step); }   /* RADIO_SendAfsk and CW wait on it */
uint32_t SYSTEM_TicksPerSec(void) { return tps; }
void SYSTEM_WatchdogClear(void) {}
static int tail_mode = -1;     /* -1 none, 0 55 Hz, 1 DCS */
void BK4819_TailTone(bool dcs, uint8_t level) { (void)level; tail_mode = dcs; }
void BK4819_Beep(uint16_t hz) { if (hz) { reg30 = 0x0302; beeps++; } }
void IO_Init(void) {}
void IO_Amp(uint8_t who, bool on) { (void)who; amp = on; }
void IO_LedRx(bool on) { led_rx = on; }
void IO_LedTx(bool on) { led_tx = on; }

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static void at(uint32_t f) { gVfo.freq = f; RADIO_Apply(); }
static void ticks(int n) { while (n--) RADIO_Tick(); }

/* A made-up calibration with the shape of a real one (no radio's own data is kept in the repo). */
static uint8_t cal[CALIB_LEN];
static void make_cal(void)
{
	memset(cal, 0xFF, sizeof cal);
	for (int i = 0; i < 16; i++) {
		cal[0x000 + i] = 0xD2; cal[0x010 + i] = 0xD7; cal[0x020 + i] = 0x82; cal[0x030 + i] = 0;   /* High */
		cal[0x080 + i] = 0x96; cal[0x090 + i] = 0x95; cal[0x0A0 + i] = 0x96; cal[0x0B0 + i] = 0;   /* Low */
		cal[0x040 + i] = 0x91; cal[0x050 + i] = 0x82; cal[0x060 + i] = 0x64; cal[0x070 + i] = 0;   /* level 2 */
		cal[0x0E0 + i] = (uint8_t)(0x13 + i);   /* UHF squelch offsets */
		cal[0x0F0 + i] = (uint8_t)i;            /* VHF */
		cal[0x100 + i] = 0x1E;
		cal[0x110 + i] = 0x1E;
	}
	for (int l = 0; l < 10; l++) {
		cal[0xC0 + l] = l ? (uint8_t)(0x69 + l) : 0;
		cal[0xD0 + l] = l ? (uint8_t)(0x68 + l) : 0;
	}
}

/* The app side of app/rf.c, absent from radio_host.c: the guard's gates, which this test holds open, and the app's
 * own transmission refusal. */
static bool s_allowed = true;
bool MODULES_RfAllowed(const AppDef_t *def) { return s_allowed && def != 0; }
bool PROGRAM_Busy(void) { return false; }
bool UPD_Busy(void) { return false; }
bool REMSET_Busy(void) { return false; }
bool IO_Conflicting(void) { return false; }
AppTxRefusal_t APP_TxRefusal(void) { return APP_TX_OK; }
uint32_t gAppsUptimeMs;          /* app/rf.c's deadline and series */

static int app_a;

int main(void)
{
	uint8_t h;
	uint16_t bias;
	bool isolated = gVariantKind == SYS_KIND_NRFB;

	RADIO_Init();
	make_cal();
	raw_step = 1u;                  /* the ramp's waits poll the timer's count */
	CALIB_Set(cal);
	at(14404000u);
	gVfo.power = POWER_LOW;
	gVfo.tx_freq = 14549000u;
	gVfo.rx_only = false;
	gVfo.mod = MOD_FM;
	gVfo.squelch = 0;
	rssi = 60;
	ticks(20);
	bias = (uint16_t)(CALIB_PaBias(14552000u, POWER_LOW) << 8 | CALIB_PaGain(POWER_LOW));
	regs[BK4819_REG_0C] = isolated ? 1u << 9 : 0;

	RF_Open(&app_a);
	CHECK(RF_Overlay(RF_OVERLAY_USB) && tuned_freq == 14404070u && amp,
	      "chain: idle CW receives on the selected RX frequency with squelch open");
	CHECK(af == BK4819_AF_BB2 && gVfo.mod == MOD_FM,
	      "chain: the CW overlay selects beat audio even on an FM VFO (AF %d)", af);
	h = RF_Request(14552000u, 0, RF_MODE_CW, 5000u);
	CHECK(h != 0 && !strcmp(RF_Why(), "OK"), "chain: the RF layer grants CW on the calibrated channel");
	CHECK(RF_Prepare(h) && RADIO_State() == RADIO_TX && !(regs[0x30] & BK4819_REG30_PA_GAIN),
	      "chain: prepared through both layers, the PA still off");
	if (isolated) {
		CHECK(!prep_overlap && pll_cal_at - pll_power_at >= tps / 1000u &&
		      pll_enable_at - pll_cal_at >= 4u * tps / 1000u && raw_clock - pll_enable_at >= 3u * tps / 1000u,
		      "chain: NRFB calibrates and settles before selecting TX, both paths and the PA off");
	}
	CHECK(tuned_freq == 14552000u && gVfo.freq == 14404000u, "chain: TX tunes the split without changing RX");
	beep_hook_calls = 0;
	gRadioBeepHook = cw_beep;
	CHECK(RF_Sidetone(700, 20) && beep_hook_calls == 1,
	      "chain: the sidetone before the mark reaches the MCU's DAC");
	gRadioBeepHook = 0;
	CHECK(RF_Key(h, true) && (regs[0x30] & BK4819_REG30_PA_GAIN) && regs[0x36] == bias,
	      "chain: the mark opens the PA gate and ramps the bias to the calibrated value (REG_36 %04X)", regs[0x36]);
	CHECK(RF_Key(h, false) && !(regs[0x30] & BK4819_REG30_PA_GAIN) && reg36 == 0x7F,
	      "chain: the mark ends with the PA off and the bias back to 0x7F (REG_36 %04X)", reg36);
	CHECK(tuned_freq == 14404070u && amp, "chain: the gap returns to the original RX frequency with its beat offset");
	CHECK(af == BK4819_AF_BB2, "chain: the beat audio returns between marks (AF %d)", af);
	CHECK(RF_Prepare(h) && RF_Key(h, true),
	      "chain: the next mark is prepared in the gap and keyed");
	RF_Release(h);
	CHECK(!RADIO_CwActive() && RADIO_State() != RADIO_TX && !(regs[0x30] & BK4819_REG30_PA_GAIN) && reg36 == 0x7F,
	      "chain: the release ends the core's session, the PA off (active %d, state %d, why %s, REG_36 %04X)",
	      RADIO_CwActive(), (int)RADIO_State(), RF_Why(), reg36);
	CHECK(gVfo.freq == 14404000u && gVfo.tx_freq == 14549000u && tuned_freq == 14404000u,
	      "chain: release restores both frequencies and the ordinary receiver");
	ticks(20);
	CHECK(af == BK4819_AF_FM && amp, "chain: release restores FM audio");

	CHECK(RF_Overlay(RF_OVERLAY_USB), "chain: reopen the overlay for a failed prepare");
	h = RF_Request(14552000u, 0, RF_MODE_CW, 5000u);
	clock_frozen = true;
	CHECK(h && !RF_Prepare(h) && !RADIO_CwActive() && !(regs[0x30] & BK4819_REG30_PA_GAIN) &&
	      gVfo.tx_freq == 14549000u && tuned_freq == 14404070u && af == BK4819_AF_BB2 && amp,
	      "chain: a failed prepare restores the split and CW receive with the PA off");
	clock_frozen = false;
	CHECK(RF_Prepare(h), "chain: a new prepare can retry on the same handle");
	RF_Release(h);

	if (isolated) {
		unsigned gates = pa_gate_writes;
		CHECK(RF_Overlay(RF_OVERLAY_USB), "chain: reopen the overlay for a PLL fault");
		h = RF_Request(14552000u, 0, RF_MODE_CW, 5000u);
		regs[BK4819_REG_0C] = 0;
		CHECK(h && !RF_Prepare(h) && !strcmp(RF_Why(), "CW PLL UNLOCKED") && pa_gate_writes == gates &&
		      tuned_freq == 14404070u && RADIO_State() == RADIO_RX_OPEN && reg36 == 0x7F,
		      "chain: an unlocked calibration reports why and restores CW receive");
		regs[BK4819_REG_0C] = 1u << 9;
		lose_lock_on_enable = true;
		CHECK(!RF_Prepare(h) && !strcmp(RF_Why(), "CW PLL UNLOCKED") && pa_gate_writes == gates &&
		      !(reg33 & (BK4819_GPIO_TX_VHF | BK4819_GPIO_TX_UHF)),
		      "chain: lock is checked again after enabling the PA-off TX state");
		lose_lock_on_enable = false;
		regs[BK4819_REG_0C] = 1u << 9;
		CHECK(RF_Prepare(h), "chain: lock recovered before a key request");
		regs[BK4819_REG_0C] = 0;
		CHECK(!RF_Key(h, true) && !strcmp(RF_Why(), "CW PLL UNLOCKED") && pa_gate_writes == gates &&
		      gVfo.tx_freq == 14549000u,
		      "chain: loss after preparation prevents the first PA gate write");
		regs[BK4819_REG_0C] = 1u << 9;
		h = RF_Request(14552000u, 0, RF_MODE_CW, 5000u);
		CHECK(h && RF_Prepare(h) && RF_Key(h, true), "chain: a later locked mark can start");
		regs[BK4819_REG_0C] = 0;
		RF_Tick();
		CHECK(!strcmp(RF_Why(), "CW PLL UNLOCKED") && !RADIO_CwActive() &&
		      !(regs[0x30] & BK4819_REG30_PA_GAIN) && reg36 == 0x7F && gVfo.tx_freq == 14549000u,
		      "chain: loss while keyed ends the mark with PA off and restores RX");
	}

	/* The core's own refusal text reaches the app: an erased calibration endpoint, the p3 build's message. */
	{
		uint8_t saved = cal[0x080 + 0x10 + 5];
		cal[0x080 + 0x10 + 5] = 0xFF;
		CALIB_Set(cal);
		CHECK(!RF_Request(14552000u, 0, RF_MODE_CW, 5000u) && !strcmp(RF_Why(), "NO CW: CALIB FF"),
		      "chain: the core's refusal detail is what the app shows (%s)", RF_Why());
		cal[0x080 + 0x10 + 5] = saved;
		CALIB_Set(cal);
	}

	printf(fails ? "cw_chain_host: %d FAILED\n" : "cw_chain_host: all passed\n", fails);
	return fails != 0;
}
