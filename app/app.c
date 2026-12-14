/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal (the template this began as)
 * Copyright (C) 2026 Alex Trzyna */
/* ANTHEM's app: one supersaw voice (dsp/voice.c, dsp/bank.c) and its chain (dsp/chain.c), six pages of knobs, fourteen
 * sounds, the ridges on the screen. It began as fm1-base's template app, whose handling of the keys, the octave, MIDI and
 * the screen reader it keeps. Part of the unity build (device/unity.c, host/plat_host.c), after the platform:
 * gfx.c and announce.c are in scope. */
#include "fastmath.h"

#define SET_MAGIC 0x414E5431u            /* "ANT1": ANTHEM's section of the shared block (shared.h); anything else: defaults */
typedef struct {
    uint32_t magic;
    int8_t octave;                       /* -2 .. +2 */
    uint8_t wave;                        /* 0 sine, 1 triangle */
    uint8_t ble_off;                     /* Bluetooth switched off (REC held); 0, the default: on */
    uint8_t preset;                      /* the sound chosen: 0..5 ours, 6..13 the player's */
} settings_t;
#include "shared.h"
#define SH_USER (SH_ANTHEM + 16u)         /* the player's sounds, after the settings */
static settings_t set;
static uint8_t set_dirty;                /* changed since the last save: SAVE is lit */

static const char *const WAVE_NAME[] = {"SINE", "TRIANGLE"};
/* the controls by their names in plat.h, in its order */
static const char *const BTN_NAME[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                                         "PLAY", "REC", "OCT-", "OCT+"};
static const char *const ENC_NAME[NE] = {"SELECT", "ALGO", "PRESET", "K1", "K2", "K3", "K4"};

/* ------------------------------------------------------------------ voice --- */
/* ANTHEM's one voice (dsp/voice.c) and the sound it plays (every control 0..127). MIDI plays it from the audio
 * interrupt; the keys, from the main loop, leave their notes in a queue the interrupt empties. */
#include "dsp/voice.h"
#include "dsp/chain.h"
#include "dsp/law.h"
static voice_t voice;
static chain_t chain;
static PLAT_POOL uint32_t chain_mem[CHAIN_BYTES / 4u];
static uint32_t frames_now, clk_at[24], clk_n, clk_last;   /* a MIDI clock: when its last 24 ticks came */
static preset_t live;
static uint8_t cc_param[128];                /* a CC's control + 1, 0 none */
static volatile int32_t note_now = -1;     /* the last key or MIDI note down, -1 none (the screen's) */
static volatile uint32_t evq[16], ev_w, ev_r;   /* the keys' notes: note | velocity << 8 | on << 16 */
static volatile uint8_t stats_req, panic;
static volatile int16_t key_press = -1;       /* the keys' pressure for the voice (the main loop leaves it), -1 none new */
static float gain_now;                       /* glides to MASTER: no step at a block's edge */

static void note_on(int32_t note, uint32_t vel)     /* the main loop's (the keys) */
{
    evq[ev_w & 15u] = (uint32_t)note | (vel > 127u ? 127u : vel) << 8 | 1u << 16;
    ev_w++;
}
static void note_off(int32_t note)
{
    evq[ev_w & 15u] = (uint32_t)note;
    ev_w++;
}

static volatile uint32_t midi_last, midi_last_port, midi_count;   /* the last message in (shown), and how many */
static void midi_in(void)                    /* audio interrupt: the packets that came in, then the keys' notes */
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        if (st == 0xF8u) {                   /* a clock: a beat is the 24 ticks to this one */
            uint32_t i = clk_n % 24u;
            if (clk_n >= 24u) chain_clock(&chain, (float)(frames_now - clk_at[i]));
            clk_at[i] = clk_last = frames_now;
            clk_n++;
        } else if (st == 0xFAu)
            chain_start(&chain);
        if (st != 0xF8u && st != 0xFEu) {    /* (clock and active sensing would flood the screen) */
            midi_last = pkt;
            midi_last_port = (uint32_t)port;
            midi_count++;
        }
        if ((st & 0xF0u) == 0x90u && d2) {
            if (!clk_n && voice_note(&voice) < 0 && voice_level(&voice) == 0.0f) chain_start(&chain);   /* no clock: the gate's bar begins with a phrase */
            voice_note_on(&voice, (int)d1, (int)d2);
        }
        else if ((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u)
            voice_note_off(&voice, (int)d1);
        else if ((st & 0xF0u) == 0xE0u)
            voice_bend(&voice, (int)(d1 | d2 << 7));
        else if ((st & 0xF0u) == 0xD0u)      /* pressure: the channel's, or a key's */
            voice_pressure(&voice, (int)d1);
        else if ((st & 0xF0u) == 0xA0u)
            voice_pressure(&voice, (int)d2);
        else if ((st & 0xF0u) == 0xB0u) {
            if (d1 == 1u)                    /* the wheel */
                voice_wheel(&voice, (int)d2);
            else if (cc_param[d1])
                live.v[cc_param[d1] - 1u] = (uint8_t)d2;
            else if (d1 == 119u)             /* the load, for a script */
                stats_req = 1;
            else if (d1 == 120u || d1 == 123u) {
                int k;
                for (k = 0; k < 128; k++) voice_note_off(&voice, k);
            }
        }
    }
    if (key_press >= 0) { voice_pressure(&voice, key_press); key_press = -1; }
    while (ev_r != ev_w) {
        uint32_t e = evq[ev_r & 15u];
        ev_r++;
        if (e >> 16) {
            if (!clk_n && voice_note(&voice) < 0 && voice_level(&voice) == 0.0f) chain_start(&chain);
            voice_note_on(&voice, (int)(e & 0xFFu), (int)((e >> 8) & 0xFFu));
        }
        else voice_note_off(&voice, (int)(e & 0xFFu));
    }
    note_now = voice_note(&voice);
}

