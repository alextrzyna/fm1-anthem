/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alex Trzyna */
/* The saws are made at four times the output rate and brought to twice; the filters and the drive work there (a drive
 * makes overtones, and at twice the rate most of them are taken out on the last step down instead of folding back). */
#include "voice.h"
#include "fastmath.h"

const pinfo_t PINFO[P_N] = {
    [P_DETUNE] = {"DETUNE", 20, 48}, [P_LAYERS] = {"LAYERS", 21, 90}, [P_CUTOFF] = {"CUTOFF", 74, 100}, [P_DRIVE] = {"DRIVE", 22, 20},
    [P_DELAY] = {"DELAY", 23, 40}, [P_SPACE] = {"SPACE", 91, 50},
    [P_RESO] = {"RESONANCE", 71, 20}, [P_ENV] = {"FILTER ENV", 24, 40},
    [P_ATTACK] = {"ATTACK", 73, 5}, [P_DECAY] = {"DECAY", 75, 60}, [P_SUSTAIN] = {"SUSTAIN", 25, 100}, [P_RELEASE] = {"RELEASE", 72, 45},
    [P_FATTACK] = {"FILTER ATTACK", 26, 0}, [P_FDECAY] = {"FILTER DECAY", 27, 70}, [P_FSUSTAIN] = {"FILTER SUSTAIN", 28, 60}, [P_FRELEASE] = {"FILTER RELEASE", 29, 50},
    [P_GLIDE] = {"GLIDE", 5, 0}, [P_GLIDE_ALWAYS] = {"GLIDE ALWAYS", 65, 0},
    [P_WIDTH] = {"WIDTH", 30, 100}, [P_MIX] = {"SAW MIX", 31, 96}, [P_OCT_DETUNE] = {"OCTAVE DETUNE", 85, 60}, [P_OCT_LVL] = {"OCTAVE", 86, 80},
    [P_SUB_LVL] = {"SUB", 87, 70}, [P_AIR_LVL] = {"AIR", 88, 40}, [P_HPF] = {"HIGH-PASS", 89, 54}, [P_VEL] = {"VELOCITY", 90, 30},
    [P_GATE_PAT] = {"GATE PATTERN", 102, 0}, [P_GATE_DEPTH] = {"GATE", 103, 0}, [P_GATE_RATE] = {"GATE RATE", 104, 64},
    [P_DELAY_FB] = {"DELAY REPEATS", 105, 50}, [P_DELAY_DIV] = {"DELAY TIME", 106, 64}, [P_REVERB_SIZE] = {"REVERB SIZE", 107, 90},
    [P_TEMPO] = {"TEMPO", 108, 78}, [P_BEND] = {"BEND RANGE", 109, 2}, [P_WHEEL_TO] = {"WHEEL VIBRATO", 110, 64},
    [P_VIB] = {"VIBRATO", 77, 0}, [P_VIB_RATE] = {"VIBRATO RATE", 76, 64}, [P_PRESS_CUT] = {"PRESSURE FILTER", 111, 50}, [P_PRESS_VIB] = {"PRESSURE VIBRATO", 112, 40},
};
void preset_default(preset_t *p) { int k; for (k = 0; k < P_N; k++) p->v[k] = PINFO[k].def; }

void voice_init(voice_t *v, float rate, uint32_t n_main, uint32_t n_oct)
{
    uint32_t i, j;
    v->rate = rate;
    bank_init(&v->main, n_main, 11, rate); bank_init(&v->oct, n_oct, 23, rate);
    decim_init(&v->dl); decim_init(&v->dr);
    v->nkeys = 0; v->gate = 0; v->vel = 1.0f; v->pitch = v->target = 69.0f; v->bend = 0.0f; v->bend14 = 8192; v->hz = 440.0f;
    v->amp = v->amp_was = v->fenv = 0.0f; v->astage = v->fstage = 0; v->subph = 0; v->noise = 22222u;
    v->wheel = v->press = v->press_s = v->vib_ph = v->age = 0.0f;
    for (i = 0; i < 2; i++) { v->hp[i].s1 = v->hp[i].s2 = v->air[i].s1 = v->air[i].s2 = 0.0f; for (j = 0; j < 2; j++) v->lp[i][j].s1 = v->lp[i][j].s2 = 0.0f; }
    bank_set(&v->main, 440.0f, 0.0f, 0.0f, 0.0f, 0.0f); bank_set(&v->oct, 880.0f, 0.0f, 0.0f, 0.0f, 0.0f);
}

