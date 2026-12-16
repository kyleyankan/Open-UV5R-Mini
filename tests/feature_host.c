/* PC test of module/feature.c and the input table (tests/feature_host.py builds and runs it).
 *
 * What it asserts:
 *  - SYS_Feature answers NULL for an id the system has not got, and for a revision newer than the one it has;
 *  - the input table is handed out at its revision and at any older one (min_rev 0), and its size is its own size;
 *  - the members in it are the system's: the table claims only for the open app, reads the same contacts and edges the
 *    core sees, and releases what it claimed;
 *  - the layout an app reads is pinned: the table's size and the member count go together, and the static asserts in
 *    app/input.h would stop the build if they did not. */
#include <stdio.h>
#include <stddef.h>
#include "app/appdata.h"
#include "app/input.h"
#include "app/io.h"
#include "app/launch.h"
#include "app/light.h"
#include "app/memory.h"
#include "app/rf.h"
#include "app/zone.h"
#include "app/serial.h"
#include "ui/theme.h"
#include "radio/fsktx.h"
#include "module/feature.h"

static int fails;
static int s_app;
/* the firmware's: app/updater.c and app/program.c, and the cable (app/serial.c is linked in here too) */
bool UPD_Busy(void) { return false; }
bool PROGRAM_Busy(void) { return false; }
bool PROGRAM_Ready(void) { return true; }
bool REMSET_Busy(void) { return false; }
void UART_Send(const uint8_t *data, uint32_t len) { (void)data; (void)len; }

/* app/appdata.c's: this test asks what SYS_Feature hands out, not what the flash does (tests/appdata_host.py tests it) */
static int s_loads, s_saves;
uint32_t APP_Load(uint32_t key, void *buf, uint32_t len) { (void)key; (void)buf; (void)len; s_loads++; return 0; }
uint32_t APP_Save(uint32_t key, const void *buf, uint32_t len) { (void)key; (void)buf; (void)len; s_saves++; return 0; }

/* app/io.c's: this test asks what SYS_Feature hands out, not what the pins do (tests/io_host.py tests the broker) */
bool IO_Claim(uint8_t pin, uint8_t mode) { (void)pin; (void)mode; return false; }
bool IO_Read(uint8_t pin) { (void)pin; return false; }
bool IO_Write(uint8_t pin, bool high) { (void)pin; (void)high; return false; }
void IO_Release(uint8_t pin) { (void)pin; }
bool IO_AnalogStream(uint8_t pin, uint16_t rate, int16_t *ring, uint32_t n)
{ (void)pin; (void)rate; (void)ring; (void)n; return false; }
int16_t IO_AnalogRead(uint8_t pin) { (void)pin; return 0; }
void IO_AnalogStop(void) { }
bool PERF_Set(uint8_t level) { (void)level; return false; }
uint8_t PERF_Level(void) { return 0; }

/* app/rf.c's: this test asks what SYS_Feature hands out, not what the radio does (tests/rf_host.py tests RF) */
uint8_t RF_Request(uint32_t f, uint8_t p, uint8_t m, uint16_t t) { (void)f; (void)p; (void)m; (void)t; return 0; }
bool RF_Prepare(uint8_t h) { (void)h; return false; }
bool RF_Key(uint8_t h, bool on) { (void)h; (void)on; return false; }
void RF_Release(uint8_t h) { (void)h; }
bool RF_Session(bool on) { (void)on; return false; }
bool RF_Overlay(uint8_t m) { (void)m; return false; }
bool RF_Sidetone(uint16_t hz, uint16_t ms) { (void)hz; (void)ms; return false; }
void RF_Cancel(void) { }
const char *RF_Why(void) { return 0; }

/* app/launch.c's: tests/launch_host.py tests it */
bool LAUNCH_To(const char *n, const void *m, uint8_t l) { (void)n; (void)m; (void)l; return false; }
int LAUNCH_Read(void *b, uint8_t m, char *f) { (void)b; (void)m; (void)f; return -1; }

/* app/app.c's: the memory channels */
bool APP_MemorySave(uint16_t n, const Channel_t *c) { (void)n; (void)c; return false; }
bool APP_MemoryRemove(uint16_t n) { (void)n; return false; }

/* app/app.c's: each side's zone. The rules are in app.c, which this harness does not build. */
static unsigned s_zone_side, s_zone_set;
unsigned APP_Zone(unsigned side) { s_zone_side = side; return 0; }
bool APP_ZoneSet(unsigned zone) { s_zone_set = zone; return false; }

