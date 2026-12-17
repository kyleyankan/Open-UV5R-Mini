# To test on a radio

What is written but nobody has tried on a radio yet, as of 2026-11-30. Tick a box when it works; write what happened next to it when it doesn't. How to flash, and the risks: [docs/TESTING.md](docs/TESTING.md).

Transmit tests: into a dummy load or on a band you may use, lowest power.

## 1. First: the new start-up (do this before anything else)

For a radio that has not run an image in parts (core, system, apps) before. It runs on one radio. **If the core doesn't start, the cable update may not work either and the only way back is the case-open rescue.** Have the rescue wires and a full backup ready. This build needs one full flash; after that updates go in parts.

- \[-\] The radio starts and shows the main screen
- \[-\] It starts as fast as before
- \[-\] Switch off. Hold PTT-A + `=`, switch on: `UPDATE...` shows
- [ ] A full cable update from there works (**prove this before testing any patch**)
  - \[x\] NRFB V0.05, one radio (2026-12-10): works on the second try; the first stopped in the loader fetch (step 4, before any flash write) and the radio started as before after a power cycle ([UPDATE-MODE](docs/UPDATE-MODE.md))
- [ ] Receive, transmit, menu, settings and channels are as before
- [ ] Every app opens: APPS, BLUETOOTH, ABOUT → SYSTEM INFO
- [ ] After a day of use: no restarts, nothing odd on the screen

## 2. Task manager (SYSTEM → TASK MANAGER)

- [ ] MEMORY: the numbers make sense; no bar is full
- [ ] STORAGE: core, system and apps
- [ ] RUNNING: CPU moves when you open SPECTRUM or FM RADIO
- [ ] APPS: the list is right; MENU opens one
- [ ] After 1.0.19 (TASK MANAGER is a module of the main flash now): it still opens from SYSTEM, the four pages as above, STACK is not 0

## 3. Updates in parts (charge the battery first)

On the page: Apps → connect. Or `python tools/radio_update.py`.

By cable:

- [ ] Connecting shows the right apps and build
- [ ] With an older build in the radio, the radio shows UPDATE AVAILABLE
- [ ] EXIT on it: nothing changes
- [ ] Pressing MENU on the **page's** keypad does not start it
- [ ] The radio's screen stays on from the question to the restart, with BACKLIGHT at 5S and SLEEP on, also if the radio was asleep; a phone's screen too
- [ ] Updates over the cable no longer end with FAILED and `crc` (Sean saw it on every app): one small app, APRS, then the system
- [ ] Delete one app from the page (Sean: it failed on the build before this): the radio says DELETE THIS APP? and MENU DELETE, and it is gone after the restart
- [ ] Delete several from the page: DELETE THESE APPS? with their names
- [ ] Menu: hold EXIT on an app: DELETE?; EXIT keeps it; MENU deletes it, the radio carries on, the app sharing its flash sector still opens
- [ ] Menu: hold EXIT on FM RADIO: it asks before deleting it (an app since 1.0.22); a short EXIT on an app still goes back
- [ ] Menu: the version under OPEN
- [ ] After deleting on the radio: install the app again from the page
- \[x\] First flash the build with layout 3: cause of the deletes coming back found (writes went 4 KB too low). The apps damaged before are back after it
- [ ] On an older build the Apps page says to flash once and offers nothing
- \[-\] Menu delete and page delete: the app is still gone after switching off and on (Sean: it came back). If it fails, note the words it shows (`FLASH LEFT ...`, `FLASH ERASE ...`)
- \[x\] Install an app that was deleted: it is in the menu after the restart (Sean: it did not show up)
- [ ] FM RADIO stays open once it plays, with no signal and with the squelch at 1 (Sean: it fell back to the main screen)
- [ ] WATERFALL runs past 42 rows without starting again (Sean: reset after 3 lines)
- [ ] SPECTRUM, WEATHER and MARINE stay open 5 minutes with no call
- [ ] A real call in BREAKOUT, HAM REF or another app: the top bar turns green with A or B, the name or frequency and the strength; you hear it; the app goes on; its own bar is back 5 s after
- [ ] The same in FM RADIO, SPECTRUM and WATERFALL: the picture waits, you hear the call, and 5 s after it the app goes on (WATERFALL with its rows)
- [ ] The same for a call on the other side with dual watch: the bar says that side, and keys in a game don't cut the call
- [ ] PTT during such a call answers on the right side (PTT-A on A, PTT-B on B), the bar is red, the app stays open
- [ ] EXIT and MENU during such a call in SPECTRUM: EXIT closes the app, MENU goes to the main screen
- [ ] Main screen: after a call each side shows how long ago it was (seconds up to 60, then minutes); change channel and back: still there; nothing on a channel not heard; `0` in HEARD clears it
- [ ] TIMER: start it, leave the app: its time takes turns with the battery (3 s battery, 5 s timer) on the main screen, in the menu and in other apps
- [ ] TIMER: the countdown beeps at zero with the app closed, also with the screen asleep; `#` (again) starts it over
- [ ] EXIT is back everywhere: typing, then a page (FM RDS, APRS details and settings, BLE SCAN details), then the app, then the menu page it was opened from
- [ ] EXIT while MORSE or CW BEACON sends: stops; EXIT again leaves. SPECTRUM listening: EXIT sweeps again
- [ ] SYSTEM INFO and BT INFO: only EXIT leaves
- [ ] WEATHER and MARINE: no gap in the sound (Sean: a hiccup every second)
- [ ] After a full flash of the newest commit the page offers no update; a commit without firmware changes offers none either (Sean: it did)
- [ ] The question says what is new; UP and DOWN scroll it
- [ ] Update everything (system and apps): one MENU press, one restart, and it does not ask again after
- [ ] Connect again after an update: no second question for the same thing
- [ ] Install all the others: one restart
- [ ] A write that fails: the radio and the page say why (note the words here)
- [ ] Remove SNAKE: gone from the menu after the restart, all else there
- [ ] Install SNAKE again: it plays
- [ ] Several installs and deletes in one go: one MENU press, one restart
- [ ] The page connects again by itself after the restart (cable)
- [ ] Remove one small app: the one sharing its flash sector still opens (WEATHER and HEARD share one)
- [ ] Update one small app: the same
- [ ] Switch off right while an app is being written: the others still work (its sector neighbour may be gone)
- [ ] Update all apps
- [ ] Update one app
- [ ] Update the system: progress on the screen, then the new build in ABOUT
- [ ] Settings, channels and calibration are the same after it
- [ ] PTT-A + `=` still shows `UPDATE...` after it
- [ ] Pull the cable while an app is coming in: LINK LOST, the radio carries on
- [ ] Pull the cable while the system is coming in: the same
- [ ] Switch off in the middle of INSTALLING UPDATE, then on: it goes on and finishes
- [ ] The same three times, at different points
- [ ] With the battery under 20 %: refused
- [ ] PTT during an update: NO TX: UPDATING
- [ ] A long time without an answer: the question goes away

By Bluetooth (BT SERIAL, press 9). The last try (1.0.0) lost the link after a few seconds; the fix is untried, so check that first:

- [ ] BT SERIAL stays connected for five minutes
- [ ] Connecting shows the apps
- [ ] The question shows on the radio and the link stays
- [ ] Update one app
- [ ] Update the system as a patch
- [ ] Update the whole system (1 to 2 minutes expected)
- [ ] Walk out of range in the middle: the radio carries on

Faster Bluetooth (1.0.9), BLUETOOTH ON, timed before and after:

- [ ] An app and a whole system over Bluetooth from the PC: quicker, no more lines sent again than before
- [ ] The link holds through it, and 5 minutes idle after it
- [ ] When the link stops in the middle, the page connects again by itself and the update goes on
- [ ] With 48 receive buffers (after 1.0.9): long sending as fast as the PC can no longer loses the link
- [ ] The remote's picture and keys are quicker
- [ ] The same from a phone
- [ ] BITCHAT beside it still works

Apps in the external flash (1.0.8). Keep the last cable-installable file at hand.

- [ ] After the system update everything that was in the radio still opens, before anything is moved
- [ ] The Apps page shows two memories; CALC and BITCHAT in the main flash say *Can move*; **Update everything** moves them, HAM REF too; all open after the restart
- [ ] The external flash's data is as before: calibration (power, squelch), channels, settings, power-on picture
- [ ] After the RAM fix for FM transmit (the power-on picture and calibration are read through the shared scratch RAM): the picture shows whole at power-on, HIGH/LOW power and the squelch act as before
- [ ] A build with FM transmit ticked on the web page builds and starts
- [ ] In that build: FM RADIO still receives, with the RDS station name, after transmitting (one RDS ring and 2 KB of the FM heap moved)
- [ ] CALC, BREAKOUT, GLASS opened one after the other: each opens within a second (how long?), the right one, and works
- [ ] The same app again opens at once; after switching off and on too
- [ ] Thirty times back and forth between two of them: never a wrong screen, a hang or a restart
- [ ] Bluetooth on and the remote linked while one is opened: the link stays, or comes back
- [ ] FM radio playing, then an app opened from a key: the sound stops and it opens
- [ ] BITCHAT in the background, BREAKOUT opened and left: BITCHAT is back by itself
- [ ] A message for TEXT or AES TEXT by its calling tone opens it, AES TEXT from the external flash
- [ ] EXIT held on such an app in the menu, MENU: deleted; installed again from the page
- [ ] BUTTON MAP: a key on an app of the external flash opens it
- [ ] All fifteen of ours installed; TASK MANAGER: both bars, the apps with +, MENU opens one
- [ ] Power switched off while an app is being sent, and while one is opened: the radio starts, the app is the old or the new one, or says so
- [ ] The page: an app changed in UV-5R-Mini-Apps is offered within ten minutes
- [ ] An app over 16 KB (RX-P25 1.1, 38 KB) installs from the page and opens (from the big slot); then CALC, then it again: each the right one
- [ ] A system update with a big app installed: afterwards it opens again (it is copied back into the slot)

