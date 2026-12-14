/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alex Trzyna */
/* The chain's tests: nothing added at zero, the delay in time, tempo changes, the gate, the reverb's decay, lows in
 * the middle, the limiter, its memory. */
#include "chain.h"
#include "voice.h"
#include "law.h"
#include "spec.h"

static chain_t c;
static preset_t p;
static void *mem;
#define N (44100 * 14)
static float L[N], R[N];
static void fresh(void) { memset(mem, 0, chain_bytes()); chain_init(&c, RATE, 0, mem); preset_default(&p); p.v[P_DELAY] = p.v[P_SPACE] = p.v[P_GATE_DEPTH] = 0; chain_start(&c); }
static void run(uint32_t from, uint32_t frames) { uint32_t k; for (k = 0; k < frames; k += 64) chain_render(&c, &p, L + from + k, R + from + k, 64); }
static void sine(float hz, float al, float ar, float phase_r, uint32_t n) { uint32_t i; for (i = 0; i < n; i++) { L[i] = al * sinf(6.2831853f * hz * i / RATE); R[i] = ar * sinf(6.2831853f * hz * i / RATE + phase_r); } }
static double rms(const float *x, uint32_t a, uint32_t n) { double e = 0; uint32_t i; for (i = 0; i < n; i++) e += (double)x[a + i] * x[a + i]; return sqrt(e / n); }

