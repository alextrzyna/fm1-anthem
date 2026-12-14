/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alex Trzyna */
/* ANTHEM's controls: every one is 0..127, a preset is all of them, and each answers one MIDI CC. */
#pragma once
#include <stdint.h>

enum {
    P_DETUNE, P_LAYERS, P_CUTOFF, P_DRIVE, P_DELAY, P_SPACE,          /* the six knobs */
    P_RESO, P_ENV, P_ATTACK, P_DECAY, P_SUSTAIN, P_RELEASE,          /* the filter's envelope depth; the level's shape */
    P_FATTACK, P_FDECAY, P_FSUSTAIN, P_FRELEASE,                     /* the filter's envelope */
    P_GLIDE, P_GLIDE_ALWAYS, P_WIDTH, P_MIX, P_OCT_DETUNE, P_OCT_LVL, P_SUB_LVL, P_AIR_LVL, P_HPF, P_VEL,
    P_GATE_PAT, P_GATE_DEPTH, P_GATE_RATE, P_DELAY_FB, P_DELAY_DIV, P_REVERB_SIZE, P_TEMPO, P_BEND, P_WHEEL_TO,
    P_VIB, P_VIB_RATE, P_PRESS_CUT, P_PRESS_VIB,
    P_N
};
typedef struct { uint8_t v[P_N]; } preset_t;
typedef struct { const char *name; uint8_t cc, def; } pinfo_t;
extern const pinfo_t PINFO[P_N];
void preset_default(preset_t *p);
static inline float pv(const preset_t *p, int k) { return (float)p->v[k] * (1.0f / 127.0f); }   /* 0..1 */
