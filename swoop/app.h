/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal (fm1-base's template); Swoop's changes CC0 */
/* Swoop on the FM-1: the app's half of the contract with the platform (fm1-base device/unity.c, host/plat_host.c),
 * from fm1-base's template. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "SWOOP"
#define APP_SPLASH_RGB RGB(255, 192, 171)   /* the icon's peach line */
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_TOUCH                        /* velocity and pressure from the keys (lib/touch.h) */

/* the store: the app's objects and the panel calibration (the platform's), and their flash offsets */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u}

/* the objects a computer may keep as files (companion): the settings */
#define APP_FILE_OBJS {{OBJ_SETTINGS, PLAT_FK_SETTINGS, PLAT_FF_READ | PLAT_FF_WRITE, "settings"}}
int app_file_busy(void);
void app_file_changed(uint32_t obj);

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

/* the host simulator's checks: octave, chart, pad, lane, lead, padsnd, pads_on, pad_sounding, dirty, sounding, gate, cents, goal,
 * lorder, lhidden (the layout) */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
