/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alex Trzyna */
/* What a lead is given after the voice: its lows made the same in both speakers, a gate in time with the tempo, a
 * delay that answers from side to side, a large reverb, and a limiter that keeps it under full scale. */
#pragma once
#include "params.h"

#define CHAIN_DL 33100u                          /* the delay's longest, frames (0.75 s) */
#define CHAIN_LINES 8
#define CHAIN_BYTES 213720u                      /* what chain_bytes() gives (a test holds them equal) */
typedef struct chain {
    float rate, fpb;                             /* frames a beat; 0: the sound's own tempo */
    int small;                                   /* the one-core chain: half the reverb's lines */
    int16_t *dl, *dr;                            /* the delay's two lines */
    uint32_t dw;
    float dnow, dlp_l, dlp_r;                    /* its time now (it slides to a new one), its repeats' dulling */
    float *line[CHAIN_LINES];                    /* the reverb's lines */
    uint32_t len[CHAIN_LINES], pos[CHAIN_LINES];
    float damp[CHAIN_LINES];
    float *ap[2]; uint32_t aplen[2], appos[2];   /* its two diffusers */
    uint32_t gstep; float gpos;                  /* the gate: its step of sixteen, and frames into it */
    float gate;                                  /* its gain now */
    float lows, lows2;                           /* the side signal's lows (taken out, twice over) */
    float env;                                   /* the limiter's gain */
} chain_t;

uint32_t chain_bytes(void);                      /* the memory it wants, bytes (zeroed, 4-byte aligned) */
void chain_init(chain_t *c, float rate, int small, void *mem);
void chain_clock(chain_t *c, float frames_per_beat);   /* from a MIDI clock; 0: back to the sound's own tempo */
void chain_start(chain_t *c);                    /* a clock's start: the gate's bar begins here */
void chain_render(chain_t *c, const preset_t *p, float *l, float *r, uint32_t frames);   /* in place */
