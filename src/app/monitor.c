/* Open-UV5R-Mini: the remote-control monitor on the cable. See app/monitor.h. */
#include "app/program.h"
#include "app/monitor.h"
#include "app/audiolink.h"
#if MON_ENABLE
#include "app/version.h"
#include "app/updater.h"
#include "app/remset.h"
#include "bt/bt.h"
#include "driver/bk4819.h"
#include "driver/uart.h"
#include "platform/jl_sdk/bt_le.h"
#if DEBUGGING
#include "driver/wire.h"
#include "radio/fskrx.h"
#endif

bool (*gMonApp)(const char *args);

typedef struct { char line[200]; uint8_t n; } Link_t;
static Link_t  s_cable, s_bt;
static const char *s_why;                 /* what a refused command answers, if it says */
static bool    s_on_bt;                  /* the command being run came over Bluetooth: its replies go back there */
static bool    s_events = true;
static uint32_t s_pic_ms;                /* when !pic last came */
uint8_t        gMonBt;
static uint8_t  s_stream;                /* the picture goes out by itself (!pic s): 1 cable, 2 Bluetooth */
static uint8_t  s_audio;                 /* the sound (app/audiolink.h) asked for by !audio 1: 1 cable, 2 Bluetooth */
static uint8_t  s_seq;
static char     s_out[132];              /* its line on the way out */
static uint8_t  s_out_n, s_out_i;
/* the sound by cable: up to 4 lines in one go (the UART takes one chunk a tick; one line a tick was a quarter of the sound
 * with a DMR app decoding, Sean 2026-12-03) */
#define PACK_LINES 4u
static char     s_pack[PACK_LINES * (AUDIO_LINE + 2u) + 1u] __attribute__((section(".ram2.monpack")));
static uint16_t s_pack_n;

/* where a streamed line goes: the sound's way (the page's, or Bluetooth when the AUDIO LINK app turned it on), else the picture's */
static uint8_t way(void) { return AUDIO_On() ? (s_audio ? s_audio : 2u) : s_stream; }

/* the LCD text shadow: 21 columns of 6 px, 32 rows of 4 px */
#define SH_COLS 21u
#define SH_ROWS 32u
static char s_shadow[SH_ROWS][SH_COLS];

void MON_Char(char c, uint8_t x, uint8_t y, uint8_t scale)
{
	unsigned col = x / 6u, row = (y + 2u) / 4u;
	if (c >= 'a' && c <= 'z')
		c = (char)(c - 32);
	if (col < SH_COLS && row < SH_ROWS) {
		/* the character covers 8 * scale pixel rows: older text there (drawn on another row grid) is gone */
		for (unsigned r = y / 4u; r < (y + 8u * scale + 3u) / 4u && r < SH_ROWS; r++)
			for (unsigned k = 0; k < scale && col + k < SH_COLS; k++)
				s_shadow[r][col + k] = 0;
		s_shadow[row][col] = c == ' ' ? 0 : c;
	}
}

void MON_Clear(uint8_t x, uint8_t y, uint8_t w, uint8_t h)
{
	unsigned c0 = (x + 3u) / 6u, c1 = (x + w + 3u) / 6u, r0 = (y + 2u) / 4u, r1 = (y + h + 2u) / 4u;
	for (unsigned r = r0; r < r1 && r < SH_ROWS; r++)
		for (unsigned c = c0; c < c1 && c < SH_COLS; c++)
			s_shadow[r][c] = 0;
}

bool MON_OnBt(void) { return s_on_bt; }

void MON_Line(const char *s)
{
	unsigned n = 0;
	while (s[n])
		n++;
	if (s_out_i < s_out_n && way() == (s_on_bt ? 2u : 1u)) {   /* not into the middle of the picture's or the sound's line */
		const uint8_t *p = (const uint8_t *)s_out + s_out_i;
		uint8_t k = (uint8_t)(s_out_n - s_out_i);
		s_out_i = s_out_n;
		if (s_on_bt)
			(void)BT_Send(p, k);
		else
			UART_Send(p, k);
	}
	if (s_on_bt) {                       /* the line's end in the last packet, not in one of its own */
		uint8_t t[22];
		unsigned whole = n - n % 20u, k = 0;
		if (whole)
			(void)BT_Send((const uint8_t *)s, (uint16_t)whole);
		while (whole + k < n) {
			t[k] = (uint8_t)s[whole + k];
			k++;
		}
		t[k++] = '\r';
		t[k++] = '\n';
		(void)BT_Send(t, (uint16_t)k);
		return;
	}
	UART_Send((const uint8_t *)s, n);
	UART_Send((const uint8_t *)"\r\n", 2);
}

