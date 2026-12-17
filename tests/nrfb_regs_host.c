/* The BK4819 register values of each kind of radio, on the PC: the real src/driver/bk4819.c, src/store/calib.c and the
 * kind's variant file (src/variant/nrf.c, or nrfb.c with -DKIND_NRFB) drive a model of the chip's serial bus
 * (tests/nrfb_regs_host.py builds it twice).
 *   - NRFB: the registers hold stock V0.04's values at the end of the start-up (docs/RE-NOTES.md, "NRFB radios set up
 *     as stock");
 *   - NRF: every write is the one the code made before NRFB was set up like stock. The golden hash is over the
 *     sequence of writes (register and value, in order) of the scripted run, taken on the commit before. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "driver/bk4819.h"
#include "store/calib.h"
#include "variant.h"
#include "board.h"

#define NRF_WRITES 77u
#define NRF_HASH   0xF2EF6CFCu
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

/* ---- the chip: registers behind the bit-banged bus of bk4819.c (16-bit words, MSB first, SCN low = selected) */
static bool pin[256];
static uint16_t regs[128];
static unsigned nwrites;
static uint32_t hash = 2166136261u;      /* FNV-1a over (register, value) of every write */
static uint8_t wlog_reg[64];             /* the writes since wlog_n was last set to 0, in order */
static uint16_t wlog_val[64];
static unsigned wlog_n;
static int edges, rd_bit;
static uint8_t cmd;
static uint16_t shift;
static bool sdata_in;
static uint16_t chip_id = 0x4819;        /* what REG_00 reads: the chip's version; writes to it are the soft reset only */

static void clock_rise(void)
{
	if (pin[PIN_BK4819_SCN])
		return;
	edges++;
	if (edges <= 8) {
		cmd = (uint8_t)(cmd << 1 | pin[PIN_BK4819_SDATA]);
	} else if (cmd & 0x80u) {
		if (edges == 9) rd_bit = 15;
		sdata_in = (((cmd & 0x7Fu) ? regs[cmd & 0x7Fu] : chip_id) >> rd_bit) & 1u;
		rd_bit--;
	} else {
		shift = (uint16_t)(shift << 1 | pin[PIN_BK4819_SDATA]);
	}
}

static void pin_set(uint8_t p, bool v)
{
	bool was = pin[p];

	pin[p] = v;
	if (p == PIN_BK4819_SCN && v && !was) {
		if (edges == 24 && !(cmd & 0x80u)) {
			uint8_t r = cmd & 0x7Fu;
			uint8_t b[4] = { r, (uint8_t)(shift >> 8), (uint8_t)shift, 0 };

			regs[r] = shift;
			nwrites++;
			if (wlog_n < sizeof wlog_reg) {
				wlog_reg[wlog_n] = r;
				wlog_val[wlog_n] = shift;
			}
			wlog_n++;
			for (int i = 0; i < 3; i++)
				hash = (hash ^ b[i]) * 16777619u;
		}
		edges = 0;
	}
	if (p == PIN_BK4819_SCN && !v && was) { edges = 0; shift = 0; cmd = 0; }
	if (p == PIN_BK4819_SCK && v && !was) clock_rise();
}

void GPIO_SetBit(uint8_t p)             { pin_set(p, true); }
void GPIO_ClearBit(uint8_t p)           { pin_set(p, false); }
void GPIO_Write(uint8_t p, bool on)     { pin_set(p, on); }
bool GPIO_CheckBit(uint8_t p)           { return p == PIN_BK4819_SDATA ? sdata_in : pin[p]; }
void GPIO_SetInput(uint8_t p)           { (void)p; }
void GPIO_SetOutput(uint8_t p)          { (void)p; }
void GPIO_SetPullUp(uint8_t p, bool on) { (void)p; (void)on; }
void GPIO_ConfigOutput(uint8_t p, bool v) { (void)p; (void)v; }
void GPIO_ConfigInput(uint8_t p, bool v) { (void)p; (void)v; }
void SYSTEM_DelayUs(uint32_t us)        { (void)us; }