/* The chain runs a block behind the voice, on the second core while the first makes the next block (alone, the first
 * core does both in turn: the same sound, the same delay). */
static float vb_l[2][VOICE_CHUNK], vb_r[2][VOICE_CHUNK];
static uint32_t vb_n[2], vb_cur;
static void chain_job(uint32_t which) { chain_render(&chain, &live, vb_l[which], vb_r[which], vb_n[which]); }

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    const float gain = (float)master_q12 / 4096.0f * 8300000.0f;   /* MASTER, read once a block */
    midi_in();
    if (clk_n && frames_now - clk_last > 22050u) { clk_n = 0; chain_clock(&chain, 0.0f); }   /* the clock went */
    frames_now += n;
    if (panic) { uint32_t i; for (i = 0; i < 2 * n; i++) lr[i] = 0; return; }
    while (n) {
        const uint32_t c = n > VOICE_CHUNK ? VOICE_CHUNK : n, cur = vb_cur, prev = cur ^ 1u;
        const float dg = (gain - gain_now) / (float)c;
        uint32_t i, on2;
        if (vb_n[prev] != c) {               /* the first block, or one of another length: silence behind it */
            for (i = 0; i < c; i++) vb_l[prev][i] = vb_r[prev][i] = 0.0f;
            vb_n[prev] = c;
        }
        on2 = plat_cpu2_on() && plat_cpu2_run(chain_job, prev);
        voice_render(&voice, &live, vb_l[cur], vb_r[cur], c);
        vb_n[cur] = c;
        if (!on2 || plat_cpu2_wait() != 0) chain_job(prev);
        for (i = 0; i < c; i++) {
            gain_now += dg;
            lr[2 * i] = (int32_t)(vb_l[prev][i] * gain_now);
            lr[2 * i + 1] = (int32_t)(vb_r[prev][i] * gain_now);
        }
        gain_now = gain;
        vb_cur = prev;
        lr += 2 * c; n -= c;
    }
}

void app_panic(void)                         /* silence now */
{
    panic = 1;
}

/* ---------------------------------------------------------------- presets --- */
static void text_cat(char *d, const char *s);
static void int_text(int32_t v, char *b);
/* PRESET steps through six sounds of ours, then eight of the player's (empty ones hold the first sound). SAVE keeps the
 * sound as it is now: in the player's slot it came from, or else in their first empty one (the first, when all are full). */
#define N_FACT 6
#define N_USER 8
#define N_PRESET (N_FACT + N_USER)
#define USER_MAGIC 0x414E5031u           /* "ANP1" */
typedef struct { uint32_t magic; uint8_t used, n_par, rsv[2]; preset_t p[N_USER]; } user_t;
static user_t user;
static uint8_t snd_dirty;                /* the sound was changed since it was loaded or saved */
static const char *const FACT_NAME[N_FACT] = {"ANTHEM", "GATED", "SWELL", "PLUCK", "ACID", "DARK"};
static const uint8_t FACT[N_FACT][10][2] = {   /* each: what differs from the first sound (control, value), ended by 255 */
    {{255, 0}},
    {{P_GATE_DEPTH, 127}, {P_GATE_PAT, 8}, {P_SPACE, 64}, {P_DELAY, 52}, {255, 0}},
    {{P_ATTACK, 78}, {P_RELEASE, 86}, {P_CUTOFF, 84}, {P_SPACE, 86}, {P_DETUNE, 60}, {P_VIB, 22}, {255, 0}},
    {{P_DECAY, 50}, {P_SUSTAIN, 0}, {P_RELEASE, 40}, {P_CUTOFF, 70}, {P_ENV, 84}, {P_FDECAY, 46}, {P_DELAY, 60}, {P_DELAY_FB, 62}, {P_DRIVE, 56}, {255, 0}},
    {{P_LAYERS, 40}, {P_DETUNE, 14}, {P_CUTOFF, 46}, {P_RESO, 92}, {P_ENV, 96}, {P_FDECAY, 44}, {P_GLIDE, 38}, {P_DRIVE, 80}, {255, 0}},
    {{P_CUTOFF, 58}, {P_DETUNE, 36}, {P_SUB_LVL, 110}, {P_AIR_LVL, 0}, {P_DRIVE, 60}, {P_SPACE, 30}, {P_PRESS_CUT, 90}, {255, 0}},
};
static void preset_name(int i, char *t)
{
    if (i < N_FACT) { t[0] = 0; text_cat(t, FACT_NAME[i]); }
    else { char n[8]; t[0] = 0; text_cat(t, "USER "); int_text(i - N_FACT + 1, n); text_cat(t, n); }
}
static void preset_load(int i)
{
    preset_t p;
    int k;
    preset_default(&p);
    if (i < N_FACT) { for (k = 0; FACT[i][k][0] != 255u; k++) p.v[FACT[i][k][0]] = FACT[i][k][1]; }
    else if (user.used >> (i - N_FACT) & 1u) p = user.p[i - N_FACT];
    live = p;
    snd_dirty = 0;
}
static void user_load(void)
{
    sh_get(SH_USER, &user, sizeof user);
    if (user.magic != USER_MAGIC || user.n_par != P_N) {
        memset(&user, 0, sizeof user);
        user.magic = USER_MAGIC; user.n_par = P_N;
    }
}

