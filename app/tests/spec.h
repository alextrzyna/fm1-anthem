/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alex Trzyna */
/* The tests' ears: a spectrum, its peaks, what is in it that is not a harmonic. */
#pragma once
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RATE 44100.0f
#define NFFT 65536
static int fails;
static void check(int ok, const char *what, const char *fmt, ...)
{
    (void)fmt;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}
static double re[NFFT], im[NFFT], mag[NFFT / 2];
static void fft(void)
{
    int i, j, k, len;
    for (i = 1, j = 0; i < NFFT; i++) {
        int bit = NFFT >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (len = 2; len <= NFFT; len <<= 1) {
        double ang = -2.0 * M_PI / len, wr = cos(ang), wi = sin(ang);
        for (i = 0; i < NFFT; i += len) {
            double cr = 1.0, ci = 0.0;
            for (k = 0; k < len / 2; k++) {
                double ur = re[i + k], ui = im[i + k], vr = re[i + k + len / 2] * cr - im[i + k + len / 2] * ci, vi = re[i + k + len / 2] * ci + im[i + k + len / 2] * cr;
                re[i + k] = ur + vr; im[i + k] = ui + vi; re[i + k + len / 2] = ur - vr; im[i + k + len / 2] = ui - vi;
                { double t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t; }
            }
        }
    }
}
/* the spectrum of x (NFFT samples), a 4-term Blackman-Harris window; mag in dB */
__attribute__((unused)) static void spectrum(const float *x)
{
    int i;
    for (i = 0; i < NFFT; i++) {
        double a = 2.0 * M_PI * i / (NFFT - 1), w = 0.35875 - 0.48829 * cos(a) + 0.14128 * cos(2 * a) - 0.01168 * cos(3 * a);
        re[i] = x[i] * w; im[i] = 0.0;
    }
    fft();
    for (i = 0; i < NFFT / 2; i++) mag[i] = 10.0 * log10(re[i] * re[i] + im[i] * im[i] + 1e-30);
}
#define HZ(bin) ((double)(bin) * RATE / NFFT)
__attribute__((unused)) static double peak_hz(double lo, double hi, double *db)   /* the strongest bin in a range, refined by its neighbours */
{
    int i, b = -1;
    for (i = (int)(lo * NFFT / RATE); i <= (int)(hi * NFFT / RATE) && i < NFFT / 2 - 1; i++) if (i > 0 && (b < 0 || mag[i] > mag[b])) b = i;
    { double a = mag[b - 1], c = mag[b + 1], m = mag[b], d = 0.5 * (a - c) / (a - 2 * m + c); if (db) *db = m; return HZ(b + d); }
}
/* the worst level, dB under the fundamental, of bins not within `near` Hz of any multiple of the fundamentals given,
 * between lo and hi Hz */
__attribute__((unused)) static double dirt(const double *f0, int nf, double lo, double hi, double near, double ref)
{
    int i, j; double worst = -400.0;
    for (i = (int)(lo * NFFT / RATE); i < (int)(hi * NFFT / RATE) && i < NFFT / 2; i++) {
        double hz = HZ(i); int harm = 0;
        for (j = 0; j < nf && !harm; j++) { double k = floor(hz / f0[j] + 0.5); if (k >= 1 && fabs(hz - k * f0[j]) <= near + k * 0.02) harm = 1; }
        if (!harm && mag[i] - ref > worst) worst = mag[i] - ref;
    }
    return worst;
}

