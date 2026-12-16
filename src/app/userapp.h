/* Open-UV5R-Mini: what an app of your own includes (docs/MAKE-APPS.md). The page's app maker (web/make.js) builds one C file
 * against it. Nothing of the firmware itself uses this file. */
#ifndef APP_USERAPP_H
#define APP_USERAPP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#include "app/app.h"
#include "app/appdata.h"
#include "app/apps.h"
#include "app/audiolink.h"
#include "app/battery.h"
#include "app/input.h"
#include "app/keys.h"
#include "app/io.h"
#include "app/launch.h"
#include "app/light.h"
#include "app/memory.h"
#include "app/zone.h"
#include "app/serial.h"
#include "module/feature.h"
#include "driver/st7735s.h"
#include "driver/system.h"
#include "driver/wire.h"
#include "radio/fsktx.h"
#include "radio/radio.h"
#include "store/channels.h"
#include "ui/helper.h"
#include "ui/screen_apps.h"
#include "ui/screen_main.h"
#include "ui/status.h"
#include "ui/textentry.h"
#include "ui/theme.h"

void *memcpy(void *to, const void *from, size_t n);
void *memset(void *to, int v, size_t n);
#ifdef __cplusplus
extern const AppDef_t APP_USER;
}
#define _Static_assert static_assert
#endif

/* The app itself, once, at the end of the file: its name in the menu (capitals, 12 characters at most), its four
 * functions, and the help page the flashlight key held shows (lines of up to 21 characters, "\n" between them). */
/* #define APP_SHORTCUTS "PLAY,STOP" (up to 4 names; not with APP_MODE or APP_RF): BUTTON MAP lists "YOURAPP PLAY" and
 * a key set to it opens the app. APP_Shortcut(), called once in enter(), says which: 1 the first name, 0 none. */
static inline int APP_Shortcut(void)
{
	const LaunchFeature_t *l = (const LaunchFeature_t *)SYS_Feature(SYS_FEATURE_LAUNCH, LAUNCH_FEATURE_REV);
	char from[LAUNCH_NAME_LEN];
	uint8_t n = 0;

	return l && l->read(&n, 1, from) == 1 && !from[0] ? n : 0;
}

#define USER_APP(name, enter, key, tick, leave, help) \
	_Static_assert(sizeof(name) >= 2 && sizeof(name) <= 13, "the app's name: 1 to 12 characters"); \
	const AppDef_t APP_USER = { name, enter, key, tick, leave, false, false, help, 0 }
/* The same for an app that has the receiver to itself: a call does not come over it, and dual watch waits while it is open. */
#define USER_APP_RX(name, enter, key, tick, leave, help) \
	_Static_assert(sizeof(name) >= 2 && sizeof(name) <= 13, "the app's name: 1 to 12 characters"); \
	static bool own_rx(void) { return true; } \
	const AppDef_t APP_USER = { name, enter, key, tick, leave, false, false, help, own_rx }

/* Every field of AppDef_t (app/apps.h): PTT on the app's centre (ptt_tunes) or on the side with the app staying open
 * (ptt_stays), and busy (0, or a function). The apps that were built into the system before 1.0.18 use it. */
#define USER_APP_FULL(name, enter, key, tick, leave, ptt_tunes, ptt_stays, help, busy) \
	_Static_assert(sizeof(name) >= 2 && sizeof(name) <= 13, "the app's name: 1 to 12 characters"); \
	const AppDef_t APP_USER = { name, enter, key, tick, leave, ptt_tunes, ptt_stays, help, busy }

/* A text's end is where the next one goes: o = Put(b, "X "); o = PutInt(o, 5); */
static inline char *Put(char *to, const char *text)
{
	while (*text)
		*to++ = *text++;
	*to = 0;
	return to;
}
static inline char *PutInt(char *to, int v) { return APPS_PutInt(to, v); }

/* The screen empty, with a title and a short text at its right ("" for none). */
static inline void Clear(const char *title, const char *right)
{
	ST7735S_FillRect(0, 0, LCD_WIDTH, LCD_HEIGHT, COLOR_BG);
	UI_TitleBar(title, right);
}
/* A line of up to 21 characters on row 0 to 9, what was there before gone. */
static inline void Print(int row, const char *text, uint16_t color)
{
	UI_PrintPadded(text, 2, (uint8_t)(16 + 11 * row), color, COLOR_BG, 21);
}
/* Large text, 10 characters across, at a pixel row. */
static inline void PrintBig(int y, const char *text, uint16_t color)
{
	UI_PrintString(text, 4, (uint8_t)y, color, COLOR_BG, 2);
}
/* 0 to n - 1 */
static inline int Random(int n)
{
	uint32_t v = *(volatile uint32_t *)0x1E3B00u ^ SYSTEM_Raw() * 2654435761u;   /* the chip's random numbers and its clock */
	return (int)((v ^ v >> 15) % (uint32_t)(n > 0 ? n : 1));
}

#endif