void MON_Event(const char *kind, const char *text)
{
	char b[200];
	unsigned n = 0;
	if (!s_events)
		return;
	b[n++] = '#';
	while (*kind && n < 20u)
		b[n++] = *kind++;
	b[n++] = ' ';
	while (*text && n < sizeof b - 1u)
		b[n++] = *text++;
	b[n] = 0;
	MON_Line(b);
}

/* ------------------------------------------------------------------ parsing and printing */
static const char *skip(const char *s) { while (*s == ' ') s++; return s; }

static bool hex(const char **s, uint32_t *v)
{
	const char *p = skip(*s);
	uint32_t x = 0;
	unsigned n = 0;
	if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))
		p += 2;
	for (;; p++, n++) {
		char c = *p;
		if (c >= '0' && c <= '9') x = x << 4 | (uint32_t)(c - '0');
		else if (c >= 'a' && c <= 'f') x = x << 4 | (uint32_t)(c - 'a' + 10);
		else if (c >= 'A' && c <= 'F') x = x << 4 | (uint32_t)(c - 'A' + 10);
		else break;
	}
	*s = p;
	*v = x;
	return n > 0;
}

static bool dec(const char **s, uint32_t *v)
{
	const char *p = skip(*s);
	uint32_t x = 0;
	unsigned n = 0;
	for (; *p >= '0' && *p <= '9'; p++, n++)
		x = x * 10u + (uint32_t)(*p - '0');
	*s = p;
	*v = x;
	return n > 0;
}

static char *put(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }

static char *phex(char *o, uint32_t v, unsigned digits)
{
	for (unsigned k = digits; k; k--) {
		unsigned d = v >> (4u * (k - 1u)) & 15u;
		*o++ = (char)(d < 10u ? '0' + d : 'A' + d - 10u);
	}
	*o = 0;
	return o;
}

/* "word" == s up to a space or the end */
static bool is(const char *s, const char *word)
{
	while (*word)
		if (*s++ != *word++)
			return false;
	return *s == 0 || *s == ' ';
}

static const char *after(const char *s) { while (*s && *s != ' ') s++; return skip(s); }

static const struct { const char *name; KEY_Code_t k; } KEYS[] = {
	{ "0", KEY_0 }, { "1", KEY_1 }, { "2", KEY_2 }, { "3", KEY_3 }, { "4", KEY_4 }, { "5", KEY_5 }, { "6", KEY_6 },
	{ "7", KEY_7 }, { "8", KEY_8 }, { "9", KEY_9 }, { "*", KEY_STAR }, { "#", KEY_HASH }, { "MENU", KEY_MENU },
	{ "UP", KEY_UP }, { "DOWN", KEY_DOWN }, { "EXIT", KEY_EXIT }, { "VM", KEY_VM }, { "AB", KEY_AB },
	{ "LAMP", KEY_LAMP }, { "EQ", KEY_EQUALS },
};

