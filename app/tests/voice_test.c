/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alex Trzyna */
/* The voice's tests: which note sounds, glide, legato, the layers, the filters, the extremes. */
#include "voice.h"
#include "spec.h"

static voice_t v;
static preset_t p;
static float L[NFFT + 8192], R[NFFT + 8192];
/* (the first NFFT + 8192 frames are kept in L and R; a longer run's later frames are rendered and let go) */
static void run(uint32_t frames)
{
    static float sl[64], sr[64];
    uint32_t k;
    for (k = 0; k < frames; k += 64) {
        if (k + 64 <= NFFT + 8192) voice_render(&v, &p, L + k, R + k, 64);
        else voice_render(&v, &p, sl, sr, 64);
    }
}
static double rms_db(const float *x, uint32_t n) { double e = 0; uint32_t i; for (i = 0; i < n; i++) e += (double)x[i] * x[i]; return 10 * log10(e / n + 1e-30); }
static void fresh(void) { voice_init(&v, RATE, 21, 13); preset_default(&p); }
static double band_db(double lo, double hi) { double e = 0; int i; for (i = (int)(lo * NFFT / RATE); i < (int)(hi * NFFT / RATE) && i < NFFT / 2; i++) e += pow(10, mag[i] / 10); return 10 * log10(e + 1e-30); }