/* the six buttons that choose what the six knobs turn (K1 K2 K3 / K4 SELECT ALGO, as the screen lays them out) */
#define N_PAGE 6
static const char *const PAGE_NAME[N_PAGE] = {"MAIN", "ENVELOPE", "MOTION", "EFFECTS", "GATE", "LAYERS"};
static const uint8_t PAGE_BTN[N_PAGE] = {B_HOME, B_ENV, B_LFO, B_FX, B_ARP, B_EDIT};
static const uint8_t PAGE[N_PAGE][6] = {
    {P_DETUNE, P_CUTOFF, P_DRIVE, P_SPACE, P_LAYERS, P_DELAY},
    {P_ATTACK, P_DECAY, P_SUSTAIN, P_RELEASE, P_ENV, P_FDECAY},
    {P_VIB, P_VIB_RATE, P_PRESS_CUT, P_PRESS_VIB, P_GLIDE, P_VEL},
    {P_DELAY_FB, P_DELAY_DIV, P_REVERB_SIZE, P_WIDTH, P_RESO, P_HPF},
    {P_GATE_DEPTH, P_GATE_PAT, P_GATE_RATE, P_TEMPO, P_GLIDE_ALWAYS, P_BEND},
    {P_MIX, P_OCT_LVL, P_OCT_DETUNE, P_SUB_LVL, P_AIR_LVL, P_WHEEL_TO},
};
static uint8_t page;

/* --------------------------------------------------------------- settings --- */
static void settings_defaults(void)
{
    set.magic = SET_MAGIC;
    set.octave = 0;
    set.wave = 0;
    set.ble_off = 0;
    set.preset = 0;
}

static void settings_load(void)          /* the saved settings, or the defaults when there are none or they are wrong */
{
    sh_get(SH_ANTHEM, &set, sizeof set);
    if (set.magic != SET_MAGIC
        || set.octave < -2 || set.octave > 2 || set.wave > 1u || set.ble_off > 1u || set.preset >= N_PRESET)
        settings_defaults();
}

static uint8_t two_cores;
void app_init(void)
{
    int k;
    settings_load();
    voice_init(&voice, 44117.6f, 21, 13);
    chain_init(&chain, 44117.6f, 0, chain_mem);
    user_load();
    preset_load(set.preset);
    for (k = 0; k < P_N; k++) cc_param[PINFO[k].cc & 127u] = (uint8_t)(k + 1);
    two_cores = plat_cpu2_set(1) == 0;
}

/* --------------------------------------------------------------------- UI --- */
static struct {
    char msg[2][24];                     /* a short message over the header */
    uint32_t msg_until;
    uint32_t keys, btn;                  /* held at the last input */
    uint8_t vel[NKEYS], prs[NKEYS];      /* each key's last velocity, and its pressure while held */
    int32_t last_key;                    /* the key pressed last: its numbers in the header */
    uint8_t looking;                     /* Bluetooth MIDI devices: REC pressed, the scan's list up (lib/btdev) */
    uint32_t rec_t;                      /* REC went down (0: not held, or its hold already acted) */
    int32_t turns[NE];                   /* detents since boot, per encoder */
    uint32_t turned_at[NE];              /* when each was last turned: it shows lit for a moment */
    uint8_t redraw;
} ui;

static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