int main(void)
{
    uint32_t i;
    mem = malloc(chain_bytes());
    printf("     (the chain's memory: %u KB)\n", chain_bytes() / 1024);
    check(chain_bytes() <= 220u * 1024u && chain_bytes() == CHAIN_BYTES, "its memory is under 220 KB, and what the header says", "");

    fresh(); sine(440, 0.5f, 0.5f, 0, 44100); { static float A[44100]; memcpy(A, L, sizeof A); run(0, 44096);
      check(fabs(20 * log10(rms(L, 8192, 16384) / rms(A, 8192, 16384))) < 0.1 && fabs(20 * log10(rms(R, 8192, 16384) / rms(A, 8192, 16384))) < 0.1, "everything at zero: what goes in comes out", ""); }

    {   /* the delay answers at the chosen part of a beat, at two tempos */
        int ok = 1, bpm;
        for (bpm = 120; bpm <= 140; bpm += 20) {
            float fpb = RATE * 60.0f / bpm; uint32_t want = (uint32_t)(fpb * 0.75f + 0.5f), at = 0; float pk = 0;
            fresh(); p.v[P_DELAY] = 127; p.v[P_DELAY_DIV] = 64; p.v[P_DELAY_FB] = 0; chain_clock(&c, fpb);
            memset(L, 0, sizeof(float) * 88200); memset(R, 0, sizeof(float) * 88200); run(0, 44096);   /* (the time settles) */
            memset(L, 0, sizeof(float) * 88200); memset(R, 0, sizeof(float) * 88200); L[0] = R[0] = 0.8f; run(0, 66112);
            for (i = 64; i < 66000; i++) if (fabsf(L[i]) + fabsf(R[i]) > pk) { pk = fabsf(L[i]) + fabsf(R[i]); at = i; }
            printf("     (%d BPM: the first answer at %u frames, wanted %u)\n", bpm, at, want);
            if (at + 2 < want || at > want + 2 || pk < 0.05f) ok = 0;
        }
        check(ok, "the delay answers a dotted eighth later, at 120 and at 140", "");
    }
    {   /* tempo jumps, a clock that goes, no clock */
        int ok = 1; float last = 0, step = 0; static const float bpms[6] = {60, 200, 60, 0, 138, 30};
        uint32_t s;
        fresh(); p.v[P_DELAY] = 127; p.v[P_DELAY_FB] = 110; p.v[P_SPACE] = 100; p.v[P_GATE_DEPTH] = 127; p.v[P_GATE_PAT] = 40;
        sine(330, 0.4f, 0.4f, 1.0f, 44100 * 6);
        for (s = 0; s < 6; s++) { chain_clock(&c, bpms[s] ? RATE * 60.0f / bpms[s] : 0.0f); if (s == 3) chain_start(&c); run(s * 44096, 44096); }
        for (i = 0; i < 6 * 44096; i++) { if (!isfinite(L[i]) || !isfinite(R[i])) ok = 0; if (fabsf(L[i] - last) > step) step = fabsf(L[i] - last); last = L[i]; }
        printf("     (through the tempo changes: the largest step between samples %.3f)\n", step);
        check(ok && step < 0.5f, "tempo jumps, a clock stopping, no clock: finite, no click", "");
    }
    {   /* the gate */
        float fpb = RATE * 60.0f / 120.0f, stepf = fpb / 4.0f; int ok = 1, pat = 1; uint32_t s;
        fresh(); p.v[P_GATE_DEPTH] = 127; p.v[P_GATE_PAT] = (uint8_t)(pat * 8); p.v[P_GATE_RATE] = 64; chain_clock(&c, fpb); chain_start(&c);
        sine(1000, 0.5f, 0.5f, 0, 88200); run(0, 88192);
        for (s = 0; s < 16; s++) {               /* an open step: its first half sounds, its end is shut (each step is its own slice) */
            double head = 20 * log10(rms(L, (uint32_t)(s * stepf + stepf * 0.1f), (uint32_t)(stepf * 0.35f)) / 0.3536 + 1e-12),
                   tail = 20 * log10(rms(L, (uint32_t)(s * stepf + stepf * 0.8f), (uint32_t)(stepf * 0.15f)) / 0.3536 + 1e-12);
            int on = LAW_GATE[pat] >> s & 1;
            if (on ? fabs(head) > 1.0 || tail > -40.0 : head > -40.0 || tail > -40.0) { ok = 0; printf("     (step %u: %s, head %.1f dB, tail %.1f dB)\n", s, on ? "on" : "off", head, tail); }
        }
        check(ok, "the gate at full depth: an open step sounds then shuts before the next (40 dB down); a shut step is shut; in time from the start", "");
        {   /* two open steps side by side are two slices, not one long note */
            int pat2 = 6; double gap;
            fresh(); p.v[P_GATE_DEPTH] = 127; p.v[P_GATE_PAT] = (uint8_t)(pat2 * 8); chain_clock(&c, fpb); chain_start(&c);
            sine(1000, 0.5f, 0.5f, 0, 88200); run(0, 88192);
            gap = 20 * log10(rms(L, (uint32_t)(stepf * 0.8f), (uint32_t)(stepf * 0.15f)) / 0.3536 + 1e-12);
            printf("     (between two open steps side by side: %.1f dB)\n", gap);
            check((LAW_GATE[pat2] & 3) == 3 && gap < -40.0, "two open steps in a row are cut apart", "");
        }
        fresh(); p.v[P_GATE_DEPTH] = 127; p.v[P_GATE_PAT] = 8; p.v[P_SPACE] = 100; p.v[P_DELAY] = 100; p.v[P_DELAY_FB] = 80; chain_clock(&c, fpb); chain_start(&c);
        sine(1000, 0.5f, 0.5f, 0, 88200); run(0, 88192); ok = 1;
        for (s = 8; s < 16; s++) if (!(LAW_GATE[1] >> s & 1)) { double lv = 20 * log10(rms(L, (uint32_t)(s * stepf + stepf * 0.3f), (uint32_t)(stepf * 0.6f)) / 0.3536 + 1e-12); if (lv > -40.0) { ok = 0; printf("     (with reverb and delay, off step %u: %.1f dB)\n", s, lv); break; } }
        check(ok, "the gate is last: nothing of the reverb or the delay comes through a shut step", "");
        fresh(); p.v[P_GATE_DEPTH] = 0; p.v[P_GATE_PAT] = 8; chain_clock(&c, fpb); sine(1000, 0.5f, 0.5f, 0, 44100); run(0, 44096);
        check(fabs(20 * log10(rms(L, 8192, 30000) / 0.3536)) < 0.1, "the gate at no depth changes nothing", "");
    }
    {   /* the reverb */
        double e0, e1, e2;
        fresh(); p.v[P_SPACE] = 127; memset(L, 0, sizeof L); memset(R, 0, sizeof R); for (i = 0; i < 64; i++) L[i] = R[i] = 0.5f; run(0, N - 64);
        e0 = 20 * log10(rms(L, 4410, 4410) + 1e-12); e1 = 20 * log10(rms(L, 2 * 44100, 4410) + 1e-12); e2 = 20 * log10(rms(L, 12 * 44100, 4410) + 1e-12);
        { int grows = 0; double last = 1e9; for (i = 1; i < 13; i++) { double e = rms(L, i * 44100, 22050); if (e > last * 1.05) grows = 1; last = e; }
          printf("     (the reverb after a burst: %.1f dB at 0.1 s, %.1f at 2 s, %.1f at 12 s)\n", e0, e1, e2);
          check(e0 - e1 < 60.0 && e0 - e2 > 60.0 && !grows, "the reverb: 60 dB down somewhere between 2 and 12 s, never growing", ""); }
        { double ll = 0, rr = 0, lr = 0; for (i = 4410; i < 44100; i++) { ll += L[i] * L[i]; rr += R[i] * R[i]; lr += L[i] * R[i]; } check(lr / sqrt(ll * rr) < 0.6, "the reverb is wide: left and right differ", ""); }
    }
    fresh(); sine(100, 0.5f, 0.5f, 1.5708f, 44100); run(0, 44096);
    { double ll = 0, rr = 0, lr = 0; for (i = 22050; i < 44000; i++) { ll += L[i] * L[i]; rr += R[i] * R[i]; lr += L[i] * R[i]; }
      printf("     (100 Hz that went in a quarter-turn apart comes out with correlation %.2f)\n", lr / sqrt(ll * rr));
      check(lr / sqrt(ll * rr) > 0.95, "the lows come out the same in both speakers", ""); }
    fresh(); sine(3000, 0.5f, 0.5f, 1.5708f, 44100); run(0, 44096);
    { double ll = 0, rr = 0, lr = 0; for (i = 22050; i < 44000; i++) { ll += L[i] * L[i]; rr += R[i] * R[i]; lr += L[i] * R[i]; } check(fabs(lr / sqrt(ll * rr)) < 0.2, "the highs keep their width", ""); }

    fresh(); p.v[P_DELAY] = 127; p.v[P_SPACE] = 127; p.v[P_DELAY_FB] = 127; sine(220, 4.0f, 4.0f, 0.5f, 44100 * 4); run(0, 44096 * 4);
    { float pk = 0; for (i = 0; i < 44096 * 4; i++) { if (fabsf(L[i]) > pk) pk = fabsf(L[i]); if (fabsf(R[i]) > pk) pk = fabsf(R[i]); if (!isfinite(L[i])) pk = 99; }
      printf("     (12 dB over full scale in, everything up: peak out %.3f)\n", pk);
      check(pk <= 1.0f, "the limiter: never over full scale", ""); }

    {   /* the default sound with its delay and reverb up leaves the limiter almost nothing to do */
        static voice_t v; static float l[64], r[64]; int k, notes[4] = {57, 64, 71, 72}; float mn = 1, sum = 0; int cnt = 0;
        fresh(); voice_init(&v, RATE, 21, 13); p.v[P_DELAY] = 58; p.v[P_DELAY_FB] = 45; p.v[P_SPACE] = 55;
        for (k = 0; k < 44100 * 8 / 64; k++) {
            if (k % 150 == 0) { voice_note_off(&v, notes[(k / 150 + 3) % 4]); voice_note_on(&v, notes[(k / 150) % 4], 100); }
            voice_render(&v, &p, l, r, 64); chain_render(&c, &p, l, r, 64);
            if (k > 300) { if (c.env < mn) mn = c.env; sum += 20 * log10f(c.env); cnt++; }
        }
        printf("     (a lead line with delay and reverb: the limiter's gain lowest %.1f dB, mean %.2f dB)\n", 20 * log10f(mn), sum / cnt);
        check(20 * log10f(mn) > -1.5f && sum / cnt > -0.3f, "a lead with its effects up hardly touches the limiter", "");
    }
    printf(fails ? "FAIL chain_test: %d failed\n" : "chain_test: all ok\n", fails);
    return fails != 0;
}