/* ------------------------------------------------------------------ commands */
static bool run(const char *s)
{
	char b[128], *o;
	uint32_t a, v = 0, n;
	(void)v;                             /* only the DEBUGGING writes use it */

	if (is(s, "up"))                     /* updates (app/updater.h) */
		return UPD_Command(after(s));
	if (is(s, "set")) {                  /* settings (app/remset.h) */
		s_why = REMSET_Command(after(s));
		return !s_why;
	}
	if (is(s, "boot")) {                 /* the power-on picture */
		s_why = REMSET_Boot(after(s));
		return !s_why;
	}
	if (is(s, "font")) {                 /* a channel-name font (app/remset.h) */
		s_why = REMSET_Font(after(s));
		return !s_why;
	}
	if (is(s, "ping")) {
		put(put(b, "@pong "), VERSION_Build());
		MON_Line(b);
		return true;
	}
#if BT_LE_ENABLE
	if (is(s, "bt")) {                   /* links, packets in, out, dropped; right, twice, lost, wrong, reason of the last end (bt_le.h) */
		const uint32_t v8[8] = { gBtLe.conns, gBtLe.acl_in, gBtLe.acl_out, gBtLe.acl_dropped, gBtMic.ok, gBtMic.twice, gBtMic.lost, gBtMic.bad };
		o = put(b, "@bt");
		for (unsigned i = 0; i < 8u; i++) {
			*o++ = ' ';
			o = phex(o, v8[i], 5);
		}
		*o++ = ' ';
		o = phex(o, gBtMic.reason, 2);
		*o++ = ' ';
		o = phex(o, gBtMic.slip, 2);
		*o++ = ' ';
		o = phex(o, gBtMic.last_slip_ok, 5);
		*o = 0;
		MON_Line(b);
		return true;
	}
#endif
	if (is(s, "state")) {
		o = put(b, "@");
		APP_MonState(o, sizeof b - 1u);
		MON_Line(b);
		return true;
	}
	if (is(s, "screen")) {
		for (unsigned r = 0; r < SH_ROWS; r++) {
			bool any = false;
			for (unsigned c = 0; c < SH_COLS; c++)
				any = any || s_shadow[r][c];
			if (!any)
				continue;
			o = phex(put(b, "@"), r * 4u, 2);       /* the pixel row, hex */
			*o++ = '|';
			for (unsigned c = 0; c < SH_COLS; c++)
				*o++ = s_shadow[r][c] ? s_shadow[r][c] : ' ';
			*o++ = '|';
			*o = 0;
			MON_Line(b);
		}
		return true;
	}
	if (is(s, "pic")) {                  /* a line at most a couple of 100 ms long in all: the main loop waits for it */
		unsigned tiles = s_on_bt ? 8u : 24u;
		const char *arg = after(s);
		bool all = *arg == '1';

		if (*arg == '0') {
			PIC_Stop();
			s_stream = 0;
			return true;
		}
		s_pic_ms = gAppsUptimeMs;
		if (*arg == 's') {
			bool fresh = !gPicOn || s_stream != (s_on_bt ? 2u : 1u);
			if (!gPicOn) {
				PIC_Start();
				APP_MonRedraw();
			} else if (fresh || *after(arg) == '1')
				PIC_All();
			if (fresh)
				s_out_n = s_out_i = 0;
			s_stream = s_on_bt ? 2u : 1u;
			MON_Line(fresh ? "@stream 1" : "@stream");
			return true;
		}
		s_stream = 0;
		if (!gPicOn) {
			PIC_Start();
			APP_MonRedraw();             /* the screen draws everything again in this same tick */
			MON_Line("@more");
			return true;
		}
		if (all)
			PIC_All();
		b[0] = '@';
		PIC_PaletteLine(b + 1);
		MON_Line(b);
		for (n = s_on_bt ? 4u : 12u; n && tiles && PIC_TileLine(b + 1, sizeof b - 2u, &tiles, false); n--)
			MON_Line(b);
		if (PIC_Dirty())
			MON_Line("@more");
		return true;
	}
	if (is(s, "audio")) {                /* what the radio hears, to here (app/audiolink.h): !audio 1, !audio 0 */
		s = after(s);
		if (*s == '0') {
			AUDIO_Stop();
			s_audio = 0;
			s_pack_n = 0;
		} else if (*s == '1') {
			AUDIO_Start();
			s_audio = s_on_bt ? 2u : 1u;
		}
		MON_Line(AUDIO_On() ? "@audio 1" : "@audio 0");
		return true;
	}
	if (is(s, "events")) {
		s = after(s);
		s_events = *s != '0';
		return true;
	}
#if DEBUGGING
	if (is(s, "r") || is(s, "rb")) {
		bool bytes = s[1] == 'b';
		s = after(s);
		if (!hex(&s, &a))
			return false;
		if (!hex(&s, &n) || !n)
			n = bytes ? 16u : 1u;
		if (n > (bytes ? 256u : 64u))
			n = bytes ? 256u : 64u;
		for (uint32_t i = 0; i < n; ) {
			o = phex(put(b, "@"), bytes ? a + i : a + 4u * i, 8);
			*o++ = ':';
			for (unsigned k = 0; k < (bytes ? 16u : 4u) && i < n; k++, i++) {
				*o++ = ' ';
				if (bytes)
					o = phex(o, *(volatile uint8_t *)(uintptr_t)(a + i), 2);
				else
					o = phex(o, *(volatile uint32_t *)(uintptr_t)((a & ~3u) + 4u * i), 8);
			}
			MON_Line(b);
		}
		return true;
	}
	if (is(s, "w")) {
		s = after(s);
		if (!hex(&s, &a) || !hex(&s, &v))
			return false;
		*(volatile uint32_t *)(uintptr_t)(a & ~3u) = v;
		return true;
	}
#endif
	if (is(s, "bk")) {
		s = after(s);
		if (!hex(&s, &a) || a > 0x7Fu)
			return false;
#if DEBUGGING
		if (hex(&s, &v))
			BK4819_WriteRegister((uint8_t)a, (uint16_t)v);
#endif
		o = phex(put(b, "@bk "), a, 2);
		*o++ = '=';
		phex(o, BK4819_ReadRegister((uint8_t)a), 4);
		MON_Line(b);
		return true;
	}
#if DEBUGGING
	if (is(s, "fsk")) {                  /* the FSK receive profile (radio/fskrx.h): !fsk, !fsk R V, !fsk rearm MS,
	                                      * !fsk opt N, !fsk gap US, !fsk wire 0|1 */
		static const uint8_t FSK_REGS[] = { 0x58, 0x59, 0x70, 0x71, 0x72, 0x5C, 0x43, 0x48, 0x2B, 0x54, 0x55, 0x75 };
		const FskRxStat_t *st = FSKRX_Stat();
		const uint16_t c7[7] = { st->syncs, st->done, st->words, st->frames, st->bad, FSKRX_Reps(), FSKRX_Lost() };
		uint16_t f;

		s = after(s);
		if (is(s, "rearm") || is(s, "opt") || is(s, "gap") || is(s, "wire")) {
			char which = *s;

			s = after(s);
			if (!dec(&s, &n))
				return false;
			if (which == 'r')
				FSKRX_SetRearm((uint16_t)(n > 60000u ? 60000u : n));
			else if (which == 'o')
				FSKRX_SetOpt((uint8_t)(n & 15u));
			else if (which == 'w')           /* the wire (FSKRX_OPT_WIRE), at once */
				FSKRX_SetOpt((uint8_t)((FSKRX_Opt() & ~FSKRX_OPT_WIRE) | (n ? FSKRX_OPT_WIRE : 0u)));
			else
				FSKRX_SetGap((uint16_t)(n > 2000u ? 2000u : n));
		} else if (*s && (!hex(&s, &a) || a > 0xFFu || !hex(&s, &v) || !FSKRX_SetReg((uint8_t)a, (uint16_t)v)))
			return false;
		o = put(b, "@fsk");
		for (unsigned i = 0; i < sizeof FSK_REGS; i++)
			if (FSKRX_GetReg(FSK_REGS[i], &f)) {
				*o++ = ' ';
				o = phex(o, FSK_REGS[i], 2);
				*o++ = '=';
				o = phex(o, f, 4);
			}
		for (unsigned i = 0; i < 4u; i++) {  /* rearm on this line; the tests and what runs (1 chip, 2 wire) on the next;
		                                      * decimal, as they are set */
			static const char *const NAME[4] = { " rearm=", "@fsk opt=", " gap=", " mode=" };
			const unsigned val[4] = { FSKRX_Rearm(), FSKRX_Opt(), FSKRX_Gap(), st->mode };
			char t[6];
			unsigned k = 0, r = val[i];

			if (i == 1u)
				MON_Line(b);
			o = put(i == 1u ? b : o, NAME[i]);
			do
				t[k++] = (char)('0' + r % 10u);
			while ((r /= 10u) != 0 && k < sizeof t);
			while (k)
				*o++ = t[--k];
			*o = 0;
		}
		MON_Line(b);
		o = put(b, "@fsk syncs done words frames bad reps lost");   /* the counts since power-on; lost: the wire's */
		for (unsigned i = 0; i < 7u; i++) {
			*o++ = ' ';
			o = phex(o, c7[i], 4);
		}
		MON_Line(b);
		if (st->mode == FSKRX_MODE_WIRE) {   /* the wire's samples (24 a ms if its interrupt keeps up), in hex */
			o = phex(put(b, "@fsk wire ms "), FSKRX_WireMs(), 8);
			o = phex(put(o, " samples "), WIRE_Count(), 8);
			o = phex(put(o, " filled "), WIRE_Filled(), 8);
			*o = 0;
			MON_Line(b);
		}
		return true;
	}
#endif
	if (is(s, "bkdump")) {
		for (unsigned r = 0; r < 0x80u; r += 8u) {
			o = phex(put(b, "@"), r, 2);
			*o++ = ':';
			for (unsigned k = 0; k < 8u; k++) {
				*o++ = ' ';
				o = phex(o, BK4819_ReadRegister((uint8_t)(r + k)), 4);
			}
			MON_Line(b);
		}
		return true;
	}
	if (is(s, "key")) {
		s = after(s);
		for (unsigned i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++)
			if (is(s, KEYS[i].name)) {
				const char *t = after(s);
				if (!dec(&t, &n) || !n)
					n = 120u;
				APP_MonKey(KEYS[i].k, (uint16_t)(n > 10000u ? 10000u : n));
				return true;
			}
		return false;
	}
	if (is(s, "app")) {
		return gMonApp && gMonApp(after(s));   /* no app listening: @err */
	}
	return false;
}