static void int_text(int32_t v, char *b)     /* signed, no padding */
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.redraw = 1;
    if (ann_on()) {                          /* and to a screen reader (announce.c, fm1-reader) */
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

static void octave_text(char *t)
{
    t[0] = set.octave < 0 ? '-' : '+';
    t[1] = (char)('0' + (set.octave < 0 ? -set.octave : set.octave));
    t[2] = 0;
}

/* a screen reader that has just started listening (or asks) hears the whole screen */
static void speak(void)
{
    char t[96], o[4];
    if (ann_on() && ann_where()) {
        octave_text(o);
        t[0] = 0;
        text_cat(t, APP_NAME ". OCTAVE ");
        text_cat(t, o);
        text_cat(t, ". PRESET ");            /* the sound, and what the knobs turn */
        { char nm[16]; preset_name(set.preset, nm); text_cat(t, nm); }
        text_cat(t, ". PAGE ");
        text_cat(t, PAGE_NAME[page]);
        if (midi_count) {                    /* the last MIDI message in, as the screen shows it */
            static const char *const PORT[NPORTS] = {"USB", "BLE", "TRS"};
            static const char HEX[] = "0123456789ABCDEF";
            uint32_t m = midi_last, b;
            char h[10];
            for (b = 0; b < 3u; b++) {
                uint32_t v = (m >> (8u + 8u * b)) & 0xFFu;
                h[3 * b] = HEX[v >> 4];
                h[3 * b + 1] = HEX[v & 15u];
                h[3 * b + 2] = b < 2u ? ' ' : 0;
            }
            text_cat(t, ". MIDI IN ");
            text_cat(t, midi_last_port < NPORTS ? PORT[midi_last_port] : "");
            text_cat(t, " ");
            text_cat(t, h);
        }
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

static void note_name(int32_t note, char *b)
{
    static const char *const N[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char o[12];
    b[0] = 0;
    text_cat(b, N[note % 12]);
    int_text(note / 12 - 1, o);
    text_cat(b, o);
}

static void octave_step(int32_t d)
{
    int32_t o = clamp(set.octave + d, -2, 2);
    char t[4];
    if (o == set.octave)
        return;
    note_now = -1;                         /* a key held across the change would not find its note off */
    set.octave = (int8_t)o;
    set_dirty = 1;
    octave_text(t);
    app_say("OCTAVE", t);
}

int template_ble_off(void) { return set.ble_off; }

/* REC held a second: Bluetooth off or on (kept with the settings, so it stays so at the next power-on) */
static void ble_toggle(void)
{
    set.ble_off = (uint8_t)!set.ble_off;
    set_dirty = 1;
    plat_ble_enable(!set.ble_off);
    app_say("BLUETOOTH", set.ble_off ? "OFF" : "ON");
}

/* REC: a Bluetooth MIDI device (FM1B_BLE_CENTRAL, lib/btdev): look for devices, then connect to the one ALGORITHM
 * picks, then let it go */
static void ble_device_say(void)
{
    char name[21];
    if (btdev_found(btdev_pick(), name, 0))
        app_say("DEVICE", name);
    else
        app_say("BLE", "SCANNING");
}
static void ble_device_button(void)
{
    int ev;
    if (!btdev_busy() && !ui.looking) {
        ui.looking = 1;
        app_say("BLE", "SCANNING");
        return;
    }
    ev = btdev_save();
    ui.looking = 0;
    app_say(ev == BTDEV_CONNECTING ? btdev_word(ev) : "BLE", ev == BTDEV_CONNECTING ? btdev_name() : btdev_word(ev));
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;
    touch_poll();                            /* the sensed keys' presses, velocities and pressure */
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {            /* key 0 is F3 (MIDI 53) */
        uint32_t bit = 1u << k, v;
        int32_t note = 53 + (int32_t)k + 12 * set.octave;
        if ((keys & bit) && !(ui.keys & bit)) {
            v = touch_vel(k);
            ui.vel[k] = (uint8_t)v;
            ui.prs[k] = 0;
            ui.last_key = (int32_t)k;
            note_on(note, v);
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | v << 24, TO_USB | TO_BLE);   /* BLE: if built with it */
        } else if (!(keys & bit) && (ui.keys & bit)) {
            ui.prs[k] = 0;
            key_press = 0;
            note_off(note);
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)note << 16, TO_USB | TO_BLE);
        } else if ((keys & bit) && touch_pressure(k) != ui.prs[k]) {   /* pressure: poly aftertouch */
            ui.prs[k] = touch_pressure(k);
            if (note == note_now) key_press = (int16_t)ui.prs[k];   /* the sounding key's pressure plays the voice */
            ui.redraw = 1;
            plat_midi_send(0x0Au | 0xA0u << 8 | (uint32_t)note << 16 | (uint32_t)ui.prs[k] << 24, TO_USB | TO_BLE);
        }
    }
    for (k = 0; k < NB; k++) {               /* a button pressed: its name, and what it does here */
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        if (k == B_OCTDN)
            octave_step(-1);
        else if (k == B_OCTUP)
            octave_step(1);
        else if (k == B_REC && FM1B_BLE)
            ui.rec_t = plat_ms();                /* a press: on release (a hold switches Bluetooth) */
        else if (k == B_SAVE) {
            int slot = -1, ok = 1;
            char nm[16] = "";
            if (snd_dirty) {                 /* the sound: into the player's slot it came from, or their first empty one */
                int u;
                if (set.preset >= N_FACT) slot = set.preset - N_FACT;
                for (u = 0; slot < 0 && u < N_USER; u++) if (!(user.used >> u & 1u)) slot = u;
                if (slot < 0) slot = 0;
                user.p[slot] = live; user.used |= (uint8_t)(1u << slot);
                sh_set(SH_USER, &user, sizeof user);
                set.preset = (uint8_t)(N_FACT + slot); preset_name(set.preset, nm);
            }
            sh_set(SH_ANTHEM, &set, sizeof set);
            if (ok && sh_commit() == 0) {     /* one write: the block whole, the other firmwares' sections as they were */
                set_dirty = 0; snd_dirty = 0;
                app_say("SAVED", nm);
            } else {
                app_say("SAVE", "FAILED");
            }
        } else {
            int pg;
            for (pg = 0; pg < N_PAGE; pg++) if (PAGE_BTN[pg] == k) break;
            if (pg < N_PAGE) { page = (uint8_t)pg; ui.redraw = 1; app_say("PAGE", PAGE_NAME[pg]); }
            else app_say("BUTTON", BTN_NAME[k]);
        }
    }
    if (FM1B_BLE && ui.rec_t) {             /* REC: held a second, Bluetooth on / off; a press, a device */
        if (btn >> B_REC & 1u) {
            if (plat_ms() - ui.rec_t >= 1000u) {
                ui.rec_t = 0;
                ble_toggle();
            }
        } else {
            ui.rec_t = 0;
            if (FM1B_BLE_CENTRAL && !set.ble_off)
                ble_device_button();
            else
                app_say("BUTTON", "REC");
        }
    }
    for (k = 0; k < NE; k++) {               /* an encoder turned: its count; PRESET also changes the wave */
        char t[12];
        if ((e = plat_enc((int)k)) == 0)
            continue;
        ui.turns[k] += e;
        ui.turned_at[k] = plat_ms();
        ui.redraw = 1;
        if (k == EN_ALGO && FM1B_BLE_CENTRAL && ui.looking) {
            btdev_choose(btdev_pick() + e);
            ble_device_say();
        } else if (k == EN_PRESET) {         /* the sounds, ours then the player's */
            int to = clamp((int32_t)set.preset + e, 0, N_PRESET - 1);
            char nm[16];
            if (to != set.preset || snd_dirty) { set.preset = (uint8_t)to; preset_load(to); }   /* (browsing lights nothing: SAVE remembers the one chosen) */
            preset_name(to, nm);
            app_say("PRESET", nm);
        } else {                             /* the six sound knobs turn the page's six controls */
            static const int8_t SLOT[NE] = {[EN_K1] = 1, [EN_K2] = 2, [EN_K3] = 3, [EN_K4] = 4, [EN_SELECT] = 5, [EN_ALGO] = 6};
            if (SLOT[k]) {
                int par = PAGE[page][SLOT[k] - 1];
                int step = par == P_GATE_PAT ? 8 : par == P_GLIDE_ALWAYS ? 127 : par == P_BEND ? 1 : 2, v = (int)live.v[par] + step * e;
                live.v[par] = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v);
                snd_dirty = 1;
                int_text(live.v[par], t);
                app_say(PINFO[par].name, t);
            } else {
                int_text(ui.turns[k], t);
                app_say(ENC_NAME[k], t);
            }
        }
    }
    if (keys != ui.keys || btn != ui.btn)
        ui.redraw = 1;
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);                            /* the unlit buttons glow, readable in the dark */
    plat_leds(btn | (set_dirty || snd_dirty ? 1u << B_SAVE : 0u) | 1u << PAGE_BTN[page], keys);   /* SAVE lit: something to save; the page's button lit */
}

