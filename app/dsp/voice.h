/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alex Trzyna */
/* ANTHEM's one voice: two banks of saws (the note and the octave above), a sub and an air layer, a high-pass that
 * follows the note, a driven resonant low-pass, two envelopes, glide. One note at a time: the newest key still down. */
#pragma once
#include "bank.h"
#include "params.h"

#define VOICE_KEYS 8
#define VOICE_CHUNK 64u
typedef struct { float s1, s2; } svf_t;
typedef struct voice {
    float rate;
    bank_t main, oct;
    decim_t dl, dr;
    float bl[DECIM_PAD + VOICE_CHUNK * BANK_OS], br[DECIM_PAD + VOICE_CHUNK * BANK_OS];
    int keys[VOICE_KEYS], nkeys;                 /* the keys down, oldest first */
    int gate;
    float vel;                                   /* the sounding note's, 0..1 */
    float pitch, target, bend;                   /* semitones (MIDI notes); the bend in semitones */
    int bend14;
    float hz;
    float amp, amp_was, fenv;                    /* the envelopes' levels */
    int astage, fstage;                          /* 0 idle, 1 attack, 2 decay and sustain, 3 release */
    float wheel, press, press_s;                 /* the wheel and a key's pressure, 0..1; the pressure smoothed */
    float vib_ph, age;                           /* the vibrato's turn; seconds since the note began */
    uint32_t subph, noise;
    svf_t hp[2], lp[2][2], air[2];
} voice_t;

void voice_init(voice_t *v, float rate, uint32_t n_main, uint32_t n_oct);
void voice_note_on(voice_t *v, int note, int vel);
void voice_note_off(voice_t *v, int note);
void voice_bend(voice_t *v, int bend14);         /* 0..16383, 8192 the middle */
void voice_wheel(voice_t *v, int value);         /* 0..127: adds vibrato (P_WHEEL_TO) */
void voice_pressure(voice_t *v, int value);      /* 0..127: opens the filter (P_PRESS_CUT), adds vibrato (P_PRESS_VIB) */
float voice_cut_oct(const voice_t *v, const preset_t *p);   /* the filter's corner now, octaves above 30 Hz */
int voice_note(const voice_t *v);                /* the sounding key, -1 none */
float voice_hz(const voice_t *v);                /* its pitch now, Hz */
float voice_level(const voice_t *v);             /* the level envelope, 0..1 */
void voice_render(voice_t *v, const preset_t *p, float *l, float *r, uint32_t frames);
