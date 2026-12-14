/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alex Trzyna */
/* The saws are made band-limited without a branch a sample: each saw's phase is squared (a parabola a cycle), the
 * parabolas are summed with their scales, and the sum is differenced once (a differentiated parabolic wave: the
 * differencing gives the saw back, with its aliases pushed down most where they are heard, under the note). The phase
 * is a whole number that wraps by itself. They run
 * at BANK_OS times the output rate and are brought down through a half-band filter, which takes what is left above. */
#include "bank.h"
#include "law.h"
#include "fastmath.h"

static inline uint32_t rnd(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s >> 8; }
static inline float rnd1(uint32_t *s) { return (float)rnd(s) * (1.0f / 16777216.0f); }   /* 0..1 */

void bank_init(bank_t *b, uint32_t n, uint32_t seed, float rate)
{
    uint32_t i;
    if (n < 1) n = 1;
    if (n > BANK_MAX) n = BANK_MAX;
    b->n = n; b->rng = seed * 2654435761u + 12345u; b->rate = rate;
    decim_init(&b->dl); decim_init(&b->dr);
    for (i = 0; i < n; i++) {
        /* saw 0 is the centre; the rest go out in pairs, below and above, and lean left and right in turn so the
         * spread is even between the speakers */
        uint32_t pair = (i + 1) / 2, pairs = n / 2;
        float mag = pairs ? (float)pair / (float)pairs : 0.0f;
        b->u[i] = i == 0 ? 0.0f : n == 7 ? LAW_SEVEN[i - 1] : (i & 1 ? -1.0f : 1.0f) * law_place(mag);   /* its offset, of the outer one's */
        b->side[i] = i == 0 ? 0.0f : (((i + 1) / 2 + i) & 1 ? -mag : mag);
        b->phase[i] = rnd(&b->rng) << 8 | (rnd(&b->rng) & 255u);
        { float x = (float)(int32_t)b->phase[i] * (1.0f / 2147483648.0f); b->pq[i] = x * x; }
        b->drift[i] = 0.0f; b->aim[i] = (rnd1(&b->rng) - 0.5f) * 2.0f;
        b->inc[i] = 0u; b->hz[i] = 0.0f; b->gl[i] = b->gr[i] = 0.0f;
    }
}

#define DRIFT_CENTS 1.5f                         /* how far a saw wanders, at most */
void bank_set(bank_t *b, float hz, float detune, float width, float mix, float level)
{
    uint32_t i, n = b->n;
    float osr = b->rate * (float)BANK_OS, spread = law_detune(detune);
    float centre = n > 1 ? law_centre(mix) : 1.0f;
    /* the side saws' level: the law's is for six of them; more share the same power */
    float side = n > 1 ? law_side(mix) * fm_sqrtf(6.0f / (float)(n - 1)) : 0.0f;
    for (i = 0; i < n; i++) {
        float off = b->u[i] * spread, f, inc, g, pan, a;
        /* the wander: toward a point that moves now and then (a block's worth each call) */
        b->drift[i] += (b->aim[i] - b->drift[i]) * 0.0015f;
        if ((rnd(&b->rng) & 1023u) == 0) b->aim[i] = (rnd1(&b->rng) - 0.5f) * 2.0f;
        f = hz * (1.0f + off) * (1.0f + b->drift[i] * (DRIFT_CENTS * 0.00057779f));
        inc = f / osr;
        if (inc > 0.45f) inc = 0.45f;
        if (inc < 1e-7f) inc = 1e-7f;
        b->inc[i] = (uint32_t)(inc * 4294967296.0f); b->hz[i] = inc * osr;
        g = level * (i == 0 ? centre : side) / (4.0f * inc * (1.0f - inc));   /* the differenced parabola's scale */
        pan = b->side[i] * width;                                     /* -1..1 */
        a = (pan + 1.0f) * 0.78539816f;
        b->gl[i] = g * fm_cosf(a) * 1.41421356f; b->gr[i] = g * fm_sinf(a) * 1.41421356f;
    }
}

float bank_hz(const bank_t *b, uint32_t i) { return i < b->n ? b->hz[i] : 0.0f; }

