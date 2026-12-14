/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alex Trzyna */
#include "chain.h"
#include "law.h"
#include "fastmath.h"

/* the reverb's lines, frames at 44.1 kHz (primes, none a multiple of another), and its two diffusers */
static const uint32_t LINE[CHAIN_LINES] = {1531, 1783, 2029, 2311, 2593, 2857, 3137, 3433}, AP[2] = {379, 277};

uint32_t chain_bytes(void)
{
    uint32_t i, n = 2u * CHAIN_DL * 2u, f = AP[0] + AP[1];
    for (i = 0; i < CHAIN_LINES; i++) f += LINE[i];
    return (n + 3u & ~3u) + f * 4u;
}
void chain_init(chain_t *c, float rate, int small, void *mem)
{
    uint32_t i;
    float *f;
    c->rate = rate; c->fpb = 0.0f; c->small = small;
    c->dl = (int16_t *)mem; c->dr = c->dl + CHAIN_DL; c->dw = 0; c->dnow = rate * 0.3f; c->dlp_l = c->dlp_r = 0.0f;
    f = (float *)((char *)mem + (2u * CHAIN_DL * 2u + 3u & ~3u));
    for (i = 0; i < CHAIN_LINES; i++) { c->line[i] = f; c->len[i] = LINE[i]; c->pos[i] = 0; c->damp[i] = 0.0f; f += LINE[i]; }
    for (i = 0; i < 2; i++) { c->ap[i] = f; c->aplen[i] = AP[i]; c->appos[i] = 0; f += AP[i]; }
    c->gstep = 0; c->gpos = 0.0f; c->gate = 1.0f; c->lows = c->lows2 = 0.0f; c->env = 1.0f;
}
void chain_clock(chain_t *c, float frames_per_beat) { c->fpb = frames_per_beat > 0.0f ? frames_per_beat : 0.0f; }
void chain_start(chain_t *c) { c->gstep = 0; c->gpos = 0.0f; }

static inline float dread(const int16_t *b, uint32_t w, float d)   /* the delay line d frames back, between two samples */
{
    uint32_t di = (uint32_t)d, i0 = (w + CHAIN_DL - di) % CHAIN_DL, i1 = (i0 + CHAIN_DL - 1u) % CHAIN_DL;
    float fr = d - (float)di;
    return ((float)b[i0] + ((float)b[i1] - (float)b[i0]) * fr) * (1.0f / 32767.0f);
}