static void key_drop(voice_t *v, int note)
{
    int i, j;
    for (i = j = 0; i < v->nkeys; i++) if (v->keys[i] != note) v->keys[j++] = v->keys[i];
    v->nkeys = j;
}
void voice_note_on(voice_t *v, int note, int vel)
{
    int i, was = v->nkeys;
    if (note < 0 || note > 127) return;
    key_drop(v, note);
    if (v->nkeys == VOICE_KEYS) { for (i = 1; i < VOICE_KEYS; i++) v->keys[i - 1] = v->keys[i]; v->nkeys--; }   /* the oldest goes */
    v->keys[v->nkeys++] = note;
    v->target = (float)note;
    v->vel = (float)(vel < 1 ? 1 : vel > 127 ? 127 : vel) * (1.0f / 127.0f);
    if (!was || !v->gate) { v->gate = 1; v->astage = v->fstage = 1; v->pitch = -1.0f; v->age = 0.0f; }   /* detached: the envelopes
                                                  * start again (from where they are); the pitch is settled in render */
}
void voice_note_off(voice_t *v, int note)
{
    key_drop(v, note);
    if (v->nkeys) v->target = (float)v->keys[v->nkeys - 1];   /* back to the newest key still down */
    else if (v->gate) { v->gate = 0; v->astage = v->fstage = 3; }
}
void voice_bend(voice_t *v, int bend14) { v->bend14 = bend14 < 0 ? 0 : bend14 > 16383 ? 16383 : bend14; }
void voice_wheel(voice_t *v, int value) { v->wheel = (float)(value < 0 ? 0 : value > 127 ? 127 : value) * (1.0f / 127.0f); }
void voice_pressure(voice_t *v, int value) { v->press = (float)(value < 0 ? 0 : value > 127 ? 127 : value) * (1.0f / 127.0f); }
float voice_cut_oct(const voice_t *v, const preset_t *p)
{
    return pv(p, P_CUTOFF) * 9.3f + v->fenv * pv(p, P_ENV) * 6.0f - (1.0f - v->vel) * pv(p, P_VEL) * 3.0f + v->press_s * pv(p, P_PRESS_CUT) * 4.0f;
}
int voice_note(const voice_t *v) { return v->nkeys ? v->keys[v->nkeys - 1] : -1; }
float voice_hz(const voice_t *v) { return v->hz; }
float voice_level(const voice_t *v) { return v->amp; }

/* an envelope's step over dt seconds: attack toward a little over full, decay to the sustain, release to nothing */
static inline void env_step(float *lv, int *stage, float dt, float a, float d, float s, float r)
{
    if (*stage == 1) {
        *lv += (1.3f - *lv) * (1.0f - fm_expf(-dt / (0.001f * fm_exp2f(a * 12.0f))));
        if (*lv >= 1.0f) { *lv = 1.0f; *stage = 2; }
    } else if (*stage == 2)
        *lv += (s - *lv) * (1.0f - fm_expf(-dt / (0.005f * fm_exp2f(d * 11.0f))));
    else if (*stage == 3) {
        *lv -= *lv * (1.0f - fm_expf(-dt / (0.005f * fm_exp2f(r * 11.0f))));
        if (*lv < 1e-5f) { *lv = 0.0f; *stage = 0; }
    }
}
/* a state-variable filter's coefficients (Simper's form) for a corner at f of the rate it runs at, damping k = 1/Q */
typedef struct { float a1, a2, a3, k; } svc_t;
static inline svc_t svc(float f_over_rate, float k)
{
    svc_t c; float g = fm_tanf(3.14159265f * fm_clampf(f_over_rate, 0.0002f, 0.45f));
    c.k = k; c.a1 = 1.0f / (1.0f + g * (g + k)); c.a2 = g * c.a1; c.a3 = g * c.a2;
    return c;
}
#define SVF(c, st, x, v1, v2) do { float v3_ = (x) - (st).s2; v1 = (c).a1 * (st).s1 + (c).a2 * v3_; v2 = (st).s2 + (c).a2 * (st).s1 + (c).a3 * v3_; \
                                   (st).s1 = 2.0f * v1 - (st).s1; (st).s2 = 2.0f * v2 - (st).s2; } while (0)