void app_input_only(void) { input(); }

static void cell(int32_t x, int32_t y, int32_t w, const char *s, int on)   /* a labelled box, lit when on */
{
    cv_rect(x, y, w, 18, on ? C_HI : C_LINE);
    cv_text(x + (w - text_w(&FONT_XS, s)) / 2, y + 2, &FONT_XS, s, on ? C_BLACK : C_GRAY);
}

static void key_cell(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t k, uint16_t off)
{
    int32_t v, p;
    cv_rect(x, y, w, h, off);
    if (!(ui.keys >> k & 1u))
        return;
    v = (ui.vel[k] * h + 126) / 127;
    p = (ui.prs[k] * h + 126) / 127;
    cv_rect(x, y + h - v, w, v, C_HI);
    if (p)
        cv_rect(x + 2, y + h - p, w - 4, p, C_WHITE);
}

static struct {
    int rows, slide, sharp, tall, lit, gateon;   /* what the last picture showed */
    int shown;                           /* the control last moved, -1 none yet */
    uint32_t moved_at, drawn_at, rng;
    preset_t seen;
} scr = {.shown = -1};

static void draw(void)
{
    char t[24];
    int32_t note = note_now;
    uint32_t i, now = plat_ms(), pct = plat_master() * 100u / 4096u;
    (void)WAVE_NAME;
    /* the header: the name and the note, or a message for a moment */
    cv_begin(240, 32, C_BLACK);
    if (now < ui.msg_until) {
        int32_t x = cv_text(10, 6, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 6, &FONT_B, ui.msg[1], C_HI);
    } else {
        int32_t x = cv_text(10, 6, &FONT_B, APP_NAME, C_WHITE);
        if (FM1B_BLE)                        /* Bluetooth: grey while it waits, lit while a computer is connected */
            x = cv_text(x + 8, 10, &FONT_XS, "BLE", plat_ble_connected() ? C_HI : C_DIM);
        if (FM1B_BLE_CENTRAL)                /* a Bluetooth MIDI device: lit while connected */
            cv_text(x + 6, 10, &FONT_XS, "DEV", plat_ble_device() == BLE_DEV_READY ? C_HI : C_DIM);
        if (note >= 0) {                     /* the note, and the last key's velocity and pressure */
            int32_t x;
            note_name(note, t);
            x = 230 - text_w(&FONT_B, t);
            cv_text(x, 6, &FONT_B, t, C_HI);
            if (ui.keys >> ui.last_key & 1u) {
                char n[24] = "V ";
                int_text(ui.vel[ui.last_key], t);
                text_cat(n, t);
                text_cat(n, "  P ");
                int_text(ui.prs[ui.last_key], t);
                text_cat(n, t);
                cv_text(x - 12 - text_w(&FONT_XS, n), 10, &FONT_XS, n, C_GRAY);
            }
        }
    }
    cv_blit(0, 0);
    /* the control last moved (a knob or a CC): its name, its value, a bar */
    cv_begin(240, 26, C_BLACK);
    if (scr.shown < 0 || now - scr.moved_at > 2500u) {   /* at rest: the page, and the sound's name */
        char nm[16];
        preset_name(set.preset, nm);
        cv_text(10, 2, &FONT_XS, PAGE_NAME[page], C_GRAY);
        cv_text(230 - text_w(&FONT_XS, nm), 2, &FONT_XS, nm, snd_dirty ? C_GRAY : C_HI);
    } else {
        int_text(live.v[scr.shown], t);
        cv_text(10, 2, &FONT_XS, PINFO[scr.shown].name, C_WHITE);
        cv_text(230 - text_w(&FONT_XS, t), 2, &FONT_XS, t, C_HI);
        cv_rect(10, 18, 220, 4, C_LINE);
        cv_rect(10, 18, (int32_t)live.v[scr.shown] * 220 / 127, 4, C_HI);
    }
    cv_blit(0, 174);
    /* the six knobs' controls, always there */
    cv_begin(240, 38, C_BLACK);
    for (i = 0; i < 6u; i++) {               /* (two rows of three, in the knobs' own order) */
        const uint8_t *PAR = PAGE[page];
        int32_t x = 10 + (int32_t)(i % 3u) * 76, y = (int32_t)(i / 3u) * 19;
        int on = scr.shown == PAR[i];
        cv_text(x, y, &FONT_XS, PINFO[PAR[i]].name, on ? C_WHITE : C_GRAY);
        cv_rect(x, y + 13, 68, 3, C_LINE);
        cv_rect(x, y + 13, (int32_t)live.v[PAR[i]] * 68 / 127, 3, on ? C_HI : C_AMB);
        (void)pct;
    }
    cv_blit(0, 202);
}

/* The sound, drawn (about 15 times a second while it moves): every saw as a wave, in rows from the back to the front.
 * DETUNE makes the rows slide against the middle one at the rate they really beat at; WIDTH spreads the rows apart
 * (none: one line, mono); the filter rounds the teeth and its resonance rings after each one, as it does in the sound
 * (the corner is drawn against the note's pitch); DRIVE squares them; a bend or vibrato moves them all. The octave layer
 * is the rows at the back at twice the pitch, the sub the sine in front. Shut by the gate, every row lies flat. */
#define RIDGE_PTS 120                    /* a point every 2 pixels; the note's wave is 60 points long: two of them across */
typedef struct { float ph, hz, pos, amp, per; uint16_t col; uint8_t sine; } ridge_t;
static float ridge_ph[16];               /* each row's slide so far, cycles */
static int ridge_edge;                   /* the middle row had a tooth's edge in the last picture (not rounded away) */