int main(void)
{
    uint32_t i;
    double db;

    {   /* three keys, every order of pressing and of letting go */
        static const int ord[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}}, key[3] = {57, 60, 64};
        int a, b, ok = 1;
        for (a = 0; a < 6 && ok; a++) for (b = 0; b < 6 && ok; b++) {
            int down[3] = {0, 0, 0}, when[3] = {0, 0, 0}, t = 0, k, s;
            fresh();
            for (s = 0; s < 3; s++) { k = ord[a][s]; voice_note_on(&v, key[k], 100); down[k] = 1; when[k] = ++t; run(64);
                if (voice_note(&v) != key[k]) ok = 0; }
            for (s = 0; s < 3; s++) { int want = -1, best = 0, j; k = ord[b][s]; voice_note_off(&v, key[k]); down[k] = 0; run(64);
                for (j = 0; j < 3; j++) if (down[j] && when[j] > best) { best = when[j]; want = key[j]; }
                if (voice_note(&v) != want) ok = 0; }
        }
        check(ok, "three keys in every order: the newest key still down sounds; none when all are up", "");
        fresh(); p.v[P_RELEASE] = 20; voice_note_on(&v, 60, 100); run(8192); voice_note_off(&v, 60); run(44100);
        db = rms_db(L + 40000, 4096); printf("     (a second after the key is up: %.1f dB)\n", db);
        check(db < -80.0, "after the release it is silent", "");
        fresh(); voice_note_on(&v, 60, 100); voice_note_on(&v, 60, 100); voice_note_off(&v, 60); run(64);
        check(voice_note(&v) == -1, "a key pressed twice and let go once: nothing held", "");
        fresh(); for (i = 0; i < 20; i++) voice_note_on(&v, 40 + (int)i, 100); for (i = 0; i < 20; i++) voice_note_off(&v, 40 + (int)i); run(64);
        check(voice_note(&v) == -1, "twenty keys down and up: nothing stuck", "");
    }
    {   /* glide */
        double h0, h1, h2;
        fresh(); p.v[P_GLIDE] = 64; voice_note_on(&v, 57, 100); run(4096); h0 = voice_hz(&v);
        voice_note_on(&v, 69, 100); run(256); h1 = voice_hz(&v); run(88200); h2 = voice_hz(&v);
        printf("     (legato A3 to A4 with glide: %.1f, then %.1f, then %.1f Hz)\n", h0, h1, h2);
        check(fabs(h0 - 220) < 1 && h1 > 222 && h1 < 438 && fabs(h2 - 440) < 1, "glide: a legato change passes through the pitches between", "");
        fresh(); p.v[P_GLIDE] = 0; voice_note_on(&v, 57, 100); run(4096); voice_note_on(&v, 69, 100); run(64);
        check(fabs(voice_hz(&v) - 440) < 1, "no glide: the next block is at the new pitch", "");
        fresh(); p.v[P_GLIDE] = 64; voice_note_on(&v, 57, 100); run(4096); voice_note_off(&v, 57); run(4096); voice_note_on(&v, 69, 100); run(64);
        check(fabs(voice_hz(&v) - 440) < 1, "a detached note does not glide", "");
        fresh(); p.v[P_GLIDE] = 64; p.v[P_GLIDE_ALWAYS] = 127; voice_note_on(&v, 57, 100); run(4096); voice_note_off(&v, 57); run(4096); voice_note_on(&v, 69, 100); run(256);
        check(voice_hz(&v) < 438, "unless glide is set to always", "");
    }
    {   /* legato keeps the envelope; a detached note starts it again */
        double before, after;
        fresh(); p.v[P_ATTACK] = 70; p.v[P_DECAY] = 40; p.v[P_SUSTAIN] = 60; p.v[P_DETUNE] = 0; p.v[P_LAYERS] = 0;
        voice_note_on(&v, 57, 100); run(88200); before = voice_level(&v); voice_note_on(&v, 64, 100); run(64); after = voice_level(&v);
        printf("     (level before a legato change %.3f, after %.3f)\n", before, after);
        check(fabs(20 * log10(after / before)) < 1.0, "legato: the level does not dip or jump", "");
        voice_note_off(&v, 64); voice_note_off(&v, 57); run(44100); voice_note_on(&v, 60, 100); run(64); before = voice_level(&v); run(22050); after = voice_level(&v);
        check(before < 0.3 && after > before + 0.2, "a detached note starts the attack again", "");
    }
    {   /* the sub: an octave below, the same in both speakers */
        static float M[NFFT], S[NFFT]; double m, s;
        fresh(); p.v[P_LAYERS] = 127; p.v[P_SUB_LVL] = 127; p.v[P_OCT_LVL] = 0; p.v[P_AIR_LVL] = 0; p.v[P_CUTOFF] = 127;
        voice_note_on(&v, 69, 100); run(8192); run(NFFT);
        for (i = 0; i < NFFT; i++) { M[i] = L[i] + R[i]; S[i] = L[i] - R[i]; }
        spectrum(M); peak_hz(200, 240, &m); spectrum(S); peak_hz(200, 240, &s);
        printf("     (at 220 Hz under A4: the middle %.1f dB, the sides %.1f dB)\n", m, s);
        check(m - s > 40.0, "the sub is an octave below and centred", "");
        fresh(); p.v[P_LAYERS] = 0; p.v[P_CUTOFF] = 127; voice_note_on(&v, 69, 100); run(8192); run(NFFT);
        for (i = 0; i < NFFT; i++) M[i] = L[i] + R[i];
        { double f; spectrum(M); peak_hz(400, 480, &f); peak_hz(200, 240, &s); check(f - s > 40.0, "layers at zero: no sub", ""); }
    }
    {   /* the high-pass follows the note */
        static float M[NFFT]; int ok = 1; int n;
        for (n = 33; n <= 81; n += 48) {
            double f0 = 440.0 * pow(2, (n - 69) / 12.0), under, note;
            fresh(); p.v[P_LAYERS] = 0; p.v[P_CUTOFF] = 127; p.v[P_DETUNE] = 100; voice_note_on(&v, n, 100); run(8192); run(NFFT);
            for (i = 0; i < NFFT; i++) M[i] = L[i] + R[i];
            spectrum(M); under = band_db(10, f0 * 0.5); note = band_db(f0 * 0.8, f0 * 1.25);
            printf("     (note %d: under half its frequency %.1f dB against the note)\n", n, under - note);
            if (under - note > -24.0) ok = 0;
        }
        check(ok, "the high-pass tracks: little under half the note's frequency, low and high", "");
    }
    {   /* cutoff and resonance */
        static float M[NFFT]; double open, shut; int ok = 1;
        fresh(); p.v[P_CUTOFF] = 127; p.v[P_ENV] = 0; voice_note_on(&v, 57, 100); run(8192); run(NFFT); for (i = 0; i < NFFT; i++) M[i] = L[i] + R[i]; spectrum(M); open = band_db(5000, 16000);
        fresh(); p.v[P_CUTOFF] = 0; p.v[P_ENV] = 0; voice_note_on(&v, 57, 100); run(8192); run(NFFT); for (i = 0; i < NFFT; i++) M[i] = L[i] + R[i]; spectrum(M); shut = band_db(5000, 16000);
        printf("     (above 5 kHz: open %.1f dB, shut %.1f dB)\n", open, shut);
        check(open - shut > 30.0, "the cutoff: shut takes at least 30 dB off the top", "");
        fresh(); p.v[P_CUTOFF] = 70; p.v[P_ENV] = 0; p.v[P_RESO] = 127; p.v[P_DRIVE] = 127; voice_note_on(&v, 45, 100); run(NFFT);
        for (i = 0; i < NFFT; i++) if (!isfinite(L[i]) || fabsf(L[i]) > 4.0f) ok = 0;
        check(ok, "full resonance and drive: finite and bounded", "");
    }
    {   /* extremes */
        int ok = 1, k, e, n; static const int notes[3] = {0, 60, 127};
        for (e = 0; e < 2 + 2 * P_N && ok; e++) for (n = 0; n < 3 && ok; n++) {
            fresh();
            if (e < 2) for (k = 0; k < P_N; k++) p.v[k] = e ? 127 : 0;
            else p.v[(e - 2) / 2] = (e & 1) ? 127 : 0;
            voice_note_on(&v, notes[n], 127); voice_bend(&v, 16383); run(4096); voice_bend(&v, 0); voice_note_on(&v, 127 - notes[n], 1); run(4096); voice_note_off(&v, notes[n]); voice_note_off(&v, 127 - notes[n]); run(2048);
            for (i = 0; i < 10240; i++) if (!isfinite(L[i]) || !isfinite(R[i]) || fabsf(L[i]) > 4.0f || fabsf(R[i]) > 4.0f) { ok = 0; printf("     (case %d note %d: %g at %u)\n", e, notes[n], L[i], i); break; }
        }
        check(ok, "every control at its ends, alone and together, at the lowest, middle and highest notes: finite, under 4", "");
    }
    {   /* velocity */
        double a, b;
        fresh(); p.v[P_VEL] = 0; p.v[P_CUTOFF] = 50; voice_note_on(&v, 57, 1); run(16384); a = rms_db(L + 8192, 8192);
        fresh(); p.v[P_VEL] = 0; p.v[P_CUTOFF] = 50; voice_note_on(&v, 57, 127); run(16384); b = rms_db(L + 8192, 8192);
        check(fabs(a - b) < 0.01, "velocity at zero depth changes nothing", "");
        fresh(); p.v[P_VEL] = 127; p.v[P_CUTOFF] = 50; voice_note_on(&v, 57, 1); run(16384); a = rms_db(L + 8192, 8192);
        fresh(); p.v[P_VEL] = 127; p.v[P_CUTOFF] = 50; voice_note_on(&v, 57, 127); run(16384); b = rms_db(L + 8192, 8192);
        printf("     (velocity at full depth: soft %.1f dB, hard %.1f dB)\n", a, b);
        check(b - a > 1.0, "velocity at full depth: a hard note is brighter and louder", "");
    }
    {   /* free-running: a note does not reset the saws */
        static float A[256];
        fresh(); voice_note_on(&v, 60, 100); run(256); memcpy(A, L, sizeof A);
        fresh(); run(960); voice_note_on(&v, 60, 100); run(256);
        { double d = 0; for (i = 0; i < 256; i++) d += fabs(A[i] - L[i]); check(d > 0.5, "free-running: the same note later starts somewhere else in the saws", ""); }
    }
    {   /* the level a preset comes out at */
        fresh(); voice_note_on(&v, 57, 100); run(8192); run(32768);
        { float pk = 0; for (i = 0; i < 32768; i++) { if (fabsf(L[i]) > pk) pk = fabsf(L[i]); if (fabsf(R[i]) > pk) pk = fabsf(R[i]); }
          printf("     (the default sound: peak %.2f, level %.1f dB)\n", pk, rms_db(L, 32768));
          check(pk < 1.0f && rms_db(L, 32768) > -24.0, "the default sound is neither clipped nor faint", ""); }
    }
    {   /* vibrato, the wheel, key pressure */
        static float hz[1100]; int k, nb = 44100 * 3 / 2 / 64, cross = 0; double early = 0, late = 0, c;
        #define CENTS(x) (1200.0 * log2((x) / 440.0))
        fresh(); voice_note_on(&v, 69, 100); for (k = 0; k < nb; k++) { voice_render(&v, &p, L, R, 64); hz[k] = voice_hz(&v); }
        for (k = 0; k < nb; k++) if (fabs(CENTS(hz[k])) > late) late = fabs(CENTS(hz[k]));
        check(late < 0.01, "no vibrato set, no wheel, no pressure: the pitch stands still", "");
        fresh(); p.v[P_VIB] = 64; p.v[P_VIB_RATE] = 64; voice_note_on(&v, 69, 100); for (k = 0; k < nb; k++) { voice_render(&v, &p, L, R, 64); hz[k] = voice_hz(&v); }
        for (k = 0; k < nb; k++) { c = CENTS(hz[k]); if (k * 64 < 44100 * 6 / 100) { if (fabs(c) > early) early = fabs(c); } else if (k * 64 > 44100 / 2) { if (fabs(c) > late) late = fabs(c); if (k && (c > 0) != (CENTS(hz[k - 1]) > 0)) cross++; } }
        printf("     (vibrato at half: %.1f cents in the first 60 ms, %.1f cents later, %d crossings in a second)\n", early, late, cross);
        check(early < 2.0 && late > 30.0 && late < 70.0 && cross >= 9 && cross <= 15, "vibrato comes in after the note has started, about half a semitone at half depth, about 6 Hz at half rate", "");
        fresh(); p.v[P_WHEEL_TO] = 127; voice_note_on(&v, 69, 100); voice_wheel(&v, 127); late = 0; for (k = 0; k < 200; k++) { voice_render(&v, &p, L, R, 64); if (fabs(CENTS(voice_hz(&v))) > late) late = fabs(CENTS(voice_hz(&v))); }
        check(late > 60.0 && late < 110.0, "the wheel adds vibrato at once, up to a semitone", "");
        fresh(); p.v[P_PRESS_VIB] = 127; p.v[P_PRESS_CUT] = 0; voice_note_on(&v, 69, 100); voice_pressure(&v, 127); late = 0; for (k = 0; k < 300; k++) { voice_render(&v, &p, L, R, 64); if (fabs(CENTS(voice_hz(&v))) > late) late = fabs(CENTS(voice_hz(&v))); }
        check(late > 60.0, "pressing into a key adds vibrato", "");
        {
            double hf[2]; int pr; float step = 0, last = 0;
            for (pr = 0; pr < 2; pr++) { double e = 0;
                fresh(); p.v[P_CUTOFF] = 40; p.v[P_ENV] = 0; p.v[P_PRESS_CUT] = 127; p.v[P_PRESS_VIB] = 0; voice_note_on(&v, 57, 100); run(8192); if (pr) voice_pressure(&v, 127); run(32768);
                for (i = 16384; i < 32768; i++) e += (double)(L[i] - L[i - 1]) * (L[i] - L[i - 1]); hf[pr] = 10 * log10(e + 1e-20);
                if (pr) for (i = 1; i < 8192; i++) { if (fabsf(L[i] - last) > step) step = fabsf(L[i] - last); last = L[i]; } }
            printf("     (the top of the sound with a key pressed hard: %.1f dB up; the largest step as it lands %.3f)\n", hf[1] - hf[0], step);
            check(hf[1] - hf[0] > 10.0 && step < 0.3, "pressing into a key opens the filter, smoothly", "");
        }
        fresh(); p.v[P_PRESS_CUT] = 127; p.v[P_PRESS_VIB] = 127; p.v[P_WHEEL_TO] = 127; p.v[P_VIB] = 127; p.v[P_VIB_RATE] = 127; p.v[P_CUTOFF] = 127; p.v[P_RESO] = 127; p.v[P_DRIVE] = 127;
        voice_note_on(&v, 127, 127); voice_wheel(&v, 127); voice_pressure(&v, 127); run(16384);
        { int ok = 1; for (i = 0; i < 16384; i++) if (!isfinite(L[i]) || fabsf(L[i]) > 4.0f) ok = 0; check(ok, "everything that moves the pitch and the filter at once, at the top key: finite, bounded", ""); }
    }
    printf(fails ? "FAIL voice_test: %d failed\n" : "voice_test: all ok\n", fails);
    return fails != 0;
}