/* ---- the scripted run the NRF golden hash covers: the start-up, then each set-up function this kind of radio has */
static void scenario(bool init_only)
{
	regs[0x40] = 0x9ABC;                 /* the chip's reset value: only the top 4 bits are kept */
	BK4819_Init();
	if (init_only)
		return;
	for (unsigned af = 0; af < 7; af++)
		BK4819_SetAF((BK4819_AF_t)af);
	BK4819_SetFilterBandwidth(true);
	BK4819_SetFilterBandwidth(false);
	BK4819_SetCtcss(885, 0x28);
	BK4819_SetCtcss(1318, 0x28);
	BK4819_SetDcs(0x763813u, false, 0x28);
	BK4819_SetDcs(0x763813u, true, 0x28);
	BK4819_CssOff();
	BK4819_DtmfRxOn();
	BK4819_TxTonesOn(true);
	BK4819_TxTonesOn(false);
	BK4819_Filters();                    /* NRF writes nothing here */
	BK4819_RxBand(14500000u);            /* nor here */
	BK4819_RxBand(43500000u);
}

/* Registers at the end of the start-up: { register, NRF, NRFB }. NRF is what the V0.27-derived code writes (0 = not
 * written); NRFB is stock V0.04's init (docs/RE-NOTES.md). 47 and 48 are left out: BK4819_SetAF and the volume
 * rewrite them. */
static const struct { uint8_t reg; uint16_t nrf, nrfb; } INIT[] = {
	{ 0x10, 0x007A, 0x0318 }, { 0x11, 0x027B, 0x033A }, { 0x12, 0x037B, 0x03DB }, { 0x13, 0x03BE, 0x03DE },
	{ 0x14, 0x0019, 0x0210 }, { 0x1F, 0x5454, 0x1657 }, { 0x28, 0x6B38, 0x0B40 }, { 0x2A, 0x4F18, 0x6600 },
	{ 0x3E, 0xA037, 0x94C6 }, { 0x49, 0x2A38, 0x2A32 }, { 0x4F, 0x3732, 0x2A28 }, { 0x7B, 0x8420, 0x73DC },
	{ 0x7D, 0xE952, 0xE912 },
	/* the same on both kinds' stock: */
	{ 0x37, 0, 0 /* the reg37 of the kind, below */ }, { 0x19, 0x1041, 0x1041 }, { 0x77, 0x88EF, 0x88EF },
	/* written by NRFB's extra pairs only */
	{ 0x17, 0, 0x7829 }, { 0x1C, 0, 0x0422 }, { 0x1D, 0, 0x2AAB }, { 0x1E, 0, 0x4C58 }, { 0x25, 0, 0x6DBA },
	{ 0x29, 0, 0xAA00 }, { 0x2C, 0, 0x0022 }, { 0x2F, 0, 0x9890 }, { 0x3A, 0, 0x9A7C }, { 0x46, 0, 0x6050 },
	{ 0x4C, 0, 0xE520 }, { 0x4D, 0, 0xA015 }, { 0x4E, 0, 0x5C10 }, { 0x53, 0, 0x2028 }, { 0x73, 0, 0x6681 },
	{ 0x7E, 0, 0x303E },
};

/* The calibration the radio read: the four filter-set bytes at 0xF21B-0xF21E, present or blank */
static void calib(const uint8_t sel[4], bool present)
{
	uint8_t t[CALIB_LEN];

	memset(t, 0, sizeof t);
	t[0] = present ? 0x00 : 0xFF;
	memcpy(t + 0x21B, sel, 4);
	CALIB_Set(t);
}

/* Stock V0.04's eight filter sets (A: REG_54/55 and 44/45, B: REG_75 and 74), measured in the emulator */
static const uint16_t SET_A[8][2] = {
	{ 0x9009, 0x31A9 }, { 0x8F90, 0x31F3 }, { 0x8F46, 0x31E7 }, { 0x8ED8, 0x3232 },
	{ 0x8D8F, 0x3359 }, { 0x91C1, 0x3040 }, { 0x920B, 0x3010 }, { 0x935A, 0x2EFF },
};
static const uint16_t SET_B[8] = { 0xF50B, 0xE61C, 0xDF22, 0xD42D, 0xCC35, 0xFA02, 0xFCFA, 0xFEF0 };

/* Start-up, the calibration read, the filter call (app.c's order), then everything else this file runs */
static void filters(const uint8_t sel[4], bool present)
{
	memset(regs, 0, sizeof regs);
	scenario(true);
	calib(sel, present);
	BK4819_Filters();
}

static bool same6(const uint16_t *a, const uint16_t *b)
{
	static const uint8_t R[6] = { 0x54, 0x55, 0x75, 0x44, 0x45, 0x74 };

	for (unsigned i = 0; i < 6; i++)
		if (a[R[i]] != b[R[i]])
			return false;
	return true;
}