static void ridge_draw(const ridge_t *r, float fc, float q, float drive, int32_t cy, int32_t hide)
{
    float g, k = 1.0f / q, a1, a2, a3, b1, b2, b3, s1 = 0, s2 = 0, t1 = 0, t2 = 0, ph = r->ph - r->per > 0 ? r->ph : r->ph, dn = 1.0f / (drive > 0.0f ? fm_tanhf(1.0f + drive * 3.0f) : 1.0f);
    int32_t n, py = 0, edge = 0;
    fc = fc * 60.0f / r->per; fc = fc < 0.002f ? 0.002f : fc > 0.45f ? 0.45f : fc;
    g = fm_tanf(3.14159265f * fc);
    a1 = 1.0f / (1.0f + g * (g + 1.41421f)); a2 = g * a1; a3 = g * a2;
    b1 = 1.0f / (1.0f + g * (g + k)); b2 = g * b1; b3 = g * b2;
    ph -= (float)(int32_t)ph; if (ph < 0.0f) ph += 1.0f;
    for (n = -120; n < RIDGE_PTS; n++) {     /* (two waves before the left edge: the filter has settled by then) */
        float x, v1, v2, v3;
        int32_t y;
        if (r->sine) v2 = fm_sin_turns(ph);
        else {
            x = 2.0f * ph - 1.0f;
            if (drive > 0.0f) x = fm_tanhf(x * (1.0f + drive * 3.0f)) * dn;
            v3 = x - s2; v1 = a1 * s1 + a2 * v3; v2 = s2 + a2 * s1 + a3 * v3; s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
            v3 = v2 - t2; v1 = b1 * t1 + b2 * v3; v2 = t2 + b2 * t1 + b3 * v3; t1 = 2.0f * v1 - t1; t2 = 2.0f * v2 - t2;
        }
        ph += 1.0f / r->per; if (ph >= 1.0f) ph -= 1.0f;
        if (n < 0) continue;
        y = cy - (int32_t)(v2 * r->amp + (v2 < 0.0f ? -0.5f : 0.5f));
        if (hide > 0) cv_rect(n * 2, y + 1, 2, hide, C_BLACK);   /* (it hides the rows behind it) */
        if (n) { cv_line(n * 2 - 2, py, n * 2, y, r->col); if (y - py > edge) edge = y - py; if (py - y > edge) edge = py - y; }
        py = y;
    }
    if (r->per == 60.0f && !r->sine && r->pos > 0.1f && r->pos < 0.2f) ridge_edge = edge * 10 > (int32_t)(r->amp * 8.0f);
}

/* The boot screen (before anything is up): the name, over nine rows of one saw wave, each a little later than the
 * one behind it; rounded at the back as through a closed filter, sharp and white at the front. */
static int splash_rows, intro_on;
static uint32_t intro_t0, intro_midi;
static void splash_rows_draw(float p)        /* p: 0 the rows together, round and grey; 1 fanned out, sharp, lit */
{
    static const uint16_t COL[4] = {RGB(74, 74, 82), RGB(232, 136, 30), RGB(255, 184, 70), 0xFFFFu};
    int i;
    cv_begin(240, 144, C_BLACK);
    for (i = 0; i < 9; i++) {
        int c = (int)(p * 1.3f * (float)(i < 3 ? 0 : i < 6 ? 1 : i < 8 ? 2 : 3) + 0.5f);
        ridge_t r = {.ph = 8.0f + 0.085f * (float)i * p, .per = 60.0f, .amp = 4.0f + 1.25f * (float)i,
                     .col = COL[c > 3 ? 3 : c], .pos = 0.15f};
        ridge_draw(&r, 0.012f * fm_exp2f(0.62f * (float)i * p), 0.9f + 0.25f * (float)i * p, 0.0f, 16 + i * 14, 16);
    }
    cv_blit(0, 94);
}

static int splash_named;
static void splash_name(void)
{
    splash_named++;
    cv_begin(240, 48, C_BLACK);              /* the name, three times the header's size (drawn small, then enlarged in place) */
    cv_text((80 - text_w(&FONT_B, APP_NAME)) / 2, 0, &FONT_B, APP_NAME, C_WHITE);
    {
        int32_t x, y;
        for (y = 47; y >= 0; y--)
            for (x = 239; x >= 0; x--)
                cv_px[y * 240 + x] = cv_px[(y / 3) * 240 + x / 3];
    }
    cv_blit(0, 30);
}

void app_splash(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    splash_name();
    splash_rows_draw(0.0f);
    splash_rows = 9;
    intro_on = 1;
    intro_t0 = 0;
    intro_midi = midi_count;
}

/* The boot screen moves (app_frame): over 1.4 s the rows fan out and sharpen, then it stands for a moment. A key, a
 * knob, a button or anything over MIDI ends it at once. 1: it drew this frame */
static int intro_frame(uint32_t now)
{
    static uint32_t last;
    int k, touched = note_now >= 0 || ui.keys || ui.btn || midi_count != intro_midi;
    if (!intro_on) return 0;
    if (!intro_t0) { intro_t0 = now ? now : 1u; splash_name(); }   /* (the name again: the screen may have been cleared since) */
    for (k = 0; k < P_N; k++) if (live.v[k] != scr.seen.v[k]) touched = 1;
    for (k = 0; k < (int)NE; k++) if (ui.turned_at[k] >= intro_t0) touched = 1;
    if (touched || now - intro_t0 >= 2000u) {
        intro_on = 0;
        lcd_fill(0, 0, 240, 240, C_BLACK);
        ui.redraw = 1;
        return 0;
    }
    if (now - last >= 60u) {
        float p = (float)(now - intro_t0) * (1.0f / 1400.0f);
        last = now;
        p = p > 1.0f ? 1.0f : p;
        splash_rows_draw(p * p * (3.0f - 2.0f * p));
    }
    return 1;
}