void chain_render(chain_t *c, const preset_t *p, float *l, float *r, uint32_t frames)
{
    static const float DIV[4] = {0.25f, 0.5f, 0.75f, 1.0f};
    const float rate = c->rate;
    float fpb = c->fpb > 0.0f ? c->fpb : rate * 60.0f / (60.0f + (float)p->v[P_TEMPO]);
    /* the gate */
    const float gdepth = pv(p, P_GATE_DEPTH), gstep = fpb * 0.25f * (p->v[P_GATE_RATE] < 43 ? 2.0f : p->v[P_GATE_RATE] < 85 ? 1.0f : 0.5f);
    const uint16_t gpat = LAW_GATE[p->v[P_GATE_PAT] >> 3 & 15];
    const float gco = 1.0f - fm_expf(-1.0f / (0.001f * rate));   /* (a millisecond: hard, no click) */
    /* the delay */
    const float dsend = pv(p, P_DELAY) * 0.7f, dfb = pv(p, P_DELAY_FB) * 0.85f;
    float dwant = fpb * DIV[p->v[P_DELAY_DIV] >> 5 & 3];
    /* the reverb */
    const float rsend = pv(p, P_SPACE) * 0.6f, t60 = 0.5f * fm_exp2f(pv(p, P_REVERB_SIZE) * 4.5f);
    const uint32_t nl = c->small ? CHAIN_LINES / 2 : CHAIN_LINES;
    float g[CHAIN_LINES];
    uint32_t i, k;
    while (dwant > (float)(CHAIN_DL - 4u)) dwant *= 0.5f;
    if (dwant < 16.0f) dwant = 16.0f;
    for (i = 0; i < nl; i++) g[i] = fm_exp2f(-9.9658f * (float)c->len[i] / (t60 * rate));   /* 60 dB down in t60 */

    for (k = 0; k < frames; k++) {
        float xl = l[k], xr = r[k], side, mid, dl_o, dr_o, in, s, ol = 0.0f, orr = 0.0f, pk, lim;
        /* lows to the middle: the side signal's part under about 300 Hz is taken out */
        side = 0.5f * (xl - xr); mid = 0.5f * (xl + xr);
        c->lows += (side - c->lows) * 0.0418f; side -= c->lows;      /* two high-passes at 300 Hz */
        c->lows2 += (side - c->lows2) * 0.0418f; side -= c->lows2;
        xl = mid + side; xr = mid - side;
        /* the reverb: the sound before the gate, through two diffusers, into the lines */
        in = (xl + xr) * 0.5f * rsend;
        for (i = 0; i < 2; i++) {
            float *a = c->ap[i], d = a[c->appos[i]], w = in + 0.6f * d;
            a[c->appos[i]] = w; in = d - 0.6f * w;
            c->appos[i] = c->appos[i] + 1u == c->aplen[i] ? 0u : c->appos[i] + 1u;
        }
        {
            float o[CHAIN_LINES];
            s = 0.0f;
            for (i = 0; i < nl; i++) { o[i] = c->line[i][c->pos[i]]; s += o[i]; }
            s *= 2.0f / (float)nl;
            for (i = 0; i < nl; i++) {
                float fb = (o[i] - s) * g[i];
                c->damp[i] += (fb - c->damp[i]) * 0.55f;
                c->line[i][c->pos[i]] = fm_flush(c->damp[i]) + ((i & 2u) ? -in : in);
                c->pos[i] = c->pos[i] + 1u == c->len[i] ? 0u : c->pos[i] + 1u;
                if (i & 1u) orr += (i & 4u) ? -o[i] : o[i]; else ol += (i & 4u) ? -o[i] : o[i];
            }
        }
        xl += ol * 0.5f; xr += orr * 0.5f;
        /* the delay: the left line answers first, then the right (each feeds the other) */
        c->dnow += (dwant - c->dnow) * 0.0006f;
        dl_o = dread(c->dl, c->dw, c->dnow); dr_o = dread(c->dr, c->dw, c->dnow);
        c->dlp_l += (dr_o * dfb - c->dlp_l) * 0.45f; c->dlp_r += (dl_o - c->dlp_r) * 0.45f;
        {
            float wl = fm_clampf((xl + xr) * 0.5f * dsend + c->dlp_l, -1.0f, 1.0f), wr = fm_clampf(c->dlp_r * (dfb > 0.0f ? 1.0f : 0.0f), -1.0f, 1.0f);
            c->dl[c->dw] = (int16_t)(wl * 32767.0f); c->dr[c->dw] = (int16_t)(wr * 32767.0f);
            c->dw = c->dw + 1u == CHAIN_DL ? 0u : c->dw + 1u;
        }
        xl += dl_o; xr += dr_o;
        /* the gate, last: it slices everything (the sound, its reverb, its echoes). Each open step is its own slice:
         * open for the first part of the step, shut before the next, so two open steps in a row are two notes */
        {
            float want = ((gpat >> (c->gstep & 15u) & 1u) && c->gpos < gstep * 0.62f) ? 1.0f : 1.0f - gdepth;
            c->gate += (want - c->gate) * gco;
            c->gpos += 1.0f;
            if (c->gpos >= gstep) { c->gpos -= gstep; if (c->gpos >= gstep) c->gpos = 0.0f; c->gstep++; }
            xl *= c->gate; xr *= c->gate;
        }
        /* the limiter: the gain falls at once to keep the peak at 0.94, and comes back over a tenth of a second */
        pk = fm_maxf(fm_fabsf(xl), fm_fabsf(xr));
        lim = pk > 0.94f ? 0.94f / pk : 1.0f;
        c->env = lim < c->env ? lim : c->env + (lim - c->env) * 0.0003f;
        l[k] = xl * c->env; r[k] = xr * c->env;
    }
}