/* a half-band low-pass (31 taps: the centre and eight pairs at odd distances from it), a Kaiser-windowed sinc made
: what is above a quarter of the rate it runs at is taken out before every other sample is dropped */
static const float HB[8] = {0.314303883f, -0.094594328f, 0.046054719f, -0.023740317f, 0.011623750f, -0.005036991f, 0.001760134f, -0.000394360f};   /* at distance 1, 3, .. 15 from the centre (which is 0.5) */
void decim_init(decim_t *d)
{
    uint32_t i, j;
    for (j = 0; j < 2; j++) for (i = 0; i < DECIM_PAD; i++) d->h[j][i] = 0.0f;
}
/* one halving, in place: t[0 .. PAD) is the sound before (put there from h), t[PAD .. PAD + len) the sound; out to
 * t[0 .. len / 2). Each output reads t[2k .. 2k + 30], so writing t[k] behind it loses nothing. */
static inline void half(float *h, float *t, uint32_t len)
{
    uint32_t k, i;
    for (i = 0; i < DECIM_PAD; i++) t[i] = h[i];
    for (i = 0; i < DECIM_PAD; i++) h[i] = t[len + i];                /* the last PAD of this sound, for the next */
    for (k = 0; k < len; k += 2) {
        const float *z = t + k;
        t[k >> 1] = 0.5f * z[15] + HB[0] * (z[14] + z[16]) + HB[1] * (z[12] + z[18]) + HB[2] * (z[10] + z[20]) + HB[3] * (z[8] + z[22])
                  + HB[4] * (z[6] + z[24]) + HB[5] * (z[4] + z[26]) + HB[6] * (z[2] + z[28]) + HB[7] * (z[0] + z[30]);
    }
}
void decim_stage(decim_t *d, uint32_t stage, float *buf, uint32_t len) { half(d->h[stage], buf, len); }
void decim_run(decim_t *d, float *buf, uint32_t frames)
{
    uint32_t len = frames * BANK_OS, stage, k;
    for (stage = 0; len > frames; stage++, len >>= 1) {
        if (stage)                               /* the stage before left its sound at the start: make room before it */
            for (k = len; k-- > 0;) buf[DECIM_PAD + k] = buf[k];
        half(d->h[stage], buf, len);
    }
}

void bank_add(bank_t *b, float *sl, float *sr, uint32_t m)
{
    uint32_t i, k;
    for (i = 0; i < b->n; i++) {                 /* each saw, a block at a time */
        uint32_t p = b->phase[i];
        float pq = b->pq[i];
        const uint32_t inc = b->inc[i];
        const float gl = b->gl[i], gr = b->gr[i];
        for (k = 0; k < m; k++) {
            float x, q, d;
            p += inc;                            /* (a cycle is 2^32: it wraps by itself) */
            x = (float)(int32_t)p * (1.0f / 2147483648.0f);   /* -1..1: the naive saw */
            q = x * x;                           /* the parabola */
            d = q - pq; pq = q;                  /* differenced: the saw band-limited, before its scale (so a scale
                                                  * that changes with the pitch makes no step) */
            sl[k] += gl * d; sr[k] += gr * d;
        }
        b->phase[i] = p; b->pq[i] = pq;
    }
}

void bank_skip(bank_t *b, uint32_t m)
{
    uint32_t i;
    for (i = 0; i < b->n; i++) {
        float x;
        b->phase[i] += b->inc[i] * m;
        x = (float)(int32_t)b->phase[i] * (1.0f / 2147483648.0f); b->pq[i] = x * x;
    }
}

#define CHUNK 64u
void bank_render(bank_t *b, float *l, float *r, uint32_t frames)
{
    float sl[DECIM_PAD + CHUNK * BANK_OS], sr[DECIM_PAD + CHUNK * BANK_OS];
    while (frames) {
        uint32_t n = frames > CHUNK ? CHUNK : frames, m = n * BANK_OS, k;
        for (k = 0; k < m; k++) sl[DECIM_PAD + k] = sr[DECIM_PAD + k] = 0.0f;
        bank_add(b, sl + DECIM_PAD, sr + DECIM_PAD, m);
        decim_run(&b->dl, sl, n); decim_run(&b->dr, sr, n);
        for (k = 0; k < n; k++) { l[k] = sl[k]; r[k] = sr[k]; }
        l += n; r += n; frames -= n;
    }
}