static void draw_live(void)
{
    static uint8_t ord_m[7], ord_o[3], sorted;
    static uint32_t last;
    float lvl = voice_level(&voice), layers = pv(&live, P_LAYERS), wid = pv(&live, P_WIDTH), drive = pv(&live, P_DRIVE);
    float gdepth = pv(&live, P_GATE_DEPTH), lv_oct = layers * pv(&live, P_OCT_LVL), lv_sub = layers * pv(&live, P_SUB_LVL);
    float hz = voice_hz(&voice), q = 0.7f + pv(&live, P_RESO) * 6.0f, fc, st = 0.0f, dt, amp, fast = 0.0f;
    int note = voice_note(&voice), open = chain.gate > 0.5f, lit = lvl > 0.004f, i, nrow = 0;
    uint32_t gpat = LAW_GATE[live.v[P_GATE_PAT] >> 3], step = chain.gstep & 15u, now = plat_ms();
    ridge_t row[16];
    if (!sorted) {                           /* seven of the main saws and three of the octave's, lowest to highest */
        const bank_t *bk[2] = {&voice.main, &voice.oct};
        uint8_t idx[BANK_MAX], *out[2] = {ord_m, ord_o};
        int b, a, c, want[2] = {7, 3};
        for (b = 0; b < 2; b++) {
            for (a = 0; a < (int)bk[b]->n; a++) idx[a] = (uint8_t)a;
            for (a = 1; a < (int)bk[b]->n; a++)
                for (c = a; c > 0 && bk[b]->u[idx[c]] < bk[b]->u[idx[c - 1]]; c--) { uint8_t t = idx[c]; idx[c] = idx[c - 1]; idx[c - 1] = t; }
            for (a = 0; a < want[b]; a++) out[b][a] = idx[a * ((int)bk[b]->n - 1) / (want[b] - 1)];
        }
        sorted = 1;
    }
    dt = last ? (float)(now - last) * 0.001f : 0.0f; if (dt > 0.2f) dt = 0.2f;
    last = now;
    if (hz < 20.0f) hz = 20.0f;
    if (lit && note >= 0)                    /* the pitch against the key held: a bend, a glide, vibrato */
        st = 12.0f * fm_log2f(hz / (440.0f * fm_exp2f((float)(note - 69) * (1.0f / 12.0f))));
    fc = 30.0f * fm_exp2f(voice_cut_oct(&voice, &live)) / hz * (1.0f / 60.0f);   /* cycles a point, for the note's own wave */
    amp = lit ? (0.3f + 0.7f * lvl) * (0.06f + 0.94f * chain.gate) : 0.3f;
    for (i = 0; i < 11; i++) {
        int oct = i < 3, sub = i == 10;
        const bank_t *b = oct ? &voice.oct : &voice.main;
        uint32_t k = sub ? 0u : oct ? ord_o[i] : ord_m[i - 3];
        float rate = sub ? 0.0f : b->hz[k] - (oct ? 2.0f : 1.0f) * hz, u = b->u[k] < 0.0f ? -b->u[k] : b->u[k];
        ridge_t *r = &row[nrow];
        if ((oct && lv_oct <= 0.02f) || (sub && lv_sub <= 0.02f)) continue;
        if (rate > fast) fast = rate;
        if (-rate > fast) fast = -rate;
        rate = 3.0f * fm_tanhf(rate * (1.0f / 3.0f));   /* (faster than the picture can show: held to 3 a second) */
        ridge_ph[i] += rate * dt; ridge_ph[i] -= (float)(int32_t)ridge_ph[i];
        r->ph = ridge_ph[i] + st * 0.08f + 8.0f;
        r->per = sub ? 120.0f : oct ? 30.0f : 60.0f;
        r->sine = (uint8_t)sub;
        r->pos = sub ? 1.0f : oct ? -1.0f + 0.18f * (float)i : -0.45f + 0.2f * (float)(i - 3);
        r->amp = amp * (sub ? 7.0f * lv_sub : oct ? 7.0f * lv_oct : i == 6 ? 14.0f : 12.0f);
        r->col = !lit || !open ? C_DIM : sub ? C_GRAY : oct ? C_AMB : i == 6 ? C_WHITE : u < 0.55f ? C_HI : C_AMB;
        nrow++;
    }
    cv_begin(240, 126, C_BLACK);
    ridge_edge = 0;
    for (i = 0; i < nrow; i++)
        ridge_draw(&row[i], fc, q, drive, 64 + (int32_t)(row[i].pos * wid * 50.0f), (int32_t)(wid * 10.0f) + (wid > 0.2f ? 6 : 0));
    if (lit && open) {                       /* the air: specks through it */
        int n = (int)(layers * pv(&live, P_AIR_LVL) * lvl * 40.0f);
        for (i = 0; i < n; i++) {
            scr.rng = scr.rng * 1664525u + 1013904223u;
            cv_pset((int32_t)(scr.rng >> 8) % 240, (int32_t)(scr.rng >> 20) % 126, C_GRAY);
        }
    }
    scr.rows = nrow;
    scr.slide = fast >= 3.0f;
    scr.sharp = ridge_edge;
    scr.tall = (int32_t)(wid * 50.0f) > 10;
    scr.lit = lit;
    cv_blit(0, 30);
    cv_begin(240, 12, C_BLACK);              /* the gate: its sixteen steps; the one now playing is white while it is open */
    scr.gateon = gdepth > 0.0f;
    for (i = 0; i < 16; i++) {
        int on = gpat >> i & 1u, now = scr.gateon && lit && (uint32_t)i == step;
        cv_rect(8 + i * 14, 2, 12, 8, now ? (open ? C_WHITE : C_GRAY) : !scr.gateon ? C_LINE : on ? C_AMB : C_LINE);
    }
    cv_blit(0, 160);
}