/* ui/theme.c's and ui/userfont.c's: this test asks what SYS_Feature hands out, not what the flash does
 * (tests/theme_host.py and tests/userfont_host.py test that) */
static unsigned s_theme_role, s_theme_set;
static int      s_theme_resets;
uint16_t THEME_Get(unsigned role) { s_theme_role = role; return 0; }
bool THEME_Set(const uint16_t *c, unsigned n) { (void)c; s_theme_set = n; return false; }
bool THEME_Reset(void) { s_theme_resets++; return false; }
unsigned THEME_FontGet(void) { return 0; }
bool THEME_FontSet(unsigned slot) { (void)slot; return false; }
unsigned THEME_SysFontGet(void) { return 0; }
bool THEME_SysFontSet(unsigned slot) { (void)slot; return false; }
bool UFONT_SlotInfo(unsigned slot, char name[17], uint8_t *w, uint8_t *h)
{ (void)slot; (void)name; (void)w; (void)h; return false; }

/* radio.c's RADIO_SendFfsk and radio/fsktx.c's stat: the table hands them out (tests/fsktx_host.py and
 * tests/radio_host.py test what they do) */
static unsigned s_ffsk_len;
static uint8_t  s_ffsk_order;
static const FskTxStat_t s_ffsk_stat = { 7, 0, 100, 0, FSKTX_OK };
bool RADIO_SendFfsk(const uint8_t *frame, unsigned len, unsigned pre, uint8_t order)
{ (void)frame; (void)pre; s_ffsk_len = len; s_ffsk_order = order; return false; }
const FskTxStat_t *FSKTX_Stat(void) { return &s_ffsk_stat; }

/* app/light.c's: this test asks what SYS_Feature hands out, not what the lamps do (tests/feature_host.py builds
 * the table; the drivers are the firmware's) */
static bool s_lamp, s_back, s_red, s_green;
void LIGHT_Flashlight(bool on) { s_lamp = on; }
void LIGHT_Backlight(bool on) { s_back = on; }
void LIGHT_Led(bool red, bool green) { s_red = red; s_green = green; }


                      /* the app the feature is open for */

static void ok(bool cond, const char *what)
{
	printf("%s %s\n", cond ? "ok  " : "FAIL", what);
	if (!cond)
		fails++;
}

