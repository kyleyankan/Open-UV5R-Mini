/* PC test of a system built without the input feature (tests/featureoff_host.py: module/feature.c with INPUT_ENABLE=0).
 *
 * What it asserts: SYS_Feature is still in such a system, and answers NULL for the input feature at every revision, so
 * an app that asks for it gets nothing and falls back to key() — the plan's phase 2 exit (section 14). */
#include <stdio.h>
#include "module/feature.h"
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

static int fails;

/* the firmware's: app/updater.c and app/program.c, and the cable (app/serial.c is linked in here too) */
bool UPD_Busy(void) { return false; }
bool PROGRAM_Busy(void) { return false; }
bool PROGRAM_Ready(void) { return true; }
bool REMSET_Busy(void) { return false; }
void UART_Send(const uint8_t *data, uint32_t len) { (void)data; (void)len; }

/* app/io.c's: this test asks what SYS_Feature hands out, not what the pins do (tests/io_host.py tests the broker) */
/* app/appdata.c's: the storage feature is not this test's subject (tests/appdata_host.py tests it) */
uint32_t APP_Load(uint32_t key, void *buf, uint32_t len) { (void)key; (void)buf; (void)len; return 0; }
uint32_t APP_Save(uint32_t key, const void *buf, uint32_t len) { (void)key; (void)buf; (void)len; return 0; }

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

/* app/app.c's: the zone table is in every build. The rules are in app.c, which this harness does not build. */
unsigned APP_Zone(unsigned side) { (void)side; return 0; }
bool APP_ZoneSet(unsigned zone) { (void)zone; return false; }

/* ui/theme.c's: the theme table is in every build too (tests/theme_host.py tests the record) */
uint16_t THEME_Get(unsigned role) { (void)role; return 0; }
bool THEME_Set(const uint16_t *c, unsigned n) { (void)c; (void)n; return false; }
bool THEME_Reset(void) { return false; }
unsigned THEME_FontGet(void) { return 0; }
bool THEME_FontSet(unsigned slot) { (void)slot; return false; }
unsigned THEME_SysFontGet(void) { return 0; }
bool THEME_SysFontSet(unsigned slot) { (void)slot; return false; }
bool RADIO_SendFfsk(const uint8_t *f, unsigned n, unsigned pre, uint8_t o) { (void)f; (void)n; (void)pre; (void)o; return false; }
const FskTxStat_t *FSKTX_Stat(void) { return 0; }
bool UFONT_SlotInfo(unsigned slot, char name[17], uint8_t *w, uint8_t *h)
{ (void)slot; (void)name; (void)w; (void)h; return false; }

/* app/light.c's: the lights are in every build (the core resets them); this test only asks that the table is there */
void LIGHT_Flashlight(bool on) { (void)on; }
void LIGHT_Backlight(bool on) { (void)on; }
void LIGHT_Led(bool red, bool green) { (void)red; (void)green; }




static void ok(bool cond, const char *what)
{
	printf("%s %s\n", cond ? "ok  " : "FAIL", what);
	if (!cond)
		fails++;
}

int main(void)
{
	ok(INPUT_ENABLE == 0, "built with the input feature switched out");
	ok(SYS_Feature(SYS_FEATURE_INPUT, 0) == 0, "the input feature: NULL, at any revision");
	ok(SYS_Feature(SYS_FEATURE_INPUT, INPUT_FEATURE_REV) == 0, "and at its own revision: NULL");
	ok(SYS_Feature(SYS_FEATURE_INPUT, INPUT_FEATURE_REV + 1) == 0, "a newer revision: NULL");
	ok(SYS_Feature(0, 0) == 0 && SYS_Feature(99, 0) == 0, "no other id resolves either");
	ok(SYS_Feature(SYS_FEATURE_SERIAL, SERIAL_FEATURE_REV) != 0, "the cable's session is in every build (it is not the input feature)");
	ok(SYS_Feature(SYS_FEATURE_LIGHT, LIGHT_FEATURE_REV) != 0, "so are the lights, so the core can always clear them");
	ok(SYS_Feature(SYS_FEATURE_ZONE, ZONE_FEATURE_REV) != 0, "so is the zone table");
	ok(SYS_Feature(SYS_FEATURE_THEME, THEME_FEATURE_REV) != 0, "and the theme's");
	ok(SYS_Feature(SYS_FEATURE_FSKTX, FSKTX_FEATURE_REV) != 0, "and the modem transmit table");

	printf(fails ? "FAIL: %d\n" : "all ok\n", fails);
	return fails ? 1 : 0;
}