void app_ui_init(void)
{
    touch_on(1);                             /* velocity and pressure: the keys' readings on */
    lcd_fill(0, 0, 240, 240, C_BLACK);
    scr.seen = live;
    ui.redraw = 1;
}

void app_frame(void)
{
    static uint32_t last_pct, lit_until, last_ble, last_midi;
    uint32_t i, now = plat_ms(), pct = plat_master() * 100u / 4096u;
    input();
    speak();
    if (intro_frame(now))
        return;
    {                                        /* a control moved, by a knob or a CC: it is the one named */
        int k, moved = 0;
        for (k = 0; k < P_N; k++)
            if (live.v[k] != scr.seen.v[k]) { scr.shown = k; scr.seen.v[k] = live.v[k]; moved = 1; }
        if (moved) { scr.moved_at = now; ui.redraw = 1; }
        if (now - scr.drawn_at >= 66u && (scr.lit || voice_level(&voice) > 0.004f || now - scr.moved_at < 300u || !scr.drawn_at)) {
            scr.drawn_at = now ? now : 1u;
            draw_live();
        }
    }
    if (stats_req) {                         /* the load, for a script: F0 7D 41 4E, CPU %, overruns, cores, the note, F7 */
        uint8_t f[9] = {0xF0, 0x7D, 0x41, 0x4E, 0, 0, 0, 0, 0xF7};
        stats_req = 0;
        f[4] = (uint8_t)(plat_cpu_pct() > 127u ? 127u : plat_cpu_pct());
        f[5] = (uint8_t)(plat_xruns() & 0x7Fu);
        f[6] = (uint8_t)(1 + (plat_cpu2_on() != 0));
        f[7] = (uint8_t)(note_now & 0x7F);
        plat_sysex_send(f, sizeof f);
    }
    for (i = 0; i < NE; i++)                 /* an encoder's light goes out */
        if (ui.turned_at[i] && now - ui.turned_at[i] < 400u && now > lit_until)
            lit_until = ui.turned_at[i] + 300u;
    if (lit_until && now >= lit_until) {
        lit_until = 0;
        ui.redraw = 1;
    }
    if (FM1B_BLE_CENTRAL) {                  /* looking: a device found is named at once (REC connects to it) */
        static int found;
        int n = ui.looking ? btdev_count() : 0, ev;
        btdev_page(ui.looking && !set.ble_off);
        if (n > found && btdev_pick() < n)
            ble_device_say();
        found = n;
        while ((ev = btdev_event()) != BTDEV_NONE)   /* a device connected, given up or lost */
            if (ev == BTDEV_CONNECTED || ev == BTDEV_NO_ANSWER || ev == BTDEV_LOST)
                app_say("DEVICE", btdev_word(ev));
    }
    if (midi_count != last_midi) {
        last_midi = midi_count;
        ui.redraw = 1;
    }
    if (pct != last_pct || (uint32_t)(plat_ble_connected() | plat_ble_device() << 1) != last_ble ||
        (ui.msg_until && now >= ui.msg_until)) {
        last_pct = pct;
        last_ble = (uint32_t)(plat_ble_connected() | plat_ble_device() << 1);
        if (now >= ui.msg_until)
            ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (ui.redraw) {
        ui.redraw = 0;
        draw();
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "octave"))
        *got = set.octave;
    else if (!strcmp(what, "wave"))
        *got = set.wave;
    else if (!strcmp(what, "page")) *got = page;
    else if (!strcmp(what, "preset")) *got = set.preset;
    else if (!strcmp(what, "note"))
        *got = note_now;
    else if (!strcmp(what, "press"))         /* the pressure and the wheel the voice has */
        *got = (int)(voice.press * 127.0f + 0.5f);
    else if (!strcmp(what, "wheel"))
        *got = (int)(voice.wheel * 127.0f + 0.5f);
    else if (!strcmp(what, "splashrows")) *got = splash_rows;
    else if (!strcmp(what, "intro")) *got = intro_on;
    else if (!strcmp(what, "introname")) *got = splash_named >= 2;   /* the name was drawn again once the screen was ours */
    else if (!strcmp(what, "cloudlit")) *got = scr.lit;      /* the last picture of the sound */
    else if (!strcmp(what, "gateon")) *got = scr.gateon;
    else if (!strcmp(what, "slide")) *got = scr.slide;
    else if (!strcmp(what, "tall")) *got = scr.tall;
    else if (!strcmp(what, "rows")) *got = scr.rows;
    else if (!strcmp(what, "sharp")) *got = scr.sharp;
    else if (!strcmp(what, "shown")) *got = scr.shown < 0 ? -1 : PINFO[scr.shown].cc;
    else if (!strcmp(what, "gatestep"))      /* the gate's step of sixteen */
        *got = (int)(chain.gstep & 15u);
    else if (!strcmp(what, "clocked"))       /* a MIDI clock is setting the tempo */
        *got = chain.fpb > 0.0f;
    else if (!strncmp(what, "param", 5)) {   /* a control's value */
        int k = 0;
        const char *c;
        for (c = what + 5; *c >= '0' && *c <= '9'; c++) k = k * 10 + (*c - '0');
        if (k >= P_N) return 0;
        *got = live.v[k];
    }
    else if (!strcmp(what, "cores"))
        *got = 1 + (plat_cpu2_on() != 0);
    else if (!strcmp(what, "dirty"))
        *got = set_dirty || snd_dirty;
    else if (!strcmp(what, "vel"))           /* the last key's velocity and pressure */
        *got = ui.vel[ui.last_key];
    else if (!strcmp(what, "prs"))
        *got = ui.prs[ui.last_key];
    else if (!strncmp(what, "turns", 5))    /* turnsN: encoder N's count (plat.h EN_*) */
        *got = ui.turns[atoi(what + 5) % NE];
    else
        return 0;
    return 1;
}
#endif
