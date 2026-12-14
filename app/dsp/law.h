/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alex Trzyna */
/* ANTHEM's laws: how a knob becomes a detune, how the centre and side saws share the level. The shapes are the classic
 * supersaw's as published (A. Szabo, "How to Emulate the Super Saw", KTH 2010): a detune curve that is fine over the
 * first half of the knob and wide at its end, side saws at uneven offsets, a centre that dips as the sides rise. */
#pragma once
#include <stdint.h>

/* the outer saw's relative offset at full detune (the lower one's, the widest), and the classic seven's six side saws
 * against it: uneven, and not quite the same below as above (measured, Szabo table 3.1) */
#define LAW_OUTER 0.11002313f
static const float LAW_SEVEN[6] = {-0.01952356f / 0.11002313f, 0.01991221f / 0.11002313f, -0.06288439f / 0.11002313f,
                                   0.06216538f / 0.11002313f, -1.0f, 0.10745242f / 0.11002313f};
static inline float law_place(float u)           /* a saw at u (0 centre .. 1 outermost) of a bank of any size: 0..1 */
{
    static const float at[4] = {0.0f, 0.0197f / 0.110f, 0.0625f / 0.110f, 1.0f};
    float x = u * 3.0f;
    int i = x >= 2.0f ? 2 : x >= 1.0f ? 1 : 0;
    return at[i] + (at[i + 1] - at[i]) * (x - (float)i);
}
/* the detune knob, 0..1 -> the outer saw's relative offset: the published curve (an eleventh-order fit to the measured
 * one; here its values at 33 points, joined by lines: the fit's own coefficients are too large for single floats).
 * Half the knob is a tenth of the range. */
static inline float law_detune(float k)
{
    static const float y[33] = {
        0.000000f, 0.009914f, 0.010384f, 0.015194f, 0.022885f, 0.030446f, 0.036597f, 0.041750f,
        0.046935f, 0.052882f, 0.059638f, 0.066699f, 0.073420f, 0.079453f, 0.085001f, 0.090815f,
        0.097955f, 0.107418f, 0.119806f, 0.135164f, 0.153060f, 0.172894f, 0.194290f, 0.217341f,
        0.242459f, 0.269702f, 0.297737f, 0.323210f, 0.342255f, 0.357290f, 0.394292f, 0.538489f,
        1.000000f};
    float x;
    int i;
    if (k <= 0.0f) return 0.0f;
    if (k >= 1.0f) return LAW_OUTER;
    x = k * 32.0f; i = (int)x;
    return LAW_OUTER * (y[i] + (y[i + 1] - y[i]) * (x - (float)i));
}
/* the mix knob, 0..1 -> the centre saw's level and each side saw's (of six) */
static inline float law_centre(float m) { return -0.55366f * m + 0.99785f; }
static inline float law_side(float m) { return -0.73764f * m * m + 1.2841f * m + 0.044372f; }

/* the gate's patterns: sixteen steps each, the first step the lowest bit; 0 is open (no gate) */
static const uint16_t LAW_GATE[16] = {
    0xFFFF, 0x5555, 0x7777, 0xDDDD, 0x5F5F, 0x75D7, 0xB6DB, 0x6DB6,
    0xF5F5, 0x5757, 0xD5D5, 0xBBBB, 0x7F7F, 0x5D75, 0xEEEE, 0xAAAA };