int main(void)
{
	const InputFeature_t *f = SYS_Feature(SYS_FEATURE_INPUT, INPUT_FEATURE_REV);
	InputEdge_t e[4];

	const StorageFeature_t *st = SYS_Feature(SYS_FEATURE_STORE, APPDATA_FEATURE_REV);
	const LightFeature_t *li = SYS_Feature(SYS_FEATURE_LIGHT, LIGHT_FEATURE_REV);
	const ZoneFeature_t *zn = SYS_Feature(SYS_FEATURE_ZONE, ZONE_FEATURE_REV);

	ok(SYS_Feature(99, 0) == 0, "an id the system has not got: NULL");
	ok(SYS_Feature(SYS_FEATURE_INPUT, INPUT_FEATURE_REV + 1) == 0, "a revision newer than this system's: NULL");
	ok(f != 0, "the input feature, at its revision");
	ok(SYS_Feature(SYS_FEATURE_INPUT, 0) == f, "and at any older one");
	ok(f && f->rev == INPUT_FEATURE_REV, "its revision is the one it is asked for");
	ok(f && f->size == sizeof(InputFeature_t), "its size is the size of the table");
	ok(offsetof(InputFeature_t, size) == 0 && offsetof(InputFeature_t, rev) == 2,
	   "size first, then the revision: SYS_Feature reads them without knowing the table");

	/* an app's own bytes: the table, at its revision, and its two calls */
	ok(st != 0 && st->size == sizeof(StorageFeature_t) && st->rev == APPDATA_FEATURE_REV,
	   "the storage feature, at its revision and size");
	ok(st && st->load(1, 0, 0) == 0 && s_loads == 1, "the table's load is the system's APP_Load");
	ok(st && st->save(1, 0, 0) == 0 && s_saves == 1, "and its save is the system's APP_Save");

	/* the lights: on/off, and the LED pair, through the table */
	ok(li && li->size == sizeof(LightFeature_t) && li->rev == LIGHT_FEATURE_REV,
	   "the lights feature, at its revision and size");
	ok(SYS_Feature(SYS_FEATURE_LIGHT, LIGHT_FEATURE_REV + 1) == 0, "a newer lights revision: NULL");
	ok(li && (li->flashlight(true), s_lamp), "the table's flashlight");
	ok(li && (li->backlight(true), s_back), "the table's backlight on");
	ok(li && (li->backlight(false), !s_back), "and off");
	ok(li && (li->led(true, true), s_red && s_green), "both LEDs through one call");
	ok(li && (li->led(false, false), !s_red && !s_green), "and both off");

	ok(zn && zn->size == sizeof(ZoneFeature_t) && zn->rev == ZONE_FEATURE_REV,
	   "the zone feature, at its revision and size");
	ok(SYS_Feature(SYS_FEATURE_ZONE, ZONE_FEATURE_REV + 1) == 0, "a newer zone revision: NULL");
	ok(zn && zn->get(1) == 0 && s_zone_side == 1, "the table's get is the system's APP_Zone");
	ok(zn && zn->set(3) == false && s_zone_set == 3, "and its set is the system's APP_ZoneSet");

	/* the screen's colors: the table, at its revision, with its three calls */
	const ThemeFeature_t *th = SYS_Feature(SYS_FEATURE_THEME, THEME_FEATURE_REV);
	uint16_t colors[THEME_COUNT];
	ok(th && th->size == sizeof(ThemeFeature_t) && th->rev == THEME_FEATURE_REV,
	   "the theme feature, at its revision and size");
	ok(SYS_Feature(SYS_FEATURE_THEME, THEME_FEATURE_REV + 1) == 0, "a newer theme revision: NULL");

	{
		const FskTxFeature_t *fx = SYS_Feature(SYS_FEATURE_FSKTX, FSKTX_FEATURE_REV);
		static const uint8_t frame[20];

		ok(fx && fx->size == sizeof(FskTxFeature_t) && fx->rev == FSKTX_FEATURE_REV,
		   "the modem transmit feature, at its revision and size");
		ok(SYS_Feature(SYS_FEATURE_FSKTX, FSKTX_FEATURE_REV + 1) == 0, "a newer modem transmit revision: NULL");
		ok(fx && !fx->send(frame, sizeof frame, 8, FSKTX_ORDER_AUTO) && s_ffsk_len == sizeof frame &&
		   s_ffsk_order == FSKTX_ORDER_AUTO, "its send is the system's RADIO_SendFfsk");
		ok(fx && fx->stat() == &s_ffsk_stat, "and its stat FSKTX_Stat");
	}
	ok(th && th->get(3) == 0 && s_theme_role == 3, "the table's get is the system's THEME_Get");
	ok(th && th->set(colors, THEME_COUNT) == false && s_theme_set == THEME_COUNT,
	   "and its set is the system's THEME_Set");
	ok(th && th->reset() == false && s_theme_resets == 1, "and its reset is the system's THEME_Reset");
	ok(th && th->size == sizeof(ThemeFeature_t) && th->font_get() == 0 && th->font_set(1) == false
	   && th->font_info(1, 0, 0, 0) == false,
	   "revision 2: the channel name's font, through the table");
	ok(th && th->sysfont_get() == 0 && th->sysfont_set(1) == false,
	   "revision 3: the menus' font, through the table, at the end");

	/* the table is the open app's, like the core's own functions */
	INPUT_Tick(10, KEY_INVALID, 0, 0);
	ok(f->down() == 0 && !f->claim(INPUT_BIT(INPUT_PTT_A)), "no app open: the table claims nothing either");
	INPUT_Open(&s_app);
	ok(f->down() == 0, "the table's down: the contacts as the core has them");
	INPUT_Tick(20, KEY_3, INPUT_BIT(INPUT_PTT_B), INPUT_BIT(INPUT_PTT_B));
	ok(f->down() == (INPUT_BIT(KEY_3) | INPUT_BIT(INPUT_PTT_B)), "a key and PTT-B, through the table");
	ok(f->edges(e, 4) == 2 && e[0].contact == KEY_3 && e[0].down && e[1].contact == INPUT_PTT_B && e[1].down,
	   "the edges, through the table");
	ok(f->claim(INPUT_BIT(INPUT_PTT_B)), "claiming through the table");
	ok(INPUT_Taken(INPUT_BIT(INPUT_PTT_B)), "the core sees the same claim");
	ok(!f->claim(INPUT_BIT(INPUT_PTT_B)), "and refuses it twice");
	f->release(INPUT_BIT(INPUT_PTT_B));
	ok(!INPUT_Taken(INPUT_BIT(INPUT_PTT_B)), "releasing through the table releases it for the core");

	printf(fails ? "FAIL: %d\n" : "all ok\n", fails);
	return fails != 0;
}
