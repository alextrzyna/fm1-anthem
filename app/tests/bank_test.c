/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alex Trzyna */
/* The saw bank's tests: tuning, cleanliness, the laws, the spread, beating, drift. */
#include "bank.h"
#include "law.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spec.h"

static float L[NFFT + 4096], R[NFFT + 4096];
static void run(bank_t *b, float hz, float det, float width, float mix, uint32_t frames)
{
    uint32_t k;
    for (k = 0; k < frames; k += 64) { bank_set(b, hz, det, width, mix, 1.0f); bank_render(b, L + k, R + k, 64); }
}
int main(void)
{
    static bank_t b, c;
    double db, f, f0[BANK_MAX];
    uint32_t i;

    bank_init(&b, 1, 1, RATE); run(&b, 440.0f, 0, 0, 0, 4096); run(&b, 440.0f, 0, 0, 0, NFFT);
    spectrum(L); f = peak_hz(100, 1000, &db);
    printf("     (one saw at 440: %.3f Hz)\n", f);
    check(fabs(f - 440.0) < 0.5, "one saw is in tune", "");
    { double h2; peak_hz(860, 900, &h2); printf("     (its second harmonic: %.1f dB under the first; a saw's is 6.0)\n", db - h2);
      check(fabs((db - h2) - 6.02) < 0.5, "it is a saw: the second harmonic 6 dB under the first", ""); }

    bank_init(&b, 1, 2, RATE); run(&b, 2093.0f, 0, 0, 0, 4096); run(&b, 2093.0f, 0, 0, 0, NFFT);
    spectrum(L); f0[0] = peak_hz(1500, 2500, &db);
    { double under = dirt(f0, 1, 20, f0[0] - 30, 30, db), all = dirt(f0, 1, 20, 16000, 30, db);
      printf("     (C7: worst not-a-harmonic under the note %.1f dB, anywhere to 16 kHz %.1f dB)\n", under, all);
      check(under <= -60.0 && all <= -60.0, "clean at C7: nothing that is not a harmonic within 60 dB of the note", ""); }

    bank_init(&b, 7, 3, RATE); run(&b, 2093.0f, 1, 1, 1, 4096); run(&b, 2093.0f, 1, 1, 1, NFFT);
    for (i = 0; i < 7; i++) f0[i] = bank_hz(&b, i);
    { static float M[NFFT]; for (i = 0; i < NFFT; i++) M[i] = L[i] + R[i]; spectrum(M); }
    peak_hz(1500, 2600, &db);
    { double all = dirt(f0, 7, 20, 16000, 40, db); printf("     (seven saws at C7, full detune: worst %.1f dB)\n", all);
      check(all <= -55.0, "clean when detuned high", ""); }

    { int rising = 1; float k, last = -1.0f;
      for (k = 0.0f; k <= 1.0001f; k += 0.01f) { float d = law_detune(k); if (d <= last && k > 0.0f) rising = 0; last = d; }
      check(law_detune(0) == 0.0f && rising && law_detune(0.5f) <= 0.25f * law_detune(1.0f) && fabsf(law_detune(1.0f) - LAW_OUTER) < 0.01f * LAW_OUTER,
            "the detune law: nothing at zero, always rising, fine over the first half, the outer offset at full", ""); }

    bank_init(&b, 7, 4, RATE); run(&b, 220.0f, 1, 0, 1, 4096); run(&b, 220.0f, 1, 0, 1, NFFT);
    spectrum(L);
    { static const double want[7] = {0, -0.01952356, 0.01991221, -0.06288439, 0.06216538, -0.11002313, 0.10745242};   /* as measured (Szabo) */ int ok = 1;
      for (i = 0; i < 7; i++) { double w = 220.0 * (1.0 + want[i]), g = peak_hz(w - 1.5, w + 1.5, 0); if (fabs(g - w) > 0.45) { ok = 0; printf("     (saw %u: %.2f, wanted %.2f)\n", i, g, w); } }
      check(ok, "seven saws sit at the classic offsets (within their drift)", ""); }

    bank_init(&b, 7, 5, RATE); bank_init(&c, 7, 5, RATE); run(&c, 220.0f, 0.5f, 1, 1, 960);
    run(&b, 220.0f, 0.5f, 1, 1, 64); { static float A[64]; memcpy(A, L, sizeof A); run(&c, 220.0f, 0.5f, 1, 1, 64);
      { double d = 0; for (i = 0; i < 64; i++) d += fabs(A[i] - L[i]); check(d > 1.0, "free-running: a bank that has run is somewhere else", ""); } }

    bank_init(&b, 21, 6, RATE); run(&b, 220.0f, 0.5f, 1, 1, NFFT);
    { double ll = 0, rr = 0, lr = 0, mm = 0; for (i = 0; i < NFFT; i++) { ll += L[i] * L[i]; rr += R[i] * R[i]; lr += L[i] * R[i]; mm += 0.25 * (L[i] + R[i]) * (L[i] + R[i]); }
      printf("     (21 saws wide: correlation %.2f, mono sum %.1f dB against left)\n", lr / sqrt(ll * rr), 10 * log10(mm / ll));
      check(lr / sqrt(ll * rr) < 0.9 && fabs(10 * log10(mm / ll)) < 3.0 + 3.0 && 10 * log10(mm / ll) > -6.0, "wide: left and right differ, and the mono sum keeps its level", ""); }
    bank_init(&b, 21, 6, RATE); run(&b, 220.0f, 0.5f, 0, 1, 4096);
    { double d = 0; for (i = 0; i < 4096; i++) d += fabs(L[i] - R[i]); check(d < 1e-3, "width 0: left equals right", ""); }

    bank_init(&b, 21, 7, RATE);
    { static float lv[200]; int n = 0, j, k2; uint32_t k;
      for (k = 0; k < 2 * 44100u / 441u; k++) { double e = 0; run(&b, 220.0f, 0.3f, 0, 1, 448); for (i = 0; i < 441; i++) e += L[i] * L[i]; lv[n++] = (float)(10 * log10(e / 441 + 1e-20)); }
      for (j = 0; j < n; j++) for (k2 = j + 1; k2 < n; k2++) if (lv[k2] < lv[j]) { float t = lv[j]; lv[j] = lv[k2]; lv[k2] = t; }
      printf("     (21 saws, detune 0.3: level moves %.1f dB between its 10th and 90th percentile)\n", lv[n * 9 / 10] - lv[n / 10]);
      check(lv[n * 9 / 10] - lv[n / 10] >= 1.0, "it beats: the level moves by at least 1 dB", ""); }

    bank_init(&b, 1, 8, RATE);
    { double lo = 1e9, hi = 0; uint32_t k; for (k = 0; k < 10 * 44100u / 64u; k++) { bank_set(&b, 440.0f, 0, 0, 0, 1.0f); f = bank_hz(&b, 0); if (f < lo) lo = f; if (f > hi) hi = f; }
      printf("     (one saw over 10 s wanders %.2f cents)\n", 1200 * log2(hi / lo));
      check(1200 * log2(hi / lo) > 0.2 && 1200 * log2(hi / lo) < 5.0, "drift: it wanders, by less than 5 cents", ""); }

    bank_init(&b, BANK_MAX, 9, RATE); run(&b, 20000.0f, 1, 1, 1, 4096); run(&b, 8.0f, 1, 1, 1, 4096);
    { int ok = 1; for (i = 0; i < 4096; i++) if (!isfinite(L[i]) || !isfinite(R[i]) || fabsf(L[i]) > 64.0f) ok = 0; check(ok, "the highest and lowest pitches: finite", ""); }

    printf(fails ? "FAIL bank_test: %d failed\n" : "bank_test: all ok\n", fails);
    return fails != 0;
}