static void feed(Link_t *k, bool bt, const uint8_t *in, int got)
{
	for (int i = 0; i < got; i++) {
		char c = (char)in[i];
		if (c == '\r' || c == '\n') {
			k->line[k->n] = 0;
			if (k->n && k->line[0] == '!') {
				const char *l = skip(k->line + 1);
				bool ok;
				s_on_bt = bt;
				s_why = 0;
				ok = run(l);
				if (!ok && s_why) {
					char b[64];
					put(put(b, "@err "), s_why);
					MON_Line(b);
				} else
					MON_Line(ok ? "@ok" : DEBUGGING ? "@err ? (ping state screen pic r w rb bk bkdump fsk key app events up set boot)"
				                                : "@err ? (ping state screen pic bk bkdump key app events up set boot)");
				s_on_bt = false;
			}
			k->n = 0;
		} else if (c >= 32 && c < 127) {
			if (k->n < sizeof k->line - 1u)
				k->line[k->n++] = c;
		} else
			k->n = 0;                    /* binary (CHIRP): not a command line */
	}
}

void MON_ResetCableInput(void) { s_cable.n = 0; }

void MON_Feed(const uint8_t *in, int got)
{
	feed(&s_cable, false, in, got);
	if (gPicOn && gAppsUptimeMs - s_pic_ms > 5000u) {
		PIC_Stop();                      /* nobody watches any more */
		s_stream = 0;
	}
}