static void check_filters(void)
{
	static const uint8_t R[6] = { 0x54, 0x55, 0x75, 0x44, 0x45, 0x74 };
	/* a byte selects with its low 3 bits: 0xF9 is set 1, 0x85 set 5, 0xFF set 7 */
	static const uint8_t odd[4] = { 0xF9, 0x03, 0x85, 0xFF };
	static const uint8_t zero[4] = { 0, 0, 0, 0 };
	uint16_t before[128];

#ifdef KIND_NRFB
	for (unsigned s = 0; s < 8; s++) {          /* every set, on each of the four bytes */
		const uint8_t all[4] = { (uint8_t)s, (uint8_t)s, (uint8_t)s, (uint8_t)s };

		filters(all, true);
		CHECK(regs[0x54] == SET_A[s][0] && regs[0x55] == SET_A[s][1] && regs[0x75] == SET_B[s] &&
		      regs[0x44] == SET_A[s][0] && regs[0x45] == SET_A[s][1] && regs[0x74] == SET_B[s],
		      "NRFB selector %u: 54/55 %04X/%04X 75 %04X 44/45 %04X/%04X 74 %04X", s, regs[0x54], regs[0x55],
		      regs[0x75], regs[0x44], regs[0x45], regs[0x74]);
	}
	filters(odd, true);                          /* each group has its own byte, and the high bits are ignored */
	CHECK(regs[0x54] == SET_A[1][0] && regs[0x55] == SET_A[1][1], "54/55 from 0xF21B & 7 = 1: %04X/%04X", regs[0x54],
	      regs[0x55]);
	CHECK(regs[0x75] == SET_B[3], "75 from 0xF21C & 7 = 3: %04X", regs[0x75]);
	CHECK(regs[0x44] == SET_A[5][0] && regs[0x45] == SET_A[5][1], "44/45 from 0xF21D & 7 = 5: %04X/%04X", regs[0x44],
	      regs[0x45]);
	CHECK(regs[0x74] == SET_B[7], "74 from 0xF21E & 7 = 7: %04X", regs[0x74]);
	/* the owner's three radios: all four bytes 0 */
	filters(zero, true);
	CHECK(regs[0x54] == 0x9009 && regs[0x55] == 0x31A9 && regs[0x75] == 0xF50B && regs[0x44] == 0x9009 &&
	      regs[0x45] == 0x31A9 && regs[0x74] == 0xF50B, "set 0: 54/44 9009, 55/45 31A9, 75/74 F50B");
	/* no calibration: stock reads 0xFF & 7 = 7 and so do we, blank or missing */
	filters(zero, false);
	for (unsigned i = 0; i < 6; i++)
		CHECK(regs[R[i]] == (i == 2 || i == 5 ? SET_B[7] : SET_A[7][i % 3]), "no calibration: REG_%02X = %04X, set 7", R[i],
		      regs[R[i]]);
	/* written once: nothing else this file runs touches them */
	filters(odd, true);
	memcpy(before, regs, sizeof before);
	BK4819_SetFrequency(14500000u);
	BK4819_SetFilterBandwidth(true);
	BK4819_SetAF(BK4819_AF_FM);
	BK4819_SetCtcss(885, 0x28);
	BK4819_SetDcs(0x763813u, false, 0x28);
	BK4819_CssOff();
	BK4819_DtmfRxOn();
	BK4819_TxTonesOn(true);
	CHECK(same6(before, regs), "the filter registers changed after the start-up");
#else
	/* NRF: no filter sets, the V0.27 constants of the common list stay, 44 45 74 are never written */
	filters(odd, true);
	CHECK(regs[0x54] == 0x91C1 && regs[0x55] == 0x3040 && regs[0x75] == 0xD42D && !regs[0x44] && !regs[0x45] &&
	      !regs[0x74], "NRF: 54 %04X 55 %04X 75 %04X 44 %04X 45 %04X 74 %04X", regs[0x54], regs[0x55], regs[0x75],
	      regs[0x44], regs[0x45], regs[0x74]);
	(void)R; (void)before; (void)zero; (void)same6; (void)SET_A; (void)SET_B;
#endif
}

