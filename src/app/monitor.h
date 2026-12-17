/* Open-UV5R-Mini: the remote-control monitor on the cable, and on the Bluetooth serial link once BT SERIAL's REMOTE
 * is on (Sean asked 2026-11-27 for "full control" from the PC while the radio runs, 2026-11-28 for the web page:
 * web/remote.html). In every build with ENABLE_REMOTE (on by default) and in ENABLE_DEBUGGING builds. Without
 * DEBUGGING the memory commands (!r !rb !w) and BK4819 writes are left out: the rest reads, presses keys and changes settings.
 *
 * It shares the cable with CHIRP: every byte goes to both, and a monitor command is a text line that starts with '!'
 * (CHIRP's own bytes never form one). Works on every screen, in the main loop (not while transmitting).
 * Replies are lines starting with '@', ending with "@ok" or "@err ...". Unasked messages start with '#'.
 *
 *   !ping                     @pong <build>
 *   !state                    screen, app, frequency, receiver state, RSSI, squelch, uptime
 *   !screen                   the text on the LCD as drawn (a shadow of every character drawn, rows of 4 px)
 *   !pic [1]                  the picture: the palette and the tiles changed since the last one (app/monpic.h), a
 *                             few a reply; 1 = all of them. @more: there are more. Kept while asked for (5 s)
 *   !pic s [1]                the radio sends the changes by itself, between its other work, as lines "~N..." (N: a hex
 *                             digit counting up, so a lost one shows; the rest as after '@'), while "!pic s" comes
 *                             again at least every 5 s. @stream, or "@stream 1" when it starts new; 1 = all of it
 *   !pic 0                    no more
 *   !r A [N]                  N 32-bit words of memory from A (hex; N up to 64)
 *   !w A V                    write a 32-bit word
 *   !rb A N                   N bytes (up to 256)
 *   !bk R [V]                 read (or write) BK4819 register R (hex)
 *   !bkdump                   BK4819 registers 00-7F
 *   !fsk [R V]                the FSK receive profile, and its counts (syncs done words frames bad reps), all hex; with
 *                             R V set a field first (R: the register it goes to) and re-arm (debug builds, radio/fskrx.h)
 *   !fsk rearm MS             re-arm the FSK receiver every MS ms (decimal) while no packet is read, 0 = never (debug)
 *   !fsk opt N                the receiver tests, decimal bits: 1 re-arm when a signal comes, 2 turn the modem off at
 *                             each test re-arm, 4 the rearm timer only while a signal is there; 0 = none (debug)
 *   !fsk gap US               a pause of US us (decimal) between the FIFO reads of a batch, 0 = none (debug)
 *   !key K [MS]               hold key K for MS ms (default 120) as if pressed: 0-9 * # MENU UP DOWN EXIT VM AB LAMP EQ;
 *                             MS 800 gives the held (long) action
 *   !app ...                  to the open app (the APRS app: !app help)
 *   !set ..., !boot ..., !font ...   settings, the power-on picture, the channel-name fonts (app/remset.h)
 *   !up ...                   updates while the radio runs (app/updater.h)
 *   !events 0|1               '#' messages on or off (on at start)
 */
#ifndef APP_MONITOR_H
#define APP_MONITOR_H

#include <stdbool.h>
#include <stdint.h>
#include "app/apps.h"
#include "app/monpic.h"

#ifndef REMOTE_ENABLE
#define REMOTE_ENABLE 0
#endif
#define MON_ENABLE (DEBUGGING || REMOTE_ENABLE)

#if MON_ENABLE
void MON_Feed(const uint8_t *b, int n);  /* bytes from the cable */
void MON_ResetCableInput(void);          /* discard a partial wired command */
void MON_BtReceive(const uint8_t *b, uint16_t n);   /* bytes from the Bluetooth serial link (bt/bt.h handler) */
extern uint8_t gMonBt;                   /* BT SERIAL's REMOTE, 1: the link stays on after the app, for the monitor; 2: because it was linked then */
void MON_Pump(void);                     /* every tick: sends some of the picture, never waits */
bool MON_OnBt(void);                     /* the command being run came over Bluetooth */
void MON_Line(const char *s);            /* one line to the PC, "\r\n" added */
void MON_Event(const char *kind, const char *text);   /* "#kind text", when events are on */
/* the LCD text shadow (ui/helper.c, driver/st7735s.c) */
void MON_Char(char c, uint8_t x, uint8_t y, uint8_t scale);
void MON_Clear(uint8_t x, uint8_t y, uint8_t w, uint8_t h);
/* an app's own commands ("!app ..."): it answers with MON_Line and returns false for "@err" */
extern bool (*gMonApp)(const char *args);
/* from app.c */
#define MON_PUMP() MON_Pump()
void APP_MonState(char *out, unsigned max);
void APP_MonRedraw(void);
void APP_MonKey(KEY_Code_t k, uint16_t ms);
#else
#define MON_Event(k, t) ((void)0)
#define MON_PUMP()      ((void)0)
#endif

#endif
