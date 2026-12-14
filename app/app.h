/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal (the template this began as)
 * Copyright (C) 2026 Alex Trzyna */
/* ANTHEM, a firmware on fm1-base.
 * This header is the app's half of the contract with the platform (device/unity.c, host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "ANTHEM"
#define APP_SPLASH 1                     /* app_splash: the boot screen is ours */
#define APP_SPLASH_RGB RGB(242, 120, 72)
#define APP_BLOCK 64u                    /* frames per audio block: 1.5 ms at 44.1 kHz */
#define APP_TOUCH                        /* velocity and pressure from the keys (lib/touch.h) */
#define APP_BTDEV                        /* Bluetooth MIDI devices (lib/btdev.h) */
#define APP_BLE_AT_BOOT (!template_ble_off())   /* Bluetooth at power-on: as the player left it (REC held) */
int template_ble_off(void);

/* the store: the app's objects, the panel calibration (the platform's) and Bluetooth's address and pairing among
 * them, and their flash offsets */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_NOBJ };   /* OBJ_SETTINGS is the block shared with FLOOR (shared.h) */
/* One FM-1 may hold BLOOM, ANTHEM and FLOOR in turn, each keeping what it saved: ANTHEM and FLOOR share one block at
 * 0xDE000, which BLOOM does not use (shared.h). A build with Bluetooth would put its pairings there: refused below. */
#if FM1B_BLE
#error "built without Bluetooth only (fm1.toml ble = false): its pairings would take 0xDE000, the one place BLOOM leaves free"
#endif
#define APP_STORE_MAP {0xDE000u, 0xDC000u, 0xDE000u}

/* the contract: the platform calls these */
void app_init(void);                     /* boot: the engine, then the saved settings (or defaults) */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* audio interrupt: n stereo frames, 24-bit */
void app_panic(void);                    /* silence now (before an update rewrites the flash) */
void app_ui_init(void);                  /* the first screen, after the splash */
void app_frame(void);                    /* the UI: input and a redraw, about 60 times a second */
void app_input_only(void);               /* between frames: input only */
void app_say(const char *a, const char *b);   /* a short message on the screen and to a screen reader */

/* the host simulator's checks (host/plat_host.c "expect"): octave, wave, note (-1 none), dirty, turnsN */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