/* The receive and transmit set-up: stock V0.04's values on NRFB (emulated, docs/RE-NOTES.md), V0.27's on NRF */
static void check_rxtx(void)
{
	static const struct { uint32_t f; uint16_t reg4f; } BAND[] = {   /* frequency in 10 Hz, stock V0.04's REG_4F */
		{ 1800000u, 0x2F2E }, { 12000000u, 0x2F2E }, { 12999999u, 0x2F2E }, { 13000000u, 0x2827 },
		{ 15000000u, 0x2827 }, { 17999999u, 0x2827 }, { 18000000u, 0x2F2E }, { 18500000u, 0x2F2E },
		{ 19999999u, 0x2F2E }, { 20000000u, 0x2827 }, { 25000000u, 0x2827 }, { 29999999u, 0x2827 },
		{ 30000000u, 0x2F2E }, { 35000000u, 0x2F2E }, { 39999999u, 0x2F2E }, { 40000000u, 0x2928 },
		{ 43500000u, 0x2928 }, { 130000000u, 0x2928 },
	};
	static const struct { uint16_t tenths, reg52; } CTCSS[] = {
		{ 670, 0x0049 }, { 700, 0x0049 }, { 701, 0x014A }, { 885, 0x014A }, { 1000, 0x014A }, { 1001, 0x01CC },
		{ 1318, 0x01CC }, { 1999, 0x01CC }, { 2000, 0x028F }, { 2541, 0x028F },
	};
#ifdef KIND_NRFB
	const bool b = true;
#else
	const bool b = false;
#endif

	memset(regs, 0, sizeof regs);
	scenario(true);

	/* REG_4F at each receive set-up, by band */
	for (unsigned i = 0; i < sizeof BAND / sizeof BAND[0]; i++) {
		regs[0x4F] = 0x3732;
		BK4819_RxBand(BAND[i].f);
		CHECK(regs[0x4F] == (b ? BAND[i].reg4f : 0x3732), "%s REG_4F at %u (10 Hz) = %04X, wanted %04X", b ? "NRFB" : "NRF",
		      BAND[i].f, regs[0x4F], b ? BAND[i].reg4f : 0x3732);
	}
	/* REG_47 = base | type << 8 */
	for (unsigned af = 0; af < 7; af++) {
		BK4819_SetAF((BK4819_AF_t)af);
		CHECK(regs[0x47] == (uint16_t)((b ? 0x6042u : 0x6040u) | af << 8), "REG_47 for type %u = %04X", af, regs[0x47]);
	}
	/* REG_43: narrow differs, wide is the same */
	BK4819_SetFilterBandwidth(true);
	CHECK(regs[0x43] == (b ? 0x4008 : 0x4048), "REG_43 narrow = %04X", regs[0x43]);
	BK4819_SetFilterBandwidth(false);
	CHECK(regs[0x43] == 0x3028, "REG_43 wide = %04X", regs[0x43]);
	/* REG_52 from the CTCSS tone (NRF: always 0x0292), REG_25 with a tone (NRFB only) */
	for (unsigned i = 0; i < sizeof CTCSS / sizeof CTCSS[0]; i++) {
		regs[0x25] = 0x6DBA;
		BK4819_SetCtcss(CTCSS[i].tenths, 0x28);
		CHECK(regs[0x52] == (b ? CTCSS[i].reg52 : 0x0292), "CTCSS %u.%u Hz: REG_52 = %04X", CTCSS[i].tenths / 10,
		      CTCSS[i].tenths % 10, regs[0x52]);
		CHECK(regs[0x25] == (b ? 0xE1BA : 0x6DBA), "CTCSS: REG_25 = %04X", regs[0x25]);
		CHECK(regs[0x51] == 0x9028, "CTCSS: REG_51 = %04X", regs[0x51]);
	}
	/* REG_51 for a DCS code: the polarity bits are the other way round on NRFB; REG_52 is left, REG_25 as a tone */
	regs[0x52] = 0x1234;
	regs[0x25] = 0x6DBA;
	BK4819_SetDcs(0x763813u, false, 0x28);
	CHECK(regs[0x51] == (b ? 0xA028 : 0x8028), "DCS normal: REG_51 = %04X", regs[0x51]);
	CHECK(regs[0x25] == (b ? 0xE1BA : 0x6DBA) && regs[0x52] == 0x1234, "DCS: REG_25 = %04X REG_52 = %04X", regs[0x25],
	      regs[0x52]);
	BK4819_SetDcs(0x763813u, true, 0x28);
	CHECK(regs[0x51] == (b ? 0x8028 : 0xA028), "DCS inverted: REG_51 = %04X", regs[0x51]);
	/* no tone: REG_51 off; NRFB also REG_25 and REG_52 as stock sets them with none */
	regs[0x52] = 0x1234;
	regs[0x25] = 0x6DBA;
	BK4819_CssOff();
	CHECK(regs[0x51] == 0, "no tone: REG_51 = %04X", regs[0x51]);
	CHECK(regs[0x25] == (b ? 0xADA0 : 0x6DBA) && regs[0x52] == (b ? 0x0049 : 0x1234),
	      "no tone: REG_25 = %04X REG_52 = %04X",
	      regs[0x25], regs[0x52]);
	/* REG_24: the DTMF decoder on receive, the tones sent on transmit */
	BK4819_DtmfRxOn();
	CHECK(regs[0x24] == (b ? 0x87FF : 0x8A7F), "DTMF receive: REG_24 = %04X", regs[0x24]);
	BK4819_TxTonesOn(true);
	CHECK(regs[0x24] == (b ? 0x87DF : 0x8A7F), "DTMF transmit: REG_24 = %04X", regs[0x24]);
	/* REG_52 when transmit starts, after the transmit tone's set-up (radio.c: css_set, then BK4819_TxOn): NRF writes
	 * 0x028F; NRFB keeps the tone's value for CTCSS and writes 0 for a DCS code, as stock V0.04 and V0.27 */
	for (unsigned i = 0; i < sizeof CTCSS / sizeof CTCSS[0]; i++) {
		BK4819_SetCtcss(CTCSS[i].tenths, 0x28);
		BK4819_TxOn();
		CHECK(regs[0x52] == (b ? CTCSS[i].reg52 : 0x028F), "transmit start, CTCSS %u.%u Hz: REG_52 = %04X",
		      CTCSS[i].tenths / 10, CTCSS[i].tenths % 10, regs[0x52]);
	}
	BK4819_SetDcs(0x763813u, false, 0x28);
	BK4819_TxOn();
	CHECK(regs[0x52] == (b ? 0x0000 : 0x028F), "transmit start, DCS normal: REG_52 = %04X", regs[0x52]);
	BK4819_SetCtcss(885, 0x28);
	BK4819_SetDcs(0x763813u, true, 0x28);
	BK4819_TxPrepare(false);
	CHECK(regs[0x52] == (b ? 0x0000 : 0x028F), "transmit prepare, DCS inverted: REG_52 = %04X", regs[0x52]);
	BK4819_CssOff();
	BK4819_TxOn();
	CHECK(regs[0x52] == (b ? 0x0049 : 0x028F), "transmit start, no tone: REG_52 = %04X", regs[0x52]);
	BK4819_SetCtcss(885, 0x28);
	BK4819_TxOn();
	CHECK(regs[0x52] == (b ? 0x014A : 0x028F), "transmit start after a DCS code, CTCSS: REG_52 = %04X", regs[0x52]);
}

