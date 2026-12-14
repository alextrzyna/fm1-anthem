/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alex Trzyna */
/* A bank of saws around one pitch: free-running (no phase is ever reset), each with its own slow drift and its own
 * place between the speakers, band-limited. No platform calls: the same code in the firmware and in the tests. */
#pragma once
#include <stdint.h>

#define BANK_MAX 32
#ifndef BANK_OS
#define BANK_OS 4                                /* the saws run at this many times the output rate */
#endif

/* the way down from BANK_OS times the output rate: half-band filters, a stage for each halving. A buffer for it has
 * DECIM_PAD samples of room before the sound */
#define DECIM_PAD 29
typedef struct { float h[2][DECIM_PAD]; } decim_t;
void decim_init(decim_t *d);
/* buf[DECIM_PAD .. DECIM_PAD + frames * BANK_OS) at the high rate -> buf[0 .. frames) at the output's */
void decim_run(decim_t *d, float *buf, uint32_t frames);
/* one halving alone (stage 0: from 4x, 1: from 2x): buf[DECIM_PAD .. DECIM_PAD + len) -> buf[0 .. len / 2) */
void decim_stage(decim_t *d, uint32_t stage, float *buf, uint32_t len);

typedef struct bank {
    uint32_t n, rng;
    float rate;                                  /* the output's, Hz */
    uint32_t phase[BANK_MAX];                    /* a cycle is 2^32 */
    uint32_t inc[BANK_MAX];                      /* per oversampled frame */
    float hz[BANK_MAX];                          /* its frequency now */
    float gl[BANK_MAX], gr[BANK_MAX];            /* level and place, with the band-limiting's scale */
    float drift[BANK_MAX], aim[BANK_MAX];        /* each saw's wander, a fraction of its frequency, and where it heads */
    float u[BANK_MAX], side[BANK_MAX];           /* its place in the spread, -1..1, and which speaker it leans to */
    float pq[BANK_MAX];                          /* each saw's last parabola (the differencer's memory) */
    decim_t dl, dr;                              /* bank_render's own way down to the output rate */
} bank_t;

void bank_init(bank_t *b, uint32_t n, uint32_t seed, float rate);
/* per block: the pitch, and the knobs 0..1 (detune: the spread; width: how far apart between the speakers; mix: the
 * side saws against the centre), and the bank's level */
void bank_set(bank_t *b, float hz, float detune, float width, float mix, float level);
/* adds the saws to sl and sr, m frames at BANK_OS times the output rate (several banks share one way down) */
void bank_add(bank_t *b, float *sl, float *sr, uint32_t m);
void bank_skip(bank_t *b, uint32_t m);          /* the saws run on unheard for m frames at the high rate */
void bank_render(bank_t *b, float *l, float *r, uint32_t frames);   /* writes `frames` of output: one bank alone */
float bank_hz(const bank_t *b, uint32_t i);      /* saw i's frequency now, Hz (the tests', the screen's) */