void MON_Pump(void)
{
	bool pic = s_stream && gPicOn;

	if (!(pic || AUDIO_On()) || UPD_Busy() || REMSET_Busy())
		return;
	if (way() == 1u && AUDIO_On() && s_out_i >= s_out_n) {
		if (!s_pack_n)
			for (unsigned j = 0; j < PACK_LINES && AUDIO_Line(s_pack + s_pack_n); j++) {
				s_pack_n = (uint16_t)(s_pack_n + AUDIO_LINE);
				s_pack[s_pack_n++] = '\r';
				s_pack[s_pack_n++] = '\n';
			}
		if (s_pack_n) {                      /* all of it or, while the UART is busy, none: it waits for the next tick */
			if (UART_SendStart((const uint8_t *)s_pack, s_pack_n))
				s_pack_n = 0;
			return;
		}
	}
	for (unsigned chunks = 0; chunks < 6u; chunks++) {
		int k;
		uint8_t w = way();

		if (s_out_i >= s_out_n && AUDIO_Line(s_out)) {   /* the sound first: it can't wait */
			unsigned n = AUDIO_LINE;
			s_out[n++] = '\r';
			s_out[n++] = '\n';
			s_out_n = (uint8_t)n;
			s_out_i = 0;
		}
		if (s_out_i >= s_out_n) {
			unsigned tiles = 256, n;

			if (!pic)
				return;
			s_out[0] = '~';
			s_out[1] = "0123456789ABCDEF"[s_seq & 15u];
			if (PIC_NewColors())
				PIC_PaletteLine(s_out + 2);
			else if (!PIC_TileLine(s_out + 2, sizeof s_out - 6u, &tiles, true))
				return;
			s_seq++;
			for (n = 2; s_out[n]; n++)
				;
			s_out[n++] = '\r';
			s_out[n++] = '\n';
			s_out_n = (uint8_t)n;
			s_out_i = 0;
		}
		k = w == 2u ? BT_SendStart((const uint8_t *)s_out + s_out_i, (uint16_t)(s_out_n - s_out_i))
		            : (int)UART_SendStart((const uint8_t *)s_out + s_out_i, (uint32_t)(s_out_n - s_out_i));
		if (k < 0) {                         /* the phone is gone */
			s_out_i = s_out_n;               /* the sound stays on (the app keeps it): it waits for a phone */
			if (s_stream) {
				s_stream = 0;
				PIC_Stop();
			}
		}
		if (k <= 0)
			return;
		s_out_i = (uint8_t)(s_out_i + k);
	}
}
/* The remote's link carries programming too (app/program.c watches for the hello): the web page's CPS needs no app on
 * the radio for it. While a session runs its bytes are not command lines. */
void MON_BtReceive(const uint8_t *in, uint16_t got)
{
#if PROGRAM_BT
	PROGRAM_BtReceive(in, got);
	if (PROGRAM_Busy()) {
		s_bt.n = 0;
		return;
	}
#endif
	feed(&s_bt, true, in, (int)got);
}
#endif