/* The two versions of the RF chip (REG_00 reads 0x4819 or 0x4829): REG_73 ends at 0x4682 on the 0x4829 whatever the kind
 * of radio, and on any other chip it is what the kind wrote before (never written on NRF, 0x6681 from NRFB's list) */
static void check_chip(void)
{
	static const struct { uint16_t id; bool afc; } CHIP[] = { { 0x4819, false }, { 0x4829, true }, { 0x0000, false } };
#ifdef KIND_NRFB
	const uint16_t other = 0x6681;
#else
	const uint16_t other = 0;
#endif

	for (unsigned i = 0; i < sizeof CHIP / sizeof CHIP[0]; i++) {
		const uint16_t want = CHIP[i].afc ? 0x4682 : other;

		chip_id = CHIP[i].id;
		memset(regs, 0, sizeof regs);
		scenario(true);
		CHECK(regs[0x73] == want, "chip %04X: REG_73 = %04X, wanted %04X", CHIP[i].id, regs[0x73], want);
		/* the rest of the start-up does not depend on the chip */
		CHECK(regs[0x40] == (uint16_t)(0x9000u | gVariantRf.reg40) && regs[0x37] == gVariant.reg37,
		      "chip %04X: REG_40 %04X REG_37 %04X", CHIP[i].id, regs[0x40], regs[0x37]);
		/* the later set-up calls leave it */
		BK4819_SetAF(BK4819_AF_FM);
		BK4819_SetFilterBandwidth(true);
		BK4819_SetFrequency(14500000u);
		BK4819_TxOn();
		BK4819_RxBand(14500000u);
		BK4819_Filters();
		CHECK(regs[0x73] == want, "chip %04X: REG_73 after set-up = %04X", CHIP[i].id, regs[0x73]);
	}
	chip_id = 0x4819;
}