## 4. Everyday use

- [ ] Dual watch: 2 s on a side after a signal, half a second after a transmission
- [ ] The DW tag goes away while dual watch is paused and comes back
- \[x\] Dual watch while an app is open
- [ ] Fast scan: faster, stops on a signal, doesn't skip weak ones
- [ ] Issue 23: fast scan in VFO on VHF at the default squelch runs quickly again and still stops on weak signals, NRF and NRFB
- [ ] Scan with a signal on one channel and on one VFO frequency (squelch 3): it stops there and stays, with and without a receive tone (before 2026-12-02 it ran past)
- [ ] Another station stops sending: no rush of noise at the end (strong and weak signal, simplex and through a repeater); weak or moving signals are not chopped up
- [ ] Frequency trim (`0xF216`, needs an SDR or a counter): on a radio with `F216 = 9`, the carrier on a known channel moves about +70 Hz at 145 MHz and +210 Hz at 435 MHz compared with the build before; TEXT and AES TEXT still receive on that channel
- [ ] Squelch at 185 MHz (180-199 MHz) opens at the `0xF0C9` threshold less `0xF0F0`, whatever the level, on a radio whose `0xF0F9` differs from `0xF0F0`; below 130 MHz it is the same as before
- [ ] A receive-only channel: a TX crossed out in red on the big line, left of its name or frequency; PTT still says RX ONLY CHANNEL
- [ ] Squelch tag at the right of each side's tags (SQ3), none in the top bar; with two different tones it is only the digit; the DW tag sits by the F
- [ ] Scan: skip a channel while scanning
- [ ] Scan from / scan to in the menu
- [ ] Reverse (listen on the repeater's input)
- [ ] Channel to VFO
- [ ] SHOW A / SHOW B in the menu
- [ ] A call while an app is open leaves the app open, with its state (see the green bar boxes in section 3)
- [ ] Each VFO keeps its own squelch
- [ ] Battery save and sleep; wakes for a call
- [ ] Sleep overnight on a full battery: what BATTERY says in the evening and the morning (before 2026-11-29 the battery was empty by morning)
- [ ] Asleep, no restart: ABOUT does not say RESTARTED after a night (the CPU now stops between ticks, new)
- [ ] Asleep: a key and both PTTs still wake it, the power switch still turns it off, and the cable remote still reaches it
- [ ] Woken by a call, it goes back to sleep about 15 s after the call
- [ ] Asleep with SPECTRUM or WATERFALL open: it sleeps, and a key brings the app back
- [ ] Asleep with FM RADIO or WEATHER open: it plays on
- [ ] First call after a sleep on VHF and on UHF: as strong as before (the receive switches are turned off asleep)
- [ ] Dual watch in SNAKE or BREAKOUT while pressing keys all the time
- [ ] Typing with the keys; `#` switches letters and numbers; caps
- [ ] Power-off with the switch
- [ ] MENU → SYSTEM: BATTERY, BAT SAVE, SLEEP, LOCK PTT, = PRESS, = DOUBLE, = HOLD keep what they were set to before this build, change, and stay after off and on (their code was rewritten for the Tools tab)
- [ ] MENU → SYSTEM → BUTTON MAP: opens, EXIT goes back to its row; = PRESS, = DOUBLE, = HOLD are as they were set before this build
- [ ] BUTTON MAP: an app on LAMP PRESS, A/B HOLD, V/M HOLD, MENU HOLD and the = keys opens; still set after off and on
- [x] Hold `*` 1 s: keys lock, and again unlocks (main screen, menu, in an app). Hold `#` on the main screen: scan. Tap `*`: W/N. Tap `#`: F (Sean, NRF, 2026-12-10: works)
- [ ] BUTTON MAP: A/B, V/M and MENU tapped work as before, also with a hold set; the flashlight key held is still the help page
- [ ] BUTTON MAP: MONITOR on a hold is open while the key is down; with an action on LAMP PRESS the light still works in apps and menus
- [ ] 840–1300 MHz: type `1296*5` MENU, 915000, 840000; UP over 660 goes to 840; something strong is heard (a 900 MHz signal near by); PTT there is refused
- [ ] The same in SPECTRUM and WATERFALL; 18–660 MHz is as before
- [ ] MENU: BANDWIDTH, MODULATION, SCAN MODE, TSCAN SAVE, RX TONE and TX TONE step through all values, both ways
- [ ] Airband AM (issue #60): an ATIS or AWOS is clear, without popping, with AM FIX on and off
- [ ] AM FIX (SYSTEM): airband, near and far stations, on and off: which sounds better; the squelch still opens and closes; the S-meter doesn't jump
- [ ] MODULATION, USB: an SSB station on 2 m or 70 cm (or another radio's carrier, which gives a tone that changes as you tune) with squelch 0; is speech understood
- [ ] USB: UP and DOWN tune by 0.1 to 4 kHz (a 25th of STEP); PTT says NO TX IN AM/USB
- [ ] After USB or AM, FM on the same side and the other side sounds as before, with dual watch too; the spectrum as before
- [ ] USB is still chosen after switching off and on

## 5. Apps

- [ ] WEATHER: finds the strongest channel; keys 1–7, up and down
- [ ] WEATHER 1.1: opens on the strongest channel every time (each read three times)
- [ ] A fading station is no longer cut into pieces: a dip under what was being heard is not cut (2026-12-05)
- [ ] The noise burst after a call is still gone: 100 ms of the level staying 8 dB under what was being heard mutes it, before the chip closes
- [ ] A strong signal is still heard on a radio whose RSSI reads under the squelch's open level: the two are never compared (2026-12-05, it went silent)
- [ ] Squelch 1 opens on a weak station the monitor hears (162.400 read -118 dBm), stays open while it is there and closes when it goes; 2 to 9 open on progressively stronger signals (2026-12-05: no level but 0 opened on it)
- [ ] TIMER: start it, EXIT, open TIMER again: it shows the time still running and keeps counting (the app takes the clocks back)
- [ ] DTMF: hold PTT and press a digit, * or #: the tone goes out while the key is down (1.0.20 sent none)
- [ ] Tones heard locally while transmitting no longer use stock's `REG_48 = 0xB8A2`, which faded the tone out on the
  air on NRFB V0.05 and left a silent carrier (2026-12-17; docs/RE-NOTES.md, "Tones sent while transmitting"). On a
  second radio, each heard for its whole length without fading: DTMF with SIDETONE KEYS (a key held during PTT), the
  roger beep, RICKROLL (`RADIO_TxPitch`), a packet from `RADIO_SendAfsk` (APRS 1.7 on TONE). On the transmitting radio:
  whether the tone is heard on its own speaker, and how loud. NRF and NRFB
  - \[x\] NRFB V0.05, one radio (2026-12-17, e8dd78f by cable system update): DTMF with SIDETONE KEYS heard on a
    second radio; the tester said everything sounded good. Not reported one by one yet: the own speaker, the roger beep,
    RICKROLL, `RADIO_SendAfsk`; NRF not tried
- [ ] An app that transmits (SPECTRUM or a game keys through its own leave, TONECALL): left with EXIT while it is keyed, the
  transmission ends with it, the red LED goes out and receive comes back
- [ ] TX TIMEOUT 0 (unlimited): a PTT held for two minutes is not cut, and the next PTT works
- [ ] TX TIMEOUT 3: a held PTT ends at 45 s; TX TIMEOUT 8: at 120 s, as before (the 60 s ceiling is the app's)
- [ ] An app's transmission (TONECALL, MORSE 1) ends by itself with TX TIME OUT and a beep: at 15 s X TX TIMEOUT when
  that is 1 to 3 (45 s at 3), else at 60 s (so the same at TX TIMEOUT 0 and 8); a PTT pressed under a `ptt_stays` app
  (SIGNAL METER) is still the radio's and keeps TX TIMEOUT
- [ ] FM RADIO's transmitter (`ENABLE_APP_FMTX`, dummy load): a broadcast is not cut after a minute
- [ ] VFO to channel mode goes back to the channel you were on, not channel 1
- [ ] ABOUT and SYSTEM INFO show the release number when installed from a release, the commit otherwise
- [ ] FM RADIO (an app since 1.0.22): opens with 0 on the main screen and from APPS; plays, seeks, RDS, volume, a call over it, plays on asleep, as before
- [ ] FM RADIO: read the name and text on two RDS stations in succession. Check that audio and keys stay responsive while RDS is decoding.
- [ ] KEYS 1.2 (an example, on the page): the KEPT count goes up by one each time it opens — wait at least 5 s after
  the previous save, or the save is refused and the screen's count leads the stored one — and is still there after
  EXIT and a restart (its own two sectors of the external flash); taking it off the shelf removes the count with it
- [ ] KEYS (an example, on the page): PTT and MENU are the app's — A and B count on PTT and the radio does not
  transmit, MENU counts and the app stays, EXIT leaves; with PTT held at EXIT, the radio is still receiving and the next
  PTT is the radio's
- [ ] HEARD: lists calls; MENU goes to one; 0 clears
- [ ] FREQ COPY: frequency and tone of a nearby radio; the tone scan can be left with EXIT; MENU saves
- [ ] MORSE: reads code off the air; typing; 1 transmits; 2 plays; 3 practice
- [ ] CW decode on the main screen: no false letters on noise
- [ ] CW BEACON: one ID, then every 10 minutes
- [ ] APRS: the call sign, position and beacon set before this build are still there
- [ ] APRS: hears packets; sends a beacon that another station hears
  - \[x\] NRFB V0.05, one radio (2026-12-17): two beacons from the APRS app 1.8 of the apps fork (branch `aprs-kiss`;
    it sends its own Bell 202 tones, not `RADIO_SendAfsk`), on TONE, decoded by a receive-only igate and seen on
    APRS-IS. Heard straight from the radio: no digipeater repeated them
- [ ] APRS receive after the FFSK 1200/2400 profile change: repeated beacons without the monitor, and on NRFB (one KD3ABW-1 beacon decoded on NRF V0.27 with the monitor attached, 2026-12-15)
  - NRFB V0.05, debug build 632f58c with the monitor (2026-12-16/17): 3 of 20 Dire Wolf test packets, then a few of
    ~200 strong packets of ordinary traffic overnight, at every profile value tried. Not passing: see RE-NOTES, the
    overnight log under "Tuning it on the air"
  - NRFB V0.05, debug build 56fc2fb in the APRS app's cable TNC mode (2026-12-17): 2 frames from 60 signals of
    ordinary traffic in an hour. Not passing
  - The same, with `!fsk opt` 1, 3 and 7 (`rearm 150`): 6 frames from 51 signals, all from syncs at the signal's
    start, none from the options; with the antenna off (-70 dBm): 0 from 14. Not passing (RE-NOTES, "Tuning it on
    the air")
- [x] APRS receive, debug build: on the same traffic, `!fsk gap 200` against `!fsk gap 0`: whether the repeated words
  (`reps` in `!fsk`, R in `#fsk done G R`) change; G stays near 93 ms (7 words at 1200 bit/s)
  - NRFB V0.05, one radio, debug build 56fc2fb (2026-12-17, 20 minutes each, receive only): 3.6% of words repeated at
    `gap 0`, 2.0% at `gap 200`, 2.7% at `gap 1000`; G 94-98 ms; no more frames. A pause is no fix (RE-NOTES, the gap
    test under "Tuning it on the air")
- [ ] APRS receive over the wire (a radio with the [RX-WIRE](docs/RX-WIRE.md) mod, a debug build, the APRS app's
  cable TNC mode, `!fsk wire 1`, receive only): frames decode from ordinary traffic; `!fsk` shows `mode=2` and
  `lost` 0; `@fsk wire` samples over ms is near 24 (hex); the speaker plays packets as it plays voice
- [ ] The same on a radio without the mod: no frames and nothing else changes; `!fsk wire 0` goes back to the chip
- [ ] APRS 1.9's RECEIVE WIRE (settings, last row) on a radio with the mod: the list's top line says `(WIRE)`,
  stations are listed from ordinary traffic, and it is still WIRE after the app is closed and opened again
- [ ] APRS send through the modem (`SYS_FEATURE_FSKTX`, into a dummy load or on a clear frequency): another station or Dire Wolf decodes the beacon; which order (0-3) it decodes in; the tones on a second receiver (1200/1800 expected)
- [ ] APRS send through the modem: the deviation is close to the tone generator's; the packet is not cut short (`stat`: OK, not NO_DONE or SHORT); NRF and NRFB
- [ ] APRS: OK counts up on real packets in mode M1 (the new receive values)
- [ ] APRS: 2 opens messages; write one, SEND, the screen says IT WAS RECEIVED when the other station answers
- [ ] APRS: a message to you opens by itself; MENU answers it; a numbered one is acknowledged on the air
- [ ] APRS: EXIT steps back: typing, message, messages, list
- [ ] Menu: RX TONE, TX TONE, OFFSET and the rest show their values (Sean: all said 74)
- [ ] SUB-GHZ: decodes a remote
- [ ] SPECTRUM, SIGNAL METER, CHANNELS after the move to modules
- [ ] SPECTRUM (and WATERFALL) show bars and mark a strong signal, with Bluetooth connected and after FM RADIO too (the 3.2 ms settle now in real time)
- [ ] FM RADIO, its presets, and RDS on a strong station
- \[x\] BREAKOUT
- [ ] SNAKE after the move to modules; a new game waits for the first steering key
- [ ] WATERFALL: colours match what is on the air; the marker and MENU tune there; it keeps up
- [ ] FREQ LIST: MENU tunes the VFO
- [ ] MARINE: a channel is heard; `=` ship / coast; UP and DOWN skip to the next valid one
- [ ] ANTENNA: typing a frequency, `*` the factor
- [ ] TIMER: both keep counting while closed; the beep at zero is heard; `#` starts again by itself; PTT leaves it open
- [ ] HAM REF: all four sections scroll to the end
- [ ] SERIAL (an example, on the page): the PC's terminal sees the line MENU sends, and what is typed there counts
  in the app; with the app open, a CHIRP read over the cable still starts (its hello ends the app's session) and the
  radio does not transmit while the cable is in use
- [ ] KEYS (`web/examples`): PTT-A and PTT-B count in the app and do not key the radio; EXIT with PTT held leaves
  nothing transmitting, and PTT does nothing until it is pressed again; after the app leaves, a fresh PTT keys the radio
- [ ] PINS (PC6): an app that claims PC6 as an output drives a meter on pin 34, reads it back, and leaves it an input
  with no pulls after EXIT, after an eviction and after the power switch
- [ ] WIRE (PC6): an app's 24 kHz stream on the soldered wire shows the receiver's audio; it stops on EXIT and does
  not clash with FM or WIRE
- [ ] RF (APP_RF): an app declaring `APP_RF` keys only inside the amateur bands, at the channel's calibrated power,
  and `key off`, RELEASE, EXIT, an eviction, the power switch and a CHIRP session all end in receive; a second request
  while it holds the radio is refused, and so is a request while it holds PC6, the wire or the fast clock; a
  transmission ended by the ceiling, TOT or low battery, and an app that stopped using the session, all leave receive and the
  frequency back (a tick that never returns needs the watchdog, DECISIONS 3)
- [ ] RF sidetone: the beep is heard and CANCEL stops it at once, with no click or held audio; the receive overlay
  refuses every mode but off, and off leaves the squelch as it was
- [ ] CW on MORSE 1.5 with RF revision 2. PTT-A is a dit and PTT-B a dah. Keys 7 and 8 select iambic A/B and swap the
  paddles. Use 4 and 6 for WPM and UP/DOWN to tune. Check the keyed carrier at the displayed TX frequency, local
  sidetone, and the 700 Hz receive beat at the RX frequency before and between marks when starting from an FM VFO.
  Exit and check that ordinary FM audio returns.
- [ ] In standalone WATERFALL, move the marker and press MENU: the main VFO opens at that frequency, also with MORSE
  installed.
- [ ] MORSE with dual watch on: no switching to the other side while sending or hearing; it resumes after 5 s of quiet.
  Paddles plugged in at power-on work.
- \[x\] NRFB, 2026-12-07: the operator confirmed the paddle response fix on CW3 with MORSE 1.5.
- [x] NRFB held-dah bench test at a 144.048 MHz dial setting and 15 WPM on system 02AFBC0C with MORSE 1.10.
  The SDR captured 264 consecutive marks with 320 ms median spacing and no long gaps. The radio keyed 293
  elements over the full hold, handled ten ramp delays past the old cutoff and logged zero PLL or timing faults.
- [ ] Repeat held dits and dahs with the port on NRF and NRFB. Check QSK receive recovery with a weak CW signal.
- [ ] Compare short taps on both paddles in LOCAL and QSK. Hold a paddle through EXIT and check that
  voice PTT waits for the next press.
- [ ] CW without a permit to transmit: a channel outside the amateur bands, a receive-only channel, an erased
  calibration endpoint (`NO CW: CALIB FF`) or low battery each refuses before a mark and the screen says which.
- [ ] While MORSE owns both paddles, send data over the wired cable and check that CW continues. Leave MORSE and
  retry a fresh wired monitor or CHIRP request. A Bluetooth update request should still close MORSE and ask for
  approval with TX off.
- [ ] CW capacity: hold PTT-A at 5 WPM for a minute (60 s ceiling), stop with the TOT, and EXIT mid-mark: each ends
  in receive with the PA off, and EXIT gives the paddles back without a voice PTT
- [ ] RF timings: `prepare` then `key` on a bench radio shows the CW build's 4 ms ramp down, 1 ms dead time and 5 ms
  settle (the requested 10 ms gap; the host test uses a stub clock), and the PA is off; the display and link are not
  deferred because the real-time session is refused (DECISIONS 9.2), so this box only confirms the PA and receive timing
- [ ] PERF: measure the timer's rate at level 1 on a radio (SYSTEM_Ms against a stopwatch; the arithmetic is
  2.5 MHz, bcast.c measures its own), set `PERF_FAST_MEASURED`, then level 1 makes the app's timing faster and level 0
  puts it back; with the level on, it is refused while BT SERIAL is connected, while CHIRP programs, while an update
  runs and while the wire samples; leaving the app, a call, programming taking the radio all restore the clock
  as voice again; the power switch still turns the radio off with the app open
- [ ] DODGE: keys are fast enough to play; MENU plays again
- [ ] REFLEX: green comes at random; the time looks right

- \[x\] POWER TEST (`tests/powertest_app.c`): 1 LATCH, 2 SWITCH, 3 HANG (2026-12-01: POWER STAYED ON, OFF BY SWITCH, STOPPED AT 4.0 S)
- \[x\] POWER TEST: 5 STAY ON: the radio keeps running with the switch off (2026-12-01)
- [ ] POWER TEST: 5 STAY ON: it goes on when it is switched on again; left alone, it is off after 60 s
- [ ] POWER TEST: after it the radio's name, channels and settings are as before
- [ ] Battery empty (6.0 V or less, half a minute): EMPTY: KEY = 5 MIN and beeps; a key: on for five minutes more
- [ ] No key: half a minute later it is dark and silent; a key or PTT shows BATTERY EMPTY and the voltage for five seconds
- [ ] Dark: the power switch turns it off; switched on again with the battery still empty: a minute, then dark again
- [ ] Dark, charger in: it starts by itself some time later (6.40 V for ten seconds); ABOUT does not say RESTARTED; settings as before
- [ ] It never says EMPTY on a battery that is not: transmitting at high power with the battery low, a day's use
- [ ] The voltage it shows against a meter; what it draws while it is dark; the pack's voltage after a night of it
- [ ] POWER TEST: 4 RUNDOWN keeps the lowest voltage and the time, also asleep and over a power-off
- [ ] Wire rate and battery reading (system update, wire needed): P25 listening for a minute plays the voice without gaps; the battery still reads right during and after
- [ ] P25 1.5: a real P25 transmission decodes and the voice is heard on the speaker (tried with a test signal from a UV-K5 only, counted, not listened to)
- [ ] DMR 1.2: a real DMR transmission shows the colour code and caller, and the voice is heard (with a UV-K5 test signal the radio played about half and did not read the caller)

## 6. Computer and phone

- [ ] Web remote by cable: the real picture with colors, keys, long press
- [ ] Web remote by Bluetooth
- [ ] Web remote by cable: the screen follows at once; the radio stays quick (games, scan, menu) while it is watched
- [ ] Web remote by Bluetooth: the same
- [ ] Web remote: press a key many times fast: every press counts
- [ ] **PTT-B does not key by itself** while you spam keys in the remote, during an update, or with the cable just plugged in (use a dummy load)
- [ ] PTT-A and PTT-B still key at once, with and without the cable, on the main screen, in SPECTRUM and in WATERFALL
- [ ] PTT-A and PTT-B let go: transmit ends at once
- [ ] TASK MANAGER, APPS: each app shows its version and size
- [ ] Tools tab by cable: every setting shows the value the radio has; change a few of each kind, look in the menu, switch off and on
- [ ] Tools tab by Bluetooth: the same
- [ ] Tools tab: change RX tone while on a channel: it does; CH NAME and SCAN ADD are listed, and work
- [ ] Tools tab: change the squelch and frequency while dual watch is on: the right side changes
- [ ] Tools tab: change something while the radio sleeps: it wakes and takes it
- [ ] Tools tab: APRS and FM settings show up in the apps; a call sign set in the app shows on the page
- [ ] Tools tab: reading all settings doesn't make receive audio stutter badly
- [ ] Tools tab: a radio with a build from before it: the page says to update the system
- [ ] Tools tab: while scanning, in an app or in the menu it says why it can't; delete APRS and its settings are gone
- [ ] Tools tab: read, upload and remove the power-on picture (cable, then Bluetooth); it shows at power-on; pull the cable in the middle, then upload again
- [ ] The site on a phone: the bar at the bottom, the apps list, the remote's screen and keys in one view, the Tools settings
- [ ] On an Android phone by Bluetooth: connect, keys, hold a key, install an app
- [ ] CHIRP read and write by cable, then by Bluetooth
- [ ] Power-on picture from the flash page (the older way, cable only): send, read back, remove
- [ ] Flash stock V0.27 from the page, and your own `.ufw`
- [ ] BT SCAN, BT BEACON, BT INFO after the move to modules
- [ ] Pairing with a phone
- [ ] Rescue mode: ABOUT, `*`: the PC sees the USB device
- [ ] AUDIO LINK (wire needed for analog): Remote page by Bluetooth, Listen: an open squelch on the main screen plays on the phone; closed is silent
- [ ] AUDIO LINK: MODULATION RX-P25 or NXDN48: only the decoded voice plays on the phone, no hiss between calls
- [ ] AUDIO LINK: the app's MENU turns it on and off; EXIT keeps it sending; open SPECTRUM or another app: no clicks, the app still works
- [ ] App cache: open 6 installed apps in turn, then again: the second time each opens at once (no copy); power off and on: still at once
- [ ] App cache: BITCHAT in the background, then open 8 other apps one after another: BITCHAT still gets messages
- [ ] App cache: an app installed before 1.0.19 still opens (or asks for an update); update it from the Apps page: it opens
- [ ] App cache: a system patch while apps are cached in the big slot: they still open after it
- [ ] AUDIO LINK by cable with the DMR app decoding: the voice plays without gaps (before 1.0.20 about a quarter of it came through)
- [ ] DMR app with BLUETOOTH OFF: a call plays on the speaker and the radio doesn't restart; the same with NXDN and P25
- [ ] AUDIO LINK by cable: Listen plays too; the remote's screen still follows while it sends

## 7. Off by default, or another radio

- [ ] FIND HUB: the key from the Tools page goes in with the app open (cable); without it open the page says so
- [ ] FIND HUB: typing a key on the radio; the key is still there after off and on, and after changing settings many times
- [ ] FIND HUB: the radio shows on a BLE scanner app 5 s a minute, with the app closed, asleep too; nothing hangs when Bluetooth goes on and off for hours
- [ ] FIND HUB: receive, dual watch, FM RADIO and the other Bluetooth apps work as before while it is on
- [ ] FIND HUB: a place shows up in GoogleFindMyTools
- [ ] FIND HUB: how much sooner the battery is empty with it on
- [ ] TEXT, between two of ours: a message arrives and shows as delivered; a long one (two parts); SYNC, OK and BAD count
- [ ] TEXT 5RM with a radio that has jakegarrett13-afk's mod, both ways
- [ ] TEXT K5 with a UV-K5 that has UV_K5_playground, both ways
- [ ] TEXT: ready messages, reading, no answer (8 tries, then `!`), EXIT stops it, PTT talks in it, the receiver is as before after EXIT
- [ ] Radio name: after the update the radio has one (MENU, SYSTEM, RADIO NAME), another on a second radio; the same after switching off and on
- [ ] Radio name: changed on the radio and on the web page's Tools tab; kept after switching off; channels, settings and DTMF codes are as before
- [ ] Radio name: BT SERIAL, BT CHIRP and BT BEACON show up under it on a phone
- [ ] TEXT: messages start with the name; 3 leaves it out; TEXT still opens after the update (its place in the flash moved)
- [ ] TEXT 1.4: the list is still there after EXIT and opening it again, and after switching the radio off and on; 0 clears it for good; deleting the app deletes it
- [ ] AES TEXT: installs from the Apps page, under Digital; an older AES TEXT is replaced
- [ ] AES TEXT, into dummy loads only: it opens (the AES block passes its test), two radios with the same password read each other, another password shows nothing
- [ ] AES TEXT, dummy loads: 3 changes the speed on both; which of 150 to 4800 baud get through, and which are the most reliable
- [ ] AES TEXT, dummy load and a meter: LOW and HIGH power
- [ ] AES TEXT, dummy loads: with CARRIER 500 the first message is heard; with none, is it?
- [ ] AES TEXT, dummy loads: three radios: both others answer, names show; 4 gets what a radio missed
- [ ] AES TEXT, dummy loads: two servers joined on one radio, messages from both and from several channels arrive; unread numbers, `*`, the line that says where
- [ ] AES TEXT: the servers are there after switching off and on; leaving one takes it away for good
- [ ] Make an app (web page): HELLO as it is, over the cable: it is in APPS after the restart and works; installed again with a change it replaces the old one
- [ ] Make an app: over Bluetooth; DICE and WATCH; deleted on the Apps page and in the menu; every other app still opens
- [ ] Make an app: an app with an endless loop in `tick`: the radio restarts, the app can be deleted
- [ ] Apps from other people: add a GitHub repository, install one app and then another, both open; Sync after a version was raised, Update
- [ ] Apps from other people: Update for several at once, one MENU press; Delete; a wrong link says what is wrong
- [ ] Extra apps: one installs from the Apps page and opens; EXIT leaves each and the radio receives as before
- [ ] GLASS: a strong station shows in its place; 1-7 change the band, MENU tunes to the peak
- [ ] LEVEL: readings 1 to 4 kept, the difference in dB makes sense with two antennas
- [ ] SAT: a real pass heard from rise to set; the Doppler shown goes from + to -
- [ ] MDC ID: a radio that sends MDC1200 is shown with its number (HEARD goes up without GOOD: bit order or tone is wrong, say so)
- \[x\] TRUNK (the old P25 app, now RX-P25) opened and searched; no 800 MHz signal gets to the chip: every channel reads -132 dBm, the noise at 451 MHz -101 (2026-12-01). Its decoder read a live control channel from an SDR recording
- \[x\] RX PATH (`tests/rxpath_app.c`, made on the page): which path, tuning and gain shows the most DB on a channel that is always there (one NRF radio: tuned to a third, about +2.5 dB on one control channel and +1.2 dB on another, gone 25 kHz away; far from the 14 dB TRUNK needs)
- [ ] RX PATH again with real 20 ms waits (those in the run above were about 3 ms: `SYSTEM_DelayUs` is several times too short at 120 MHz): the same result
- \[x\] RX REG 1.1 (`tests/rxreg_app.c`, made on the page): tuned straight to a channel that is always there above 800 MHz (one NRF radio: +2.6 to +3.8 dB on one control channel with the UHF front end, +3.6 to +4.8 with the narrow filter, less 5 kHz off, 0 with the VHF one; no other setting beats BASE by more than 0.1 dB; EXIT gives back normal receive)
- \[x\] CPU RX 1.1 (`tests/cpurx_app.c`, made on the page): tunes a broadcast station by hand to the FM code's own level; how low the VCO goes (one NRF radio: about 3830 MHz, up to 4400 or more, so straight to 800 MHz is out of reach with N 1; the 5th and 7th harmonics show no more at 869 to 894 MHz than beside it; the 9th shows the broadcast stations)
- \[x\] CPU RX 1.2 (one NRF radio): the VCO goes up to about 4675 MHz; N 4 with the 3rd harmonic locks up to 874 MHz and shows no phone masts at 870 to 874; nothing of a weather station with N 6; no 6 MHz wide television at 482 to 547 or 192 to 217; single peaks in the 500 and 800 MHz bands come back in a second run, but are wider than a 3rd harmonic's signal could be when tuned 300 kHz off
- \[x\] CPU OOK 1.1 (`tests/cpuook_app.c`, made on the page): N stays near 0 with no remote (one NRF radio: yes on the 3rd harmonic; the 5th harmonic and 162.4 to 163.6 MHz straight count pulses with none there, and a hiss learnt on one way spoils the next); a 315 MHz remote held next to the radio shows pulses (no: two minutes on the 3rd harmonic, both sides, 0 and 1 pulses and the same level)
- [ ] `tools/cable_bridge.py`: the radio on a laptop's cable, `radiomon.py` and an app's installation from another PC
- [ ] FM RADIO on a strong and a weak station, 10 minutes with no call: it never leaves by itself (the BK4819 now listens all the time, FM's noise may look like a call); a short call is heard, also on the other side with dual watch
- [ ] PC INSTALL on APPS+SYS: a system update by cable without MENU; deleting still asks
- [ ] PC INSTALL (power on with `=` held, MENU → SYSTEM): set to APPS with the radio's keys it stays over power-off; the cable then puts an app in the external flash without MENU; a system update and deleting still ask
- \[x\] PIN LOOK 1.2 (`tests/pinlook_app.c`): MENU, cable out, quiet, then talk: PC6 does not move while PA1 does (one NRF radio: PC6 512 throughout, PA1 0 then 457)
- \[x\] FLAT AUDIO 1.1 (`tests/flataudio_app.c`): keys 1 2 3 switch the receive filters off, 4 the audio's kind; recorded through a K1-to-TRRS cable, the noise gets wider (one NRF radio)
- \[x\] P25 CPU (`tests/p25cpu_app.c`, `python tests/p25cpu_make.py`, `python tests/p25cpu.py send`): a P25 recording sent over the cable decodes as on the PC; with the float unit about 20 % of the CPU (one NRF radio)
- \[x\] P25 LIVE 1.1 (`tests/p25live_app.c`, `python tests/p25live.py`): with the receive-audio wire to PC6, blocks at 24 000 a second reach the PC: quiet is flat, receiver noise is strong and reaches below 300 Hz (one NRF radio)
- [ ] P25 LIVE `live`: a strong P25 signal decodes on the radio from the wire (tried only on a weak 800 MHz one: nothing, and 14 % of the samples missed)
- [ ] The PC6 guard: after the system update the radio starts and works as before; with the wire, the speaker sounds the same
- [ ] The wire sampler (`WIRE_Start`, Timer 1): RX-P25 decodes for minutes with MISSED near 0; the keys, the screen and the battery reading go on; EXIT, then the radio as before
- [ ] RX-P25 (the wire and a system with `WIRE_Start`): MENU on a P25 control channel in VHF or UHF: NAC, SITE and MSGS count; 2 sweeps and finds it
- [ ] RX-P25: 3 follows a call to its voice channel, shows its talkgroup, comes back when it ends; ENC on an encrypted one
- [ ] RX-P25: `!app p` streams voice frames to the PC during a call
- [ ] RX-P25 1.1: the voice of a clear call on the speaker, no PC; the volume knob sets it; the raw buzz quiet under it; `!app s` gives voice, us, max
- [ ] Sound from an app (`FMRX_PcmStart`): stops when the app ends; FM RADIO and the key beeps as before
- [ ] NXDN48 1.0: MENU on an NXDN control channel shows its site; 1 scans the memory channels; 3 follows a call
- [ ] NXDN48: the voice of a clear call on the speaker, no PC; `!app s` gives voice, us, max (each frame under 20 000 us)
- [ ] MODULATION set to NXDN48 (1.0.11): the main screen shows NXDN48 in the tags; a call on that frequency is heard decoded; the raw buzz stays quiet
- [ ] The same with RX-P25 on a P25 frequency
- [ ] With a mode set: opening an app and leaving it, changing the frequency, sending, switching off and on: the mode comes back by itself, the radio as before
- [ ] MODULATION back to FM: the radio sounds as before (squelch, volume, the filters)
- [ ] Channel settings follow the channel: set MODULATION (e.g. NXDN48), STEP and SQUELCH on a channel, CH SAVE; another channel and back brings them; the VFO keeps its own (VFO on P25, a channel on FM: VFO/MR switches the mode)
- [ ] A channel saved with a mode while DUAL WATCH is on: the bottom line says DW PAUSED: NAME, and the mode plays
- [ ] Channels from CHIRP or stock (no settings of ours): AUTO, no mode, the side's step and squelch; CHIRP still reads and writes them
- [ ] VFO/MR to channels and back: the VFO is where it was tuned, not the channel's frequency (both sides; also after power-on in channel mode)
- [ ] Typing 462.5625 (4625625, MENU) and 446.00625 (44600625) tunes there; 146520 and a pause still works as before
- [ ] POWER: HIGH, LOW, OFF; OFF refuses PTT on that channel, is kept with the channel, and CHIRP reads it as duplex off; the POWER key only switches HIGH/LOW
- [ ] Two radios with BLUETOOTH ON: each shows under its own name on a phone (BT SERIAL open), and each pairs on its own; a phone paired before needs to forget the radio and pair again once
- [ ] Web page installed as an app: Bluetooth stays connected when switching Apps, Remote and Tools
- [ ] BLUETOOTH ON and MODULATION NXDN48 (or RX-P25): the mode starts (before: MODE DID NOT START); a phone on BT SERIAL meanwhile still works
- [ ] A mode with DUAL WATCH on: the DW tag goes while the side has a mode, and the mode plays (before, dual watch kept it off without a word)
- [ ] When a mode can't run, the bottom line says why once (MODE OFF: SCANNING, UPDATE WAITING, MODE APP NOT THERE, ...)
- [ ] RX-P25 1.3 / NXDN48 1.2 as a mode: a call shows `TG ... FROM ...` (or `GRP ...`) on the main screen's bottom once, not on every frame; an encrypted one says ENCRYPTED in yellow
- [ ] NXDN48 1.3: a 10 s call gives far more voice frames than 1.2 did (Sean saw 28 of about 500); `!app s` after it: lich and sacch mostly good, few bad. Between calls the speaker stays quiet (fewer false frames from noise)
- [ ] System 1.0.16 with NXDN 1.4 (was NXDN48): MODULATION lists NXDN48 and NXDN96; each runs as the mode and its name shows on the main screen; a channel saved with NXDN96 comes back as NXDN96, and so does the VFO after a restart
- [ ] NXDN 1.4 as an app: MENU listens until MENU again, the counts change while it listens; UP / DOWN tune (the frequency on the top line), listening goes on there
- [ ] 1.0.18: more than 32 apps installed (small ones), all in the menu after a restart
- [ ] 1.0.18: an app numbered over 39 (installed after 30-39 were taken) on a BUTTON MAP key, kept after power-off
- [ ] 1.0.18: BITCHAT going on in the background stays on while SNAKE, SUB-GHZ or another installed app is open (BITCHAT installed again after the system update: it moves to the big slot)
- [ ] 1.0.18: with APRS installed, the Remote page lists the APRS settings (call sign, SSID, icon, beacon, position) and changes them; without it, none
- [ ] 1.0.18: an update over Bluetooth carries on when the link drops for a moment (walk away and back while it sends)
- [ ] Apps moved to the apps repo (1.0.18): after the system update, MENU -> APPS has only WEATHER and HEARD (and FM RADIO); the Apps page offers SPECTRUM, SIGNAL METER and the other 18 to install, and no install or delete for WEATHER, HEARD, SYSTEM INFO; installed SPECTRUM opens from F+5; APRS on MODULATION; TIMER keeps counting after EXIT; BT CHIRP with CHIRP
- [ ] TX POWER follows the channel: on a channel set OFF, go to another channel and back: still OFF (no transmit); LOW the same; set HIGH again: it transmits on its receive frequency
- [ ] Squelch follows the channel: on a channel, change SQUELCH (menu or the SQL keys); another channel keeps its own; back on the first, it has the new one; VFO/MR back to the VFO brings the VFO's own. The same for STEP and MODULATION
- [ ] P25 1.4 (was RX-P25): UP / DOWN tune while it listens (MENU) or stands still
- [ ] After installing NXDN and P25: delete the old NXDN48 and RX-P25 apps; MODULATION then lists only the new names
- [ ] MODULATION set to APRS on the APRS frequency: the packet sound is off; a station heard shows on the bottom with distance and direction (your position set) or what it sent
- [ ] APRS mode: a message to you shows `MSG FROM ...` with the envelope, is acknowledged on the air, and is unread in the APRS app
- [ ] APRS mode with BEACON set: the beacon goes out on time, with no CTCSS tone or PTT ID on it, and waits while someone else is on the channel
- [ ] APRS mode: open the APRS app: the stations heard meanwhile are on its list; leave it: the mode comes back
- [ ] FSK LOOK (`tests/fsklook_app.c`, driven over the cable): the level on a busy and an empty frequency differ; sync words found on a known 1200 bit/s FSK signal, none on an empty one
- [ ] CPU LAB 1.1 (`tests/cpulab_app.c`, made on the page, driven by `python tests/cpulab.py COM4 map out.json`): the sweep runs from 66 to 1160 MHz; what stands out, with the antenna on and off
- [ ] P25 FM (`p25fm` in UV-5R-Mini-Apps, needs a system with `FMRX_Tap`): it starts, the sound of the FM receiver is there, the keys still answer, EXIT gives back the radio and the key beeps
- [ ] P25 FM on a P25 signal in the FM band (a test transmitter): FRAMES counts; on a control channel above 108 MHz: whether FRAMES ever counts
- [ ] TONECALL: 1750 Hz opens a repeater that wants it (into a dummy load first); refused outside the TX lock
- [ ] CALC, METRONOME, MINES: played with; the metronome is steady
- [ ] Apps page: a 1.0.3 radio is offered 1.0.4; "Update everything" puts it in and the radio starts; then BITCHAT installs (or says what to delete)
- [ ] **The crystal fix (after 1.0.5), first of all:** BT SERIAL shows on this PC's scanner, which never heard the radio; nRF Connect shows its service 6E400001 and stays connected for a minute
- [ ] **The link fix (after the crystal fix):** BT SERIAL with a phone and with Windows: connected for five minutes; after disconnecting, it can be found again without EXIT
- [ ] The link fix: BT SERIAL, 9 REMOTE: the web remote by Bluetooth shows the screen and presses keys; the radio doesn't hang
- [ ] The crystal fix: FM RADIO: a weak station sounds the same or better, and RDS
- [ ] The crystal fix: pairing (press 5) with a phone and with Windows
- [ ] Paired-only builds (the default): BT SERIAL from an unpaired PC is refused ("insufficient authentication"); after 5 and pairing, with the code typed on the PC, it links and installs an app
- [ ] Apps page on a radio flashed elsewhere (a release): "Update everything" says it is building the system the radio runs and sends about 30 KB, not the full cable flash; the radio restarts on the newer system
- [ ] Apps page from a second browser, on a radio the first one flashed with switches off their defaults: the log says the switches it read from the build name, and it sends a small patch, not the whole system
- [ ] A build name carrying a compiler id the site does not publish (`v1.0.21-web-<other>`): the page names the missing id instead of building; with that compiler kept (`mksite.py --toolchain-keep <dir>`) the same radio is rebuilt and patched
- [ ] SLEEP NOW and waking with BT SERIAL's link, with BITCHAT and with BLUETOOTH on: no restart (1.0.5 and before restarted)
- [ ] MENU, BLUETOOTH, BLUETOOTH ON: the phone finds the radio by name, asks for the code the radio's main screen shows, and the remote works
- [ ] The radio off and on: Bluetooth is on again and the page connects without pairing
- [ ] After two minutes: a BLE scanner shows no name, and another address a quarter of an hour later; the paired phone still connects
- [ ] A phone that isn't paired: no remote, and it is dropped after 20 s
- [ ] BLUETOOTH ON and BITCHAT in the background together: both work for half an hour
- [ ] BLUETOOTH ON: how much sooner the battery is empty
- [ ] The page installed on an Android phone: it asks, opens on the remote control, starts without a network
- [ ] Installed app: radio off, or walk away and come back: it connects again by itself; screen of the phone off for ten minutes, then back
- [ ] Remote page refreshed while connected by cable: it connects again by itself; after Disconnect it does not; the cable pulled and put back: it connects again
- [ ] Remote page refreshed while connected by Bluetooth: it connects again by itself, or says that this browser cannot (say which browser)
- [ ] The letters on the remote's keys match what the radio types
- [ ] Charger plugged in on the main screen, radio quiet: within ten seconds the battery in the top bar has a bolt; pulled: it goes
- [ ] The same with the screen dark, with percent or volts shown (green), with Bluetooth on, with the battery nearly full, with another charger
- [ ] Charger in while a station is heard, while an app is open, or before switching on: the bolt comes in three to ten minutes (or not: say so)
- [ ] No bolt without a charger in a day's use: after transmitting, FM radio, flashlight, scanning, sleep
- \[x\] SLEEP NOW, then the charger in: the screen comes on (2026-11-30)
- [ ] It comes on within half a second (a second while it listens), with the bolt; it sleeps again by itself; pulled: it stays asleep, the bolt is gone at the next wake
- [ ] CHG SLEEP OFF (SYSTEM) and SLEEP 1 MIN, charger in: still awake after two minutes; pulled: asleep a minute later (15 s if the charger had woken it)
- [ ] The same with the charger pulled while an app is open: it still goes to sleep later
- [ ] CHG SLEEP is kept over power-off; with it OFF, SLEEP NOW still sleeps while charging
- [ ] Charging with the bolt, then an update (a restart) with the charger left in: the bolt is there again after ten seconds
- [ ] Asleep for a night without a charger: the screen does not come on by itself
- [ ] Screen dark but not asleep, charger in: the light comes on within ten seconds
- [ ] On an iPhone's home screen: opens on the remote control and says that Safari can't reach the radio
- [ ] Top bar: Bluetooth's sign, blue with a link, grey while waiting, gone when off; on the main screen and in apps; F still shows instead while on
- [ ] BT SERIAL, remote control linked, EXIT: the link stays and the remote works on every screen; it opens FM RADIO and comes back after it; five minutes after the PC goes, Bluetooth is off
- [ ] BITCHAT 3.1 (C++): installs over 3.0; public chat, private chat and the background work as before
- [ ] Make an app: COIN (several files) and BALL (C++) build, install, open and close on the radio
- [ ] BITCHAT 3.0: installs on the new system; opens in a second or two; the public chat works as before, with a phone
- [ ] BITCHAT 3.0: 2, MENU on the phone's name, write: the phone shows it as a private message; the radio's line ends in + and then ++ (say iPhone or Android)
- [ ] BITCHAT 3.0: a private message from the phone: shown with *, a higher beep; the phone shows delivered, and read once the chat is on the screen
- [ ] BITCHAT 3.0: 2 in the private chat: THEIRS and OURS are what the phone shows as fingerprints
- [ ] BITCHAT 3.0: the phone app closed for good and opened again: the next private message still arrives, either way
- [ ] BITCHAT 3.0: a private message in the background: envelope, beep; read only after the app is opened
- [ ] BITCHAT 3.0: two radios: a private chat, each reads the other; a third one between them shows nothing of it
- [ ] BITCHAT 3.0: the links hold while keys are agreed on (about a second), nothing restarts
- [ ] BITCHAT 2.5: EXIT, then a message: screen on, three green blinks, a beep, the envelope; opening BITCHAT shows the message and the envelope goes
- [ ] BITCHAT 2.5 in the background: receive, transmit, scan, dual watch and games as before; FM RADIO, BLE SCAN and BT SERIAL work, and it links again after them
- [ ] BITCHAT 2.5: AES TEXT or SUB-GHZ open meanwhile: both work, BITCHAT starts anew after them; 9, EXIT: it ends
- [ ] BITCHAT 2.5: how much sooner the battery is empty with it in the background
- [ ] TEXT 1.2, two radios: the other on its main screen: a message opens TEXT there and arrives; asleep, with dual watch on the other side, with a CTCSS tone; it closes by itself when nothing comes; 4 turns it off
- [ ] AES TEXT 2.1, dummy loads: a message opens AES TEXT on the other radio's main screen; after `*` it arrives
- \[x\] BITCHAT 2.2: a message while the screen is dark: the screen comes on, three fast green blinks (Sean, 2026-11-29)
- [ ] BITCHAT 2.2: a message while the radio sleeps: the screen comes on, three fast green blinks, a beep; a key then works at once
- [ ] BITCHAT 2.3: each person's messages in a colour of their own, on every line of them; what the radio says is grey
- [ ] BITCHAT 2.2: the phone's name stays (not ?199C) after ten minutes linked
- [ ] BITCHAT 2.0: installs after the page says what to delete; opens at once and says LOOKING FOR OTHERS
- [ ] BITCHAT 2.0: one radio and a phone with Bitchat open: they link with nothing to do on either; a message each way; say iPhone or Android, and what the bottom line says
- [ ] BITCHAT 2.0: two radios, no phone: they find each other (how long?), a message each way
- [ ] BITCHAT 2.0: two radios and a phone that only one of them reaches: messages go through
- [ ] BITCHAT 2.0: two phones at once, out of each other's reach: the radio passes messages on
- [ ] BITCHAT 2.0: the radio's name shows on the phone; 3 changes it everywhere; stays linked for five minutes; comes back after going out of reach
- [ ] BITCHAT 2.0: after EXIT the radio receives as before, and BLE SCAN, BT SERIAL and BT BEACON work as before
- \[x\] FM broadcast transmit (`ENABLE_APP_FMTX`), into a dummy load only
- [ ] `ENABLE_DEBUGGING=1` build starts
- \[-\] NRFB radio (stock V0.04): flash from the page with NRFB picked, then the same list from section 1. A user did: it starts, CALIB OK ([issue 1](https://github.com/MegaTheLEGEND/Open-UV5R-Mini/issues/1), 2026-12-03); the rest of the list not reported yet
- [ ] NRFB: the microphone is as loud as on stock V0.04 (the 6-bit gain), and the V0.04-only init registers did not make receive or transmit worse
- [ ] NRFB (test build `nrfb-rxtx`, on Clear, V0.05): receive and transmit set-up as stock V0.04 (REG_4F per band, 47, 43, 52, 51, 25, 24). In SDR Workbench against `nrfb-filters` and against stock on Black: a weak station on 145 and 435 MHz (and one outside the ham bands, such as airband or 400 MHz) is received as well or better; transmit deviation (wide and narrow) is as stock or nearer; a CTCSS tone (88.5 and 131.8 Hz) is sent at the right frequency and a station using it opens the squelch; DCS normal and inverted are both sent and decoded between this radio and a second one; DTMF still decodes; DTMF and call tones transmit (the `REG_24` value for them is unconfirmed); transmit start: with the debug build's register view, `REG_52` reads the tone's value after PTT with CTCSS and 0 with DCS
- [ ] NRFB (test build `nrfb-filters`, on Clear, V0.05; Clear's filter bytes are all 0, so set 0: `54/44 = 9009`, `55/45 = 31A9`, `75/74 = F50B`): receive on a weak station on 145 and 435 MHz is as in `nrfb-init` or better, no new noise or deafness; check the filter registers in the debug build's register view: the six read as above
- [ ] NRFB (test build `nrfb-init`, on Clear, V0.05): the BK4819 start-up values are stock V0.04's. In SDR Workbench against the build before: a weak station on 145 and 435 MHz is received as well or better, and transmit deviation on the SDR is as before or nearer stock; CW and AM FIX (airband) still work
- [ ] NRFB: back to stock V0.04 from the page
- [ ] Receive (1.0.22): a station that gets much weaker mid-transmission but keeps the squelch open is still heard
- [ ] RF chip `0x4829` (Black or Clear; the key test shows `REG_00`): after this build, APRS receive from another radio hears packets; voice receive on a weak station is no worse than before; TEXT with the messaging fix later. On Green (`0x4819`) nothing changes
- [ ] NRFB V0.05: flash from the page with stock V0.05 picked: it starts, CALIB OK, receive and transmit
- [ ] NRFB V0.05: update mode again (PTT-A + `=`), a second flash works, and back to stock V0.05 from the page
- \[x\] ABOUT shows the stock base on NRF V0.27, NRFB V0.04 and NRFB V0.05, including after an Open to Open update: one radio of each (2026-12-14, this change on upstream `91d9bc2`)

## 8. Menu pages (the flicker when a page changes)

- \[x\] NRF (this radio, 2026-12-06, `fee54e6-web-9269a36c-c5e5edf`): a page change paints over the old one; scrolling one row and five; EXIT back to the main screen; the apps as before
- \[x\] NRFB (samuelson's radio, 2026-12-05, as reported in the pull request)
- [ ] Both kinds, a long menu: hold DOWN at the last row and at the first, and MENU on a page: nothing on the panel is left from the page before

## 9. Flasher, either kind

- [ ] `python tools/uv5r_flasher.py --radio nrf` and `--radio nrfb` on a radio of each kind: the kind is named before anything is sent, and a file of the other kind is refused
- [ ] The same for a `.json` patch: an image that is not MM9PDY's to-stock one is refused for its update mode
- [ ] Flash page, step 1: Flash stays off until the hardware question is answered; V1.0 or other shows the no way back
      warning and can still be flashed
- [ ] Flash page: V1.0 or other ticks Swap PTT-A and PTT-B under Features, V1.7 unticks it
- [ ] A hardware V1.0 radio with Swap PTT-A and PTT-B built in: the large PTT keys side A and the small one side B, KEY
      TEST and apps agree, and update mode is still entered with the small PTT + =

## Zones

Needs a zone table in the radio (MM9PDY's MMZ1 format, written over the programming cable).

- [ ] MENU, SCAN, ZONE: lists ALL and each zone with a channel; A and B keep their own
- [ ] UP, DOWN and the channel scan stay in the zone; a channel typed by number still works
- [ ] Delete some channels from the radio while they still belong to the selected zone. UP, DOWN and scan stay responsive and skip the deleted slots.
- [ ] The small line shows the number and the zone name
- [ ] The zones of both sides are still selected after a restart
- [ ] CHIRP upload and download afterwards: channels and the zone table are as before
- [ ] ZONES app (Apps page, system with the zone table; open it from BUTTON MAP): it lists ALL CHANNELS and each zone, MENU puts the selected side in the zone, V/M lists the zone's channels, EXIT leaves. Switch sides on the main screen and do side B
- [ ] ZONES with the side on a VFO: it says so and changes nothing
- [ ] TEXT 1.9 (Mini mode), dummy loads, on a radio with calibration byte `0xF216` in 0-7 or 9-16 (8 and 17-255 give no trim): update to system 1.0.24 or newer. Both TEXT and AES TEXT 2.8 start at -550 Hz from the channel and retune up to +/-1200 Hz on retries. Immediately after opening the app, before a retry retunes it, read REG_38 and REG_39 using a debug build and remote link (`bk 38`, `bk 39` in `radiomon.py`). REG_39 is the high word and REG_38 the low word, in 10 Hz units. Compare with the same app, mode and offset on a radio with trim byte 8, or calculate the expected frequency: the trim is about (byte - 8) x 0.5 ppm, applied after the app offset. A message arrives both ways with a radio whose trim byte is 8, including on a channel at 435 MHz, where the largest trim is about 1.7 kHz. The AES TEXT 2.8 half is for someone licensed to try it, on dummy loads.
- [ ] TEXT 1.7 and AES TEXT 2.6 on two radios: a message gets its = mark (the other radio answers) when the channel is a little noisy; the microphone stays off while it sends, also on an NRFB radio, and works again after

## CPS (Tools, channels)

- [ ] One connection: connect by cable at the top, then Read radio; with nothing connected the page says to connect there, and a file still opens and edits
- [ ] Connected by Bluetooth: the page says the CPS needs the cable, and Read and Write are off
- [ ] While Read or Write runs the remote's polling and Listen are off; after it, also after an error or a cancel, they come back
- [ ] The table: one line a channel (#, name, receive, transmit or offset, tones, power, width, scan, zones); the header stays while only the table scrolls
- [ ] Click, Shift click and Ctrl click select; double click on name, receive or transmit edits that cell; Enter or a double click elsewhere opens the editor beside the table
- [ ] The All filter with all 999 places: the table scrolls without a pause and the page does not grow
- [ ] A cable read: the channel list is the radio's, and Write says the radio already has it, so nothing is written
- [ ] One name changed and written: the page asks first and counts one channel changed; the radio shows the name after a restart
- [ ] A channel deleted and one added, written, then read again: the summary and the second read agree
- [ ] The backup downloaded before the write opens again with File, Open a backup
- [ ] CHIRP's own download afterwards: the channels are as the page has them, and its upload still works
- [ ] Settings, DTMF and VFO: one change each, written, and the radio keeps them after a restart
- [ ] A phone at 375 px: a row shows #, name, receive and a small shift and tone mark; the editor is a sheet over the page; the page does not scroll sideways

## CPS (Bluetooth)

- [x] A write from the web CPS succeeded (Sean, 2026-12-08)
- [x] Test build installed from a phone over Bluetooth; Read radio then works from the main screen, with no app open (Sean, 2026-12-08)
- [ ] Connected by Bluetooth, Read radio: the channels come, and the remote works again afterwards
- [ ] One channel renamed and written over Bluetooth: each block reads back, and the radio shows the name
- [ ] The same with the older system and BT CHIRP open on the radio

## CPS (TX lock warning)

- [ ] Needs the new system. Read the radio, save a channel that transmits outside what the TX lock allows: the editor says the radio will not transmit there, and why. With TX lock UNLOCKED there is no warning

## CPS (Tools, zones)

- [ ] Read a radio that has zones (MM9PDY's table): the Zones tab lists them with their channel counts, and Write says the radio already has it
- [ ] A zone renamed and a channel ticked into it, written: the page counts a zone changed, and the radio's MENU, SCAN, ZONE shows the new name
- [ ] A zone deleted, written: the radio no longer offers it and its channels are still there
- [ ] A radio whose firmware has none: Write says the firmware has no zones and to update the system
- [ ] Sorting the channel list and writing: each channel keeps its zones
- [ ] A phone at 360 px: the zone list and its channel ticks fit, and the page does not scroll sideways

## Microphone meter (main screen)

- [ ] Holding PTT and speaking: a bar of 12 segments (green, yellow, red) moves at the right of the bottom line, beside "TX 0:42" on the left
- [ ] The bar follows the voice after MIC GAIN: the same speech reads higher at +15 than at -15. Silence is empty and loud speech reaches red. It reads the chip's voice amplitude (REG_64) on a log scale, 6 dB a segment from 8, which is a guess: if it sits low or high, say where
- [ ] The bar is gone when PTT is released, and there is none on receive
- [ ] BLUETOOTH ON with no phone connected: transmitting makes no ticking in the audio on a second radio (the radio stops advertising while you transmit); a connected phone still ticks, and the radio is found again after PTT is released
- [ ] MENU, TRANSMIT, MIC METER OFF: no bar while transmitting, and the quiet pulse in the transmitted audio is gone or not (say which); ON brings the bar back; the setting is still there after a restart; BAT SAVE keeps its value
- [ ] MENU, SYSTEM, MIC GAIN (under VOLUME): -15 to +15 (one chip step, 0.5 dB, each) moves the transmit audio the other station hears (try it on a second radio); 0 is the calibrated gain; the setting is still there after a restart

## Layout 4 (bigger firmware)

- [ ] Full cable update from 1.0.22: the radio starts, settings and channels are as before.
- [ ] Apps installed before the update still open (or the Apps page says which to install again).
- [x] After that, a system update from the Apps page installs (the patch waits in the external flash). NRF, 2026-12-08.
- [x] Power cut during that install (battery out): it carries on at the next power-on. The power switch alone does not stop it. NRF, 2026-12-08.
- [ ] Back to stock from layout 4.
- [ ] The Apps page on a radio still on the old layout shows the cable update notice.

## Theme

The default gray for the side not in use is brighter (issue 72):

- [ ] In daylight the side not in use can be read, and still looks different from the selected side

Optional [UI+ font downloads](assets/fonts/uploadable/README.md), host-checked against the FNT1 browser parser
and C reader; the upload path has not been tried on a radio with these files:

- [ ] Upload UI+ 9x12 for channel names: a 12-character name fits; inspect both sides and the single-VFO view
- [ ] Upload UI+ 6x6 for menus and settings: glyphs remain legible within the existing 6x8 cells
- [ ] Both selections survive restart; Use built-in restores each role independently

System with the theme table (the colors of the radio's own screens) and the THEME app from the Apps page. Tried so far
only through the cable monitor and screenshots on one NRF radio (2026-12-11), not by a person holding it.

- [ ] THEME (MENU, APPS): the ten rows and the preview; 1 presets, MENU picks one, 2 applies it: the status bar, the
      main screen, the menu and the help screen all change at once
- [ ] Each of the six presets: nothing unreadable on the main screen, the menu (selected row), the status bar and a tag
- [ ] After switching the radio off and on the colors are still the ones applied
- [ ] Hold EXIT while switching on: the default colors, and the saved theme is still there the next time without EXIT
- [ ] A white background with white text: REFUSED with the reason; nothing changes
- [ ] 3 puts the defaults back, also after a restart
- [ ] Applying twice within a second: the second says to try again
- [ ] While transmitting or during a cable update an apply is refused
- [ ] The built-in apps (FM RADIO, WEATHER, HEARD) and apps from the Apps page keep their default colors
- [ ] Power the radio off while an apply runs (a few tries): it starts with the old colors or the defaults, never a broken screen
- [ ] THEME, a font slot applied: the channel's name on the main screen is drawn in that font, in the active side's
      color, centered on the big line; both sides and the single-VFO screen
- [ ] A name that is too wide for the installed font: the big built-in font, as before
- [ ] A longer name instead of a shorter one: no pieces of the older name stay on the line
- [ ] After switching the radio off and on the font is still the one applied; a slot blanked through the monitor
      link goes back to the built-in font
- [ ] Tools page, Radio tab, Channel name font: a font file (.otf, .ttf, .woff or .woff2) drawn by itself in the
      preview, the sample line and the 64 characters at the radio's size; Upload puts it in the chosen slot and the
      slots line says its name and size
- [ ] Upload and use: the channel name on the main screen is in it at once, and THEME's FONT screen shows it in use
- [ ] The font is still there after switching the radio off and on
- [ ] Use built-in: the radio's own font is back, and the slot keeps its font
- [ ] Remove from slot: the slot says empty, and the font in use falls back to the built-in one
- [ ] Tools page, Fonts, Saved fonts, From the repository (once a .fnt file is in assets/fonts/uploadable): pick a
      font, the preview and the pixel grid show it; Upload and use puts it on the radio's screen
- [ ] After Upload or Upload and use, the font is in Saved fonts under its name, also after reloading the page; picking
      it shows it again; Forget removes it from the list and leaves the radio's slot alone
- [ ] Read from slot also puts the font in Saved fonts, under its name
- [ ] Read from slot: the preview and the pixel grid show the font that was uploaded, with its name; an empty slot
      gives a message
- [ ] Download .fnt after a read: a file is saved; opening it with the Font box shows the same font; Upload puts it in
      the other slot and it draws the same on the radio
- [ ] Edit a character (click or drag sets pixels, Shift clears them), then Upload: the radio draws the edited shape
- [ ] A file over 5 MB: refused, with the size in the message
- [ ] A font whose letters are too thin at the chosen threshold: raising the threshold or ticking Bold makes them
      readable; one whose letters do not fit 14 pixels is that font's limit, and the message says so
- [ ] A name too long for the font (a long channel name): the main screen uses the built-in font, as before
- [ ] THEME on a system of revision 1 (one from before the fonts): the colors still work, and 4 shows NEEDS A NEWER
      SYSTEM
- [ ] Tools page, Use for: Menus and settings (or Both) only offers a cell 6 to 8 high and 4 to 6 wide, with the line
      that says why; the second preview shows two menu rows in the radio's 6 x 8 cells
- [ ] THEME, 4, then 6 (MENUS): BUILT-IN and the two slots, a slot bigger than 6 x 8 shown as TOO BIG and stepped
      over, MENU applies it; 4 goes back to NAME
- [ ] A 6 x 8 font applied to the menus: every menu page, the settings, the status bar and the big frequency on the
      main screen are drawn in it at once
- [ ] The same slot used for the channel name and the menus at once: both are in it
- [ ] A font too big for the menus offered through the monitor link ('font use 2 sys'): refused with 6 x 8 at most, and
      the menus keep their font
- [ ] Use built-in with Menus and settings: the built-in font is back on every screen, and the channel name's font
      stays
- [ ] Use built-in with Both: both are back, the second write waits out the one-second gap
- [ ] An older system (no third field in 'font get'): the Use for choices for the menus are not offered

## Apps opening apps

- [ ] RELAY (`web/examples/launch.c`, built on the make page): MENU reopens it with HOP 1, FROM RELAY; EXIT goes to the radio screen
- [ ] An RF app asking RF_POWER_LOW with the channel on HIGH transmits at low power, and the channel is HIGH again after
- [ ] MEMORY 999 (`web/examples/memory.c`): MENU saves channel 999 and it shows in channel mode; MENU again removes it
- [ ] An app with APP_SHORTCUTS (RICKROLL): BUTTON MAP lists "RICKROLL PLAY"; set it on MENU HOLD, hold MENU: the app opens and transmits at once. The plain "RICKROLL" choice only opens it. Both are kept after a restart.
- [x] WATCH MODE SINGLE VFO: one side; A/B switches sides; the signal meter at the top right follows a signal; PTT, frequency entry and channel mode look right; kept after a restart.
- [x] WATCH MODE SINGLE WATCH and DUAL WATCH: as DUAL WATCH off and on before. F then 8 and a BUTTON MAP key step through the three.
- [ ] Key help (hold the flashlight key) on the main screen, the menu and some apps: a table of keys and actions; UP/DOWN scroll it, EXIT goes back. Buttons set in BUTTON MAP are listed at the top on the main screen, and at the end in the app they open.
- [ ] RADIO_TxPitch (RICKROLL, on a second radio): the melody and the second voice are heard, notes change cleanly, EXIT ends the transmission, voice PTT works normally afterwards. A DTMF key during it does not leave it silent.
- [ ] MENU, SYSTEM, AWAKE LED (under CHG SLEEP), off by default. Off: only the sleeping radio shows a LED, a red flash every 5 s. On: the green LED also flashes briefly every 5 s while the radio is awake and listening; it does not flash during a transmission or while a signal is open. The setting is still there after a restart. (Sean on one NRF radio, 2026-12-09: "that works"; which parts of this box were tried was not said.)

## Timed temporary skip

- [ ] SCAN → SKIP TIME: SESSION, 5 MIN, 10 MIN, 15 MIN; selection survives power-off
- [ ] While scanning holds on a signal, keypad 0 skips it; keypad 1 restores every skip
- [ ] SYSTEM → BUTTON MAP → = PRESS / = DOUBLE → TEMP SKIP: each gesture skips once without stopping scan
- [ ] Each timed channel returns after its own duration, including across stop/restart and sleep
- [ ] SESSION survives scan stop/restart and clears on power-off; skips do not alter SCAN ADD or zones
- [ ] Locked keys, transmitting, menu use and an actively sweeping scanner do not skip a random channel
- [ ] A full shared pool reports SKIP LIST FULL and keeps the existing exclusions
- [ ] Scan speed with timed skips is unchanged in an on-radio comparison