static inline float noise1(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return (float)(int32_t)*s * (1.0f / 2147483648.0f); }

void voice_render(voice_t *v, const preset_t *p, float *l, float *r, uint32_t frames)
{
    while (frames) {
        const uint32_t n = frames > VOICE_CHUNK ? VOICE_CHUNK : frames, m = n * BANK_OS, n2 = n * 2u;
        const float dt = (float)n / v->rate, r2 = v->rate * 2.0f, layers = pv(p, P_LAYERS);
        float *bl = v->bl, *br = v->br, hz, a0, a1, da, lv_oct, lv_sub, lv_air, vib;
        uint32_t k;

        /* the pitch: a detached note is there at once (unless glide is always), a legato one glides */
        if (v->pitch < 0.0f) v->pitch = p->v[P_GLIDE] && p->v[P_GLIDE_ALWAYS] >= 64 && v->hz > 0.0f ? 69.0f + 12.0f * fm_log2f(v->hz / 440.0f) - v->bend : v->target;
        if (v->pitch != v->target) {
            if (!p->v[P_GLIDE]) v->pitch = v->target;
            else {
                v->pitch += (v->target - v->pitch) * (1.0f - fm_expf(-dt / (0.005f * fm_exp2f(pv(p, P_GLIDE) * 8.0f))));
                if (fm_fabsf(v->target - v->pitch) < 0.002f) v->pitch = v->target;
            }
        }
        v->bend = (float)(v->bend14 - 8192) * (1.0f / 8192.0f) * (float)(p->v[P_BEND] > 24 ? 24 : p->v[P_BEND]);
        /* vibrato: the sound's own comes in once the note has settled (0.15 s, then over a quarter second); the wheel's
         * and the pressure's are there as they are asked for. Each up to a semitone either way, two together at most */
        {
            float in = fm_clampf((v->age - 0.15f) * 4.0f, 0.0f, 1.0f), depth;
            v->age += dt; if (v->age > 100.0f) v->age = 100.0f;
            v->press_s += (v->press - v->press_s) * (1.0f - fm_expf(-dt / 0.02f));
            depth = fm_minf(pv(p, P_VIB) * in + pv(p, P_WHEEL_TO) * v->wheel + pv(p, P_PRESS_VIB) * v->press_s, 2.0f);
            v->vib_ph += (3.0f + 6.0f * pv(p, P_VIB_RATE)) * dt; if (v->vib_ph >= 1.0f) v->vib_ph -= 1.0f;
            vib = depth * fm_sin_turns(v->vib_ph);
        }
        hz = fm_clampf(440.0f * fm_exp2f((v->pitch + v->bend + vib - 69.0f) * (1.0f / 12.0f)), 8.0f, 14000.0f);
        v->hz = hz;

        env_step(&v->amp, &v->astage, dt, pv(p, P_ATTACK), pv(p, P_DECAY), pv(p, P_SUSTAIN), pv(p, P_RELEASE));
        env_step(&v->fenv, &v->fstage, dt, pv(p, P_FATTACK), pv(p, P_FDECAY), pv(p, P_FSUSTAIN), pv(p, P_FRELEASE));
        a0 = v->amp_was; a1 = v->amp * (1.0f - pv(p, P_VEL) * 0.5f * (1.0f - v->vel)); v->amp_was = a1;

        lv_oct = layers * pv(p, P_OCT_LVL) * 0.7f; lv_sub = layers * pv(p, P_SUB_LVL) * 0.45f; lv_air = layers * pv(p, P_AIR_LVL) * 0.2f;
        bank_set(&v->main, hz, pv(p, P_DETUNE), pv(p, P_WIDTH), pv(p, P_MIX), 0.22f);
        bank_set(&v->oct, hz * 2.0f, pv(p, P_OCT_DETUNE) * pv(p, P_DETUNE) * 2.0f > 1.0f ? 1.0f : pv(p, P_OCT_DETUNE) * pv(p, P_DETUNE) * 2.0f, pv(p, P_WIDTH), pv(p, P_MIX), 0.22f * lv_oct);

        if (a0 == 0.0f && a1 == 0.0f) {          /* silent: the saws run on unheard, the filters rest */
            bank_skip(&v->main, m); bank_skip(&v->oct, m);
            v->subph += (uint32_t)(hz * 0.5f / r2 * 4294967296.0f) * n2;
            for (k = 0; k < n; k++) l[k] = r[k] = 0.0f;
            l += n; r += n; frames -= n;
            continue;
        }

        for (k = 0; k < m; k++) bl[DECIM_PAD + k] = br[DECIM_PAD + k] = 0.0f;
        bank_add(&v->main, bl + DECIM_PAD, br + DECIM_PAD, m);
        if (lv_oct > 0.0f) bank_add(&v->oct, bl + DECIM_PAD, br + DECIM_PAD, m); else bank_skip(&v->oct, m);
        decim_stage(&v->dl, 0, bl, m); decim_stage(&v->dr, 0, br, m);          /* to twice the rate: bl[0 .. n2) */

        {
            /* at twice the rate: the high-pass on the saws, then the air, the drive, the low-pass (two two-pole
             * stages, the second with the resonance), the sub, the level */
            const svc_t ch = svc(hz * (0.25f + 1.75f * pv(p, P_HPF)) / r2, 1.4142f);
            const svc_t ca = svc(fm_clampf(hz * 6.0f, 2000.0f, 14000.0f) / r2, 0.5f);
            const float fc = 30.0f * fm_exp2f(voice_cut_oct(v, p));
            const svc_t c1 = svc(fm_minf(fc, 19000.0f) / r2, 1.4142f), c2 = svc(fm_minf(fc, 19000.0f) / r2, 1.4142f - 1.29f * pv(p, P_RESO));
            const float drive = 1.0f + 7.0f * pv(p, P_DRIVE), comp = fm_rsqrtf(drive);
            const uint32_t subinc = (uint32_t)(hz * 0.5f / r2 * 4294967296.0f);
            uint32_t sp = v->subph, ns = v->noise;
            float a = a0;
            svf_t hl = v->hp[0], hr = v->hp[1], al = v->air[0], ar = v->air[1], l1 = v->lp[0][0], l2 = v->lp[0][1], q1 = v->lp[1][0], q2 = v->lp[1][1];
            da = (a1 - a0) / (float)n2;
            for (k = 0; k < n2; k++) {
                float xl = bl[k], xr = br[k], v1, v2, sub, nl, nr;
                SVF(ch, hl, xl, v1, v2); xl = xl - ch.k * v1 - v2;                  /* the high-pass's output */
                SVF(ch, hr, xr, v1, v2); xr = xr - ch.k * v1 - v2;
                sp += subinc; sub = lv_sub * fm_sin_turns((float)(sp >> 8) * (1.0f / 16777216.0f));
                nl = noise1(&ns); nr = noise1(&ns);
                SVF(ca, al, nl, v1, v2); xl += lv_air * v1;                         /* the air: a band of noise */
                SVF(ca, ar, nr, v1, v2); xr += lv_air * v1;
                xl = fm_tanhf(xl * drive) * comp; xr = fm_tanhf(xr * drive) * comp;
                SVF(c1, l1, xl, v1, v2); SVF(c2, l2, v2, v1, xl);
                SVF(c1, q1, xr, v1, v2); SVF(c2, q2, v2, v1, xr);
                xl += sub; xr += sub;            /* the sub joins after the drive and the filter: clean, the same both sides */
                a += da;
                bl[k] = fm_tanhf(xl * a * 0.95f); br[k] = fm_tanhf(xr * a * 0.95f);   /* (never over full scale) */
            }
            v->subph = sp; v->noise = ns;
            v->hp[0] = hl; v->hp[1] = hr; v->air[0] = al; v->air[1] = ar; v->lp[0][0] = l1; v->lp[0][1] = l2; v->lp[1][0] = q1; v->lp[1][1] = q2;
            if (a1 == 0.0f)                      /* gone silent: nothing left ringing for the next note */
                for (k = 0; k < 2; k++) { v->lp[k][0].s1 = v->lp[k][0].s2 = v->lp[k][1].s1 = v->lp[k][1].s2 = 0.0f; v->hp[k].s1 = v->hp[k].s2 = 0.0f; }
        }
        for (k = n2; k-- > 0;) { bl[DECIM_PAD + k] = bl[k]; br[DECIM_PAD + k] = br[k]; }   /* room before it, for the last step down */
        decim_stage(&v->dl, 1, bl, n2); decim_stage(&v->dr, 1, br, n2);
        for (k = 0; k < n; k++) { l[k] = bl[k]; r[k] = br[k]; }
        l += n; r += n; frames -= n;
    }
}