/* The tone heard locally while transmitting (DTMF with SIDETONE on, roger beep, RADIO_TxPitch, RADIO_SendAfsk): REG_30
 * straight to 0xC3FA (AF DAC in, mic out) and back to 0xC1FE, AF out and back to mute, and REG_48 left as it was: stock's
 * REG_30 = 0 first and REG_48 = 0xB8A2 left a silent carrier on an NRFB V0.05 radio (docs/RE-NOTES.md, "Tones sent
 * while transmitting"). */
static void check_monitor(void)
{
#ifdef KIND_NRFB
	const uint16_t af = 0x6042;
#else
	const uint16_t af = 0x6040;
#endif

	CHECK(BK4819_REG30_TX_TONE == 0xC3FAu, "BK4819_REG30_TX_TONE = %04X, wanted C3FA", (unsigned)BK4819_REG30_TX_TONE);
	memset(regs, 0, sizeof regs);
	scenario(true);
	for (int on = 1; on >= 0; on--) {
		unsigned n30 = 0;
		uint16_t v30 = 0;

		regs[0x30] = on ? 0xC1FE : 0xC3FA;
		regs[0x48] = 0xB3AF;                 /* the volume setting's value, as receive left it */
		wlog_n = 0;
		BK4819_TxMonitor(on);
		CHECK(wlog_n <= sizeof wlog_reg, "monitor %s: %u writes", on ? "on" : "off", wlog_n);
		for (unsigned i = 0; i < wlog_n && i < sizeof wlog_reg; i++) {
			CHECK(wlog_reg[i] != 0x48, "monitor %s: REG_48 written (%04X)", on ? "on" : "off", wlog_val[i]);
			CHECK(wlog_reg[i] == 0x30 || wlog_reg[i] == 0x47 || wlog_reg[i] == 0x48, "monitor %s: other register REG_%02X "
			      "written (%04X)", on ? "on" : "off", wlog_reg[i], wlog_val[i]);
			if (wlog_reg[i] == 0x30) {
				n30++;
				v30 = wlog_val[i];
			}
		}
		CHECK(n30 == 1 && v30 == (on ? 0xC3FA : 0xC1FE), "monitor %s: %u REG_30 writes, the last %04X", on ? "on" : "off",
		      n30, v30);
		CHECK(regs[0x47] == (uint16_t)(af | (on ? 0x100u : 0u)), "monitor %s: REG_47 = %04X", on ? "on" : "off",
		      regs[0x47]);
		CHECK(regs[0x48] == 0xB3AF, "monitor %s: REG_48 = %04X", on ? "on" : "off", regs[0x48]);
	}
}

int main(void)
{
	scenario(true);
#ifdef KIND_NRFB
	for (unsigned i = 0; i < sizeof INIT / sizeof INIT[0]; i++) {
		uint16_t want = INIT[i].reg == 0x37 ? gVariant.reg37 : INIT[i].nrfb;

		CHECK(regs[INIT[i].reg] == want, "NRFB REG_%02X = %04X, stock V0.04 %04X", INIT[i].reg, regs[INIT[i].reg], want);
	}
	CHECK(regs[0x40] == 0x950A, "NRFB REG_40 = %04X, wanted 950A (top 4 bits kept)", regs[0x40]);
#else
	for (unsigned i = 0; i < sizeof INIT / sizeof INIT[0]; i++) {
		uint16_t want = INIT[i].reg == 0x37 ? gVariant.reg37 : INIT[i].nrf;

		CHECK(regs[INIT[i].reg] == want, "NRF REG_%02X = %04X, wanted %04X", INIT[i].reg, regs[INIT[i].reg], want);
	}
	CHECK(regs[0x40] == 0x94D2, "NRF REG_40 = %04X, wanted 94D2", regs[0x40]);
#endif
	check_filters();
	check_rxtx();
	check_chip();
	check_monitor();
	/* the whole script: NRF writes what it wrote before NRFB was set up like stock */
	memset(regs, 0, sizeof regs);
	nwrites = 0;
	hash = 2166136261u;
	scenario(false);
#ifdef PRINT_HASH
	printf("writes %u hash %08X\n", nwrites, hash);
#endif
#ifndef KIND_NRFB
	CHECK(nwrites == NRF_WRITES && hash == NRF_HASH, "NRF: %u writes, hash %08X; before NRFB was changed %u, %08X",
	      nwrites, hash, NRF_WRITES, NRF_HASH);
#endif
	if (!fails) printf("nrfb_regs_host: all passed\n");
	return fails != 0;
}
