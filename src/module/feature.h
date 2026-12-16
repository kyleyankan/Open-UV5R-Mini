/* Open-UV5R-Mini: the system's optional features, for apps (docs/MAKE-APPS.md).
 *
 * SYS_Feature is one entry in the app API's table, so an app that calls it needs a system that has it. What the table
 * buys is a revision: a capability grows by adding members at its end, and an app says the oldest revision it can work
 * with. An app that can do without asks and gets NULL.
 *
 * Every table starts with its own size, then its revision, both uint16_t. SYS_Feature reads the revision there without
 * knowing the rest, and an app reads the members it knows only when size covers them. */
#ifndef MODULE_FEATURE_H
#define MODULE_FEATURE_H

#include <stdint.h>

/* Switched in features.mk (ENABLE_INPUT); this default is for builds without it (the hand tests). */
#ifndef INPUT_ENABLE
#define INPUT_ENABLE 1
#endif

#define SYS_FEATURE_INPUT 1u          /* app/input.h: InputFeature_t, revision INPUT_FEATURE_REV */
#define SYS_FEATURE_SERIAL 2u         /* app/serial.h: SerialFeature_t, revision SERIAL_FEATURE_REV */
#define SYS_FEATURE_IO 3u             /* app/io.h: IoFeature_t, revision IO_FEATURE_REV */
#define SYS_FEATURE_PERF 4u           /* app/io.h: PerfFeature_t, revision PERF_FEATURE_REV */
#define SYS_FEATURE_RF 5u             /* app/rf.h: RfFeature_t, revision RF_FEATURE_REV */
#define SYS_FEATURE_STORE 6u          /* app/appdata.h: StorageFeature_t, revision APPDATA_FEATURE_REV */
#define SYS_FEATURE_LIGHT 7u          /* app/light.h: LightFeature_t, revision LIGHT_FEATURE_REV */

#define SYS_FEATURE_LAUNCH 8u         /* app/launch.h: LaunchFeature_t, revision LAUNCH_FEATURE_REV */
#define SYS_FEATURE_MEMORY 9u         /* app/memory.h: MemoryFeature_t, revision MEMORY_FEATURE_REV */
#define SYS_FEATURE_ZONE 10u          /* app/zone.h: ZoneFeature_t, revision ZONE_FEATURE_REV */
#define SYS_FEATURE_THEME 11u         /* ui/theme.h: ThemeFeature_t, revision THEME_FEATURE_REV */
#define SYS_FEATURE_FSKTX 12u         /* radio/fsktx.h: FskTxFeature_t, revision FSKTX_FEATURE_REV */

/* The table for id, or NULL: no such feature, or its revision is older than min_rev. */
const void *SYS_Feature(uint16_t id, uint16_t min_rev);

#endif
