/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Seth Graves; built on fm1-base by Charles Vestal */
/* MELLO: the app. You play the engine (dsp/tape.c) from the keys or MIDI; the knobs are the tape.
 *
 *   KEYS        play (F3 .. G5, moved by OCT- / OCT+); MIDI notes in from USB and the TRS jack too
 *   PRESET      the patch: M-FLUTE, M-STRINGS, M-CHOIR (Mellotron-style), PAD, BELL, VIBES, SYN-FLUTE (a model)
 *   ALGORITHM   the tape: CASSETTE, MICROCASSETTE, VHS, REEL TO REEL
 *   PLAY        HOLD: the chord held down when it's pressed stays (or, nothing held, the next one played), and
 *               the keys play on over it; again: it goes
 *   REC         FREEZE: the loop holds what was just played and plays it, wearing. Frozen: held, what's played
 *               goes onto the loop while it's held (sound on sound); a tap lets it go
 *   ARP         the arpeggiator on, and its page (STEPS a loop, ORDER, RANGE, GATE); on its page, off. It plays
 *               the keys held, or HOLD's chord with the keys playing on over it
 *   SELECT      FILTER: the middle open; down a low-pass closing, up a high-pass rising
 *               (on what's played, before the loop: its moves are recorded with each layer)
 *   the pages, each on its button (lit): LFO TAPE (AGE, WOW, FLUTTER, DRIVE), FX ECHO (ECHO, TIME, FEEDBACK,
 *               SPACE), SEL LOOP (LEVEL, LENGTH, BASINSKI, SPEED), ENV SETUP (ATTACK, RELEASE, TAPE END, TUNE),
 *               GLO AMBIENCE (NATURE, TYPE: STREAM RAIN BIRDS ALL, MOTOR: the vibes' motor, OFF or its speed)
 *   OCT- OCT+   the keys an octave down or up (-2 .. +2)
 *   HOME        shows the CPU (now / its peak); held 2 s, the tape's wear back to new
 *   SAVE        (free; every power-on starts fresh from the defaults)
 *   MASTER      volume
 *
 * Wear: the tape wears as it plays, and remembers. Every hour of playing ages it a little more, on top of AGE, up
 * to +40 after ten hours; it is written to the flash every ten minutes of play.
 *
 * Part of the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c and announce.c are in scope. */
#include "fastmath.h"
#include "tape.h"

#define SET_MAGIC 0x54505634u            /* "TPV4": the played instrument */
enum { K_AGE, K_WOW, K_FLUTTER, K_DRIVE, K_ECHO, K_TIME, K_FB, K_SPACE, K_LEVEL, K_LENGTH, K_DECAY, K_ATTACK,
       K_RELEASE, K_TAPEEND, K_TUNE, K_SPEED, K_NATURE, K_NTYPE, K_MOTOR, K_FILTER, K_STEPS, K_ORDER, K_RANGE,
       K_GATE, NK };
/* SPEED, a step a semitone: 0 backwards as played .. 24 backwards two octaves down, then 25 forwards two octaves
 * down .. 49 as played .. 61 an octave up */
#define SPEED_1X 49
#define NPAGES 6
#define PAGE_ARP 5
static const int8_t PAGE_K[NPAGES][4] = {{K_AGE, K_WOW, K_FLUTTER, K_DRIVE},
                                         {K_ECHO, K_TIME, K_FB, K_SPACE},
                                         {K_LEVEL, K_LENGTH, K_DECAY, K_SPEED},
                                         {K_ATTACK, K_RELEASE, K_TAPEEND, K_TUNE},
                                         {K_NATURE, K_NTYPE, K_MOTOR, -1},
                                         {K_STEPS, K_ORDER, K_RANGE, K_GATE}};
static const char *const PAGE_NAME[NPAGES] = {"TAPE", "ECHO", "LOOP", "SETUP", "AMBIENCE", "ARP"};
/* each page's button, the top row: LFO the tape's wobbles, FX the echo, SEL the loop, ENV the envelope, GLO the
 * ambience */
static const uint8_t PAGE_BTN[NPAGES] = {B_LFO, B_FX, B_SEL, B_ENV, B_GLO, B_ARP};
/* the arpeggiator's steps a loop LENGTH; its orders */
static const uint8_t STEPS_N[] = {2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64};
static const char *const ORDER_NAME[TP_NARP] = {"UP", "DOWN", "UP-DOWN", "RANDOM", "PLAYED"};
static const char *const NTYPE_NAME[TP_NNATURE] = {"STREAM", "RAIN", "BIRDS", "ALL"};
static const int8_t K_DEF[NK] = {30, 50, 50, 40, 30, 40, 40, 40, 70, 8, 40, 50, 50, 0, 32, SPEED_1X, 0, TP_ALL, 60, 0, 6, TP_ARP_UP, 1, 50};
static const char *const KNOB_NAME[NK] = {"AGE", "WOW", "FLUTTER", "DRIVE", "ECHO", "TIME", "FEEDBACK", "SPACE",
                                          "LEVEL", "LENGTH", "BASINSKI", "ATTACK", "RELEASE", "TAPE END", "TUNE",
                                          "SPEED", "NATURE", "TYPE", "MOTOR", "FILTER", "STEPS", "ORDER",
                                          "RANGE", "GATE"};
/* each knob's range and step a detent: LENGTH seconds; TIME tens of ms; TAPE END off/on; TUNE A less 400 Hz */
static int32_t k_lo(int k)
{
    return k == K_LENGTH ? 2 : k == K_TIME ? 5 : k == K_TUNE ? 15 : k == K_FILTER ? -50 : k == K_RANGE ? 1 : 0;
}
static int32_t k_hi(int k)
{
    return k == K_LENGTH ? 12 : k == K_TIME ? 110 : k == K_TAPEEND ? 1 : k == K_TUNE ? 46 : k == K_SPEED ? 61
         : k == K_NTYPE ? TP_NNATURE - 1 : k == K_FILTER ? 50 : k == K_STEPS ? (int32_t)sizeof STEPS_N - 1
         : k == K_ORDER ? TP_NARP - 1 : k == K_RANGE ? 3 : 100;
}
static int32_t k_step(int k)
{
    return k == K_FILTER ? 5
         : k == K_LENGTH || k == K_TAPEEND || k == K_TUNE || k == K_SPEED || k == K_NTYPE || k == K_STEPS
                 || k == K_ORDER || k == K_RANGE
             ? 1
             : 2;
}

/* SPEED's step as a speed: backwards negative */
static float speed_of(int v)
{
    if (v <= 24)
        return -fm_exp2f(-(float)v * (1.0f / 12.0f));
    return fm_exp2f((float)(v - SPEED_1X) * (1.0f / 12.0f));
}

typedef struct {
    uint32_t magic;
    uint8_t type, patch, rsv0;
    int8_t oct;                          /* -2 .. +2 */
    int8_t k[NK];
    uint8_t rsv;
} settings_t;
static settings_t set;
static uint8_t set_dirty;

#define WEAR_MAGIC 0x57454152u           /* "WEAR" */
typedef struct {
    uint32_t magic;
    uint32_t seconds;                    /* played, all told */
} wear_t;
static wear_t wear;
static uint32_t wear_saved;

static void settings_defaults(void)
{
    int i;
    set.magic = SET_MAGIC;
    set.type = TP_CASSETTE;
    set.patch = TP_FLUTE;
    set.rsv0 = 0;
    set.oct = 0;
    for (i = 0; i < NK; i++)
        set.k[i] = K_DEF[i];
}

/* the wear's share of the age: +0.4 at ten hours, most of it early, none past */
static float wear_age(void)
{
    float h = (float)wear.seconds * (1.0f / 3600.0f);
    return 0.4f * fm_sqrtf(fm_minf(h * 0.1f, 1.0f));
}

static int wear_pct(void) { return (int)(wear_age() * 100.0f + 0.5f); }

static void wear_save(void)
{
    if (wear.seconds != wear_saved && plat_store_save(OBJ_WEAR, &wear, sizeof wear) == 0)
        wear_saved = wear.seconds;
}

static float kf(int k) { return (float)set.k[k] * 0.01f; }

static void engine_push(void)
{
    tp_cfg.type = set.type;
    tp_cfg.patch = set.patch;
    tp_cfg.age = fm_clampf(kf(K_AGE) + wear_age(), 0.0f, 1.0f);
    tp_cfg.wow = kf(K_WOW);
    tp_cfg.flutter = kf(K_FLUTTER);
    tp_cfg.drive = kf(K_DRIVE);
    tp_cfg.echo = kf(K_ECHO);
    tp_cfg.echo_time = (float)set.k[K_TIME] * 0.01f;
    tp_cfg.echo_fb = kf(K_FB) * 0.95f;
    tp_cfg.space = kf(K_SPACE);
    tp_cfg.loop_level = kf(K_LEVEL);
    tp_cfg.length = (float)set.k[K_LENGTH];
    tp_cfg.decay = kf(K_DECAY);
    tp_cfg.attack = kf(K_ATTACK);
    tp_cfg.release = kf(K_RELEASE);
    tp_cfg.tape_end = (uint8_t)set.k[K_TAPEEND];
    tp_cfg.loop_speed = speed_of(set.k[K_SPEED]);
    tp_cfg.filter = (float)set.k[K_FILTER] * 0.02f;
    tp_cfg.nature = kf(K_NATURE);
    tp_cfg.nature_type = (uint8_t)set.k[K_NTYPE];
    tp_cfg.motor_hz = set.k[K_MOTOR] ? 1.0f + 7.0f * (float)(set.k[K_MOTOR] - 2) * (1.0f / 98.0f) : 0.0f;   /* 1 .. 8 Hz */
    tp_cfg.a4 = 400.0f + (float)set.k[K_TUNE];
    tp_cfg.arp_steps = (float)STEPS_N[set.k[K_STEPS]];
    tp_cfg.arp_order = (uint8_t)set.k[K_ORDER];
    tp_cfg.arp_range = (uint8_t)set.k[K_RANGE];
    tp_cfg.arp_gate = 0.08f + 0.97f * (float)set.k[K_GATE] * 0.01f;   /* a blip .. a little over a step */
}

void app_init(void)
{
    settings_defaults();                 /* every power-on starts fresh; only the tape's wear is remembered */
    if (plat_store_load(OBJ_WEAR, &wear, sizeof wear) != (int)sizeof wear || wear.magic != WEAR_MAGIC) {
        wear.magic = WEAR_MAGIC;
        wear.seconds = 0;
    }
    wear_saved = wear.seconds;
    tp_cfg.freeze = 0;
    engine_push();
    tp_init();
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    tp_render(lr, n, (float)master_q12 * (1.0f / 4096.0f));
}

void app_panic(void) { tp_panic(); }

/* ------------------------------------------------------------------ text --- */
static struct {
    char msg[2][28];
    uint32_t msg_until;
    uint32_t btn, keys;
    uint32_t home_t;
    uint32_t rec_t;                      /* REC went down while frozen (0: not) */
    uint32_t sec_t;
    uint32_t cpu_peak;
    uint8_t page, redraw;
    uint8_t keynote[NKEYS];              /* the note each key sent (the octave may move while it is held) */
    uint8_t down[128];                   /* notes held now, by a key or MIDI */
    uint8_t sounding[128];               /* notes the engine has on (held, or kept by HOLD) */
    uint8_t latched[128];                /* HOLD's chord */
    uint8_t live[128];                   /* notes sent to the engine to sound (not the arpeggiator's to play) */
    uint16_t ord[128], ordc;             /* the order they were played, for the arpeggiator */
    uint8_t ndown;
    uint8_t hold;                        /* 0 off; 1 armed (the next chord played is held); 2 holding */
} ui;

static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

static void int_text(int32_t v, char *b)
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
    char t[64];
    for (i = 0; i < 27u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 27u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.redraw = 1;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

/* a knob's value as text */
static void value_text(int k, char *t, int words)
{
    t[0] = 0;
    if (k == K_TAPEEND) {
        text_cat(t, set.k[k] ? "8 S" : "OFF");
        return;
    }
    if (k == K_SPEED) {                  /* "1X" "1/2" "1/4" "2X" at the octaves, else a percentage; "REV" backwards */
        int v = set.k[k], pc = (int)(fm_fabsf(speed_of(v)) * 100.0f + 0.5f);
        if (v <= 24)
            text_cat(t, "REV ");
        if (pc == 100)
            text_cat(t, "1X");
        else if (pc == 50)
            text_cat(t, "1/2");
        else if (pc == 25)
            text_cat(t, "1/4");
        else if (pc == 200)
            text_cat(t, "2X");
        else {
            char n[8];
            int_text(pc, n);
            text_cat(t, n);
            text_cat(t, "%");
        }
        return;
    }
    if (k == K_NTYPE) {
        text_cat(t, NTYPE_NAME[set.k[k] % TP_NNATURE]);
        return;
    }
    if (k == K_ORDER) {
        text_cat(t, ORDER_NAME[set.k[k] % TP_NARP]);
        return;
    }
    if (k == K_STEPS) {                  /* steps a loop */
        int_text(STEPS_N[set.k[k]], t);
        if (words)
            text_cat(t, " STEPS");
        return;
    }
    if (k == K_RANGE) {
        int_text(set.k[k], t);
        text_cat(t, words ? " OCTAVES" : " OCT");
        return;
    }
    if (k == K_MOTOR && !set.k[k]) {
        text_cat(t, "OFF");
        return;
    }
    if (k == K_FILTER) {                 /* "OPEN", "LP 30" (a low-pass, 30 of 50 closed), "HP 12" */
        if (!set.k[k]) {
            text_cat(t, "OPEN");
        } else {
            char n[8];
            text_cat(t, set.k[k] < 0 ? "LP " : "HP ");
            int_text(set.k[k] < 0 ? -set.k[k] : set.k[k], n);
            text_cat(t, n);
        }
        return;
    }
    if (k == K_TIME) {
        int_text(set.k[k] * 10, t);
        text_cat(t, words ? " MS" : "MS");
        return;
    }
    int_text(k == K_TUNE ? 400 + set.k[k] : set.k[k], t);
    if (k == K_LENGTH)
        text_cat(t, words ? " S" : "S");
}

/* ---------------------------------------------------------------- notes --- */
/* HOLD: pressed with keys down, those notes stay; pressed with none, the next chord played stays (held as it is
 * played, kept when the last key lets go). Either way the keys then play on over it, as usual. HOLD again: it goes. */
/* ARP: with HOLD's chord, the arpeggiator plays it, and the keys play on over it; without, the keys held are what
 * it plays. */
static int nlatched(void)
{
    int i, n = 0;
    for (i = 0; i < 128; i++)
        n += ui.latched[i];
    return n;
}

static int arp_takes(int m) { return tp_cfg.arp && (ui.latched[m] || !nlatched()); }

static void arp_pool(void)               /* the notes the arpeggiator plays, in the order played */
{
    int i, n = 0, hold = nlatched() > 0;
    uint8_t got[128];
    for (i = 0; i < 128; i++)
        got[i] = hold ? ui.latched[i] : ui.down[i];
    while (n < TP_ARP_MAX) {
        int best = -1;
        for (i = 0; i < 128; i++)
            if (got[i] && (best < 0 || ui.ord[i] < ui.ord[best]))
                best = i;
        if (best < 0)
            break;
        got[best] = 0;
        tp_arp_note[n++] = (uint8_t)best;
    }
    tp_arp_n = (uint8_t)n;
}

static void note_down(int m, int vel)
{
    if (m < 0 || m > 127)
        return;
    if (!ui.down[m])
        ui.ndown++;
    ui.down[m] = 1;
    ui.sounding[m] = 1;
    ui.ord[m] = ++ui.ordc;
    if (ui.hold == 1)
        ui.latched[m] = 1;
    if (arp_takes(m)) {
        arp_pool();
    } else {
        ui.live[m] = 1;
        tp_note_on(m, vel, ui.latched[m]);
    }
}

static void note_up(int m)
{
    if (m < 0 || m > 127 || !ui.down[m])
        return;
    ui.down[m] = 0;
    ui.ndown--;
    if (!ui.latched[m]) {
        ui.sounding[m] = 0;
        if (ui.live[m])
            tp_note_off(m);
        ui.live[m] = 0;
    }
    if (ui.hold == 1)
        ui.hold = 2;                     /* the first key up: the chord is in, and what's played now isn't */
    arp_pool();
}

static void hold_press(void)
{
    int i, any = 0;
    if (ui.hold) {                       /* let it go: what the keys don't hold stops */
        for (i = 0; i < 128; i++) {
            if (ui.latched[i] && !ui.down[i]) {
                ui.sounding[i] = 0;
                if (ui.live[i])
                    tp_note_off(i);
                ui.live[i] = 0;
            }
            ui.latched[i] = 0;
        }
        ui.hold = 0;
        arp_pool();
        app_say("HOLD", "OFF");
        return;
    }
    for (i = 0; i < 128; i++)
        if (ui.down[i]) {
            ui.latched[i] = 1;
            if (ui.live[i])
                tp_note_hold(i);
            any = 1;
        }
    if (any) {
        ui.hold = 2;                     /* the keys down now are the chord, and nothing after */
        app_say("HOLD", "ON");
    } else {
        ui.hold = 1;
        app_say("HOLD", "PLAY A CHORD");
    }
    arp_pool();
}

static void arp_set(int on)              /* ARP on: what it'll play stops sounding as chords; off: they sound again */
{
    int i;
    tp_cfg.arp = (uint8_t)on;
    for (i = 0; i < 128; i++) {
        int want = (ui.down[i] || ui.latched[i]) && !arp_takes(i);
        if (ui.live[i] && !want) {
            tp_note_off(i);
            ui.live[i] = 0;
        } else if (!ui.live[i] && want) {
            tp_note_on(i, 100, ui.latched[i]);
            ui.live[i] = 1;
        }
    }
    arp_pool();
    app_say("ARP", on ? "ON" : "OFF");
}

static void keys_and_midi(void)
{
    uint32_t keys = plat_keys(), ch = keys ^ ui.keys, pkt;
    int k, port;
    for (k = 0; k < NKEYS; k++)
        if (ch & (1u << k)) {
            if (keys & (1u << k)) {
                int m = 53 + k + 12 * set.oct;            /* F3 is key 0 */
                ui.keynote[k] = (uint8_t)m;
                note_down(m, 100);
            } else {
                note_up(ui.keynote[k]);
            }
        }
    ui.keys = keys;
    while (plat_midi_in(&pkt, &port)) {                   /* notes on any channel */
        uint32_t st = (pkt >> 8) & 0xF0u, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        if (st == 0x90u && d2)
            note_down((int)d1, (int)d2);
        else if (st == 0x80u || (st == 0x90u && !d2))
            note_up((int)d1);
        else if (st == 0xB0u && (d1 == 120u || d1 == 123u)) {   /* all sound off, all notes off */
            int i;
            for (i = 0; i < 128; i++)
                ui.down[i] = ui.sounding[i] = ui.latched[i] = 0;
            ui.ndown = 0;
            ui.hold = 0;
            tp_all_off();
        }
    }
}

/* ---------------------------------------------------------------- input --- */
static void knob_turn(int k, int32_t e)
{
    char t[16];
    int32_t v = clamp((int32_t)set.k[k] + k_step(k) * e, k_lo(k), k_hi(k));
    if (v != set.k[k]) {
        set.k[k] = (int8_t)v;
        set_dirty = 1;
        engine_push();
    }
    value_text(k, t, 1);
    app_say(KNOB_NAME[k], t);
}

static void wear_reset(void)
{
    wear.seconds = 0;
    wear_save();
    engine_push();
    app_say("WEAR", "NEW TAPE");
}

static void input(void)
{
    uint32_t btn = plat_buttons(), k, now = plat_ms();
    int32_t e;
    char t[12];
    keys_and_midi();
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        if (k == B_PLAY) {
            hold_press();
        } else if (k == B_ARP) {         /* ARP: off, on and its page; on, elsewhere: its page; on, on its page: off */
            if (!tp_cfg.arp) {
                ui.page = PAGE_ARP;
                arp_set(1);
            } else if (ui.page != PAGE_ARP) {
                ui.page = PAGE_ARP;
                app_say("ARP", "");
            } else {
                arp_set(0);
            }
        } else if (k == B_LFO || k == B_FX || k == B_SEL || k == B_ENV || k == B_GLO) {   /* a page */
            uint32_t p;
            for (p = 0; p < NPAGES; p++)
                if (PAGE_BTN[p] == k)
                    ui.page = (uint8_t)p;
            app_say(PAGE_NAME[ui.page], "");
        } else if (k == B_REC) {
            if (!tp_cfg.freeze) {            /* FREEZE, SPEED back to as played */
                set.k[K_SPEED] = SPEED_1X;
                engine_push();
                tp_cfg.freeze = 1;
                app_say("FROZEN", "");
            } else {                         /* frozen: what's played goes onto the loop while it's held; let
                                              * go soon and it was a tap: the loop let go */
                ui.rec_t = now | 1u;
                tp_cfg.overdub = 1;
            }
        } else if (k == B_OCTDN || k == B_OCTUP) {
            int32_t o = clamp((int32_t)set.oct + (k == B_OCTUP ? 1 : -1), -2, 2);
            if (o != set.oct) {
                set.oct = (int8_t)o;
                set_dirty = 1;
            }
            int_text(set.oct, t);
            app_say("OCTAVE", t);
        } else if (k == B_HOME) {        /* the CPU (now / its peak), and held: a new tape */
            char c[24], m[8];
            ui.home_t = now | 1u;
            c[0] = 0;
            text_cat(c, "CPU ");
            int_text((int32_t)plat_cpu_pct(), m);
            text_cat(c, m);
            text_cat(c, "/");
            int_text((int32_t)ui.cpu_peak, m);
            text_cat(c, m);
            text_cat(c, "%");
            app_say(c, "HOLD: NEW TAPE");
        }
    }
    if (ui.rec_t && !(btn & (1u << B_REC))) {
        tp_cfg.overdub = 0;
        if (now - ui.rec_t < 400u) {         /* a tap: let the loop go */
            tp_cfg.freeze = 0;
            app_say("FREEZE", "OFF");
        }
        ui.rec_t = 0;
    }
    if (ui.home_t && !(btn & (1u << B_HOME)))
        ui.home_t = 0;
    else if (ui.home_t && now - ui.home_t >= 2000u) {
        ui.home_t = 0;
        wear_reset();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        int32_t p = clamp((int32_t)set.patch + e, 0, TP_NPATCH - 1);
        if (p != set.patch) {
            set.patch = (uint8_t)p;
            set_dirty = 1;
            engine_push();
        }
        app_say(TP_PATCH_NAME[set.patch], "");
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {
        int32_t p = clamp((int32_t)set.type + e, 0, TP_NTYPES - 1);
        if (p != set.type) {
            set.type = (uint8_t)p;
            set_dirty = 1;
            engine_push();
        }
        app_say(TP_TYPE_NAME[set.type], "");
    }
    if ((e = plat_enc(EN_SELECT)) != 0)  /* SELECT: the filter, whatever the page */
        knob_turn(K_FILTER, e);
    {
        static const int EN_K[4] = {EN_K1, EN_K2, EN_K3, EN_K4};
        int i;
        for (i = 0; i < 4; i++)
            if ((e = plat_enc(EN_K[i])) != 0 && PAGE_K[ui.page][i] >= 0)
                knob_turn(PAGE_K[ui.page][i], e);
    }
    if (btn != ui.btn)
        ui.redraw = 1;
    ui.btn = btn;
    plat_glow(1);
    {
        uint32_t lit = 0;                /* the keys lit for the notes sounding in their range */
        int i;
        for (i = 0; i < NKEYS; i++) {
            int m = 53 + i + 12 * set.oct;
            if (m >= 0 && m < 128 && ui.sounding[m])
                lit |= 1u << i;
        }
        plat_leds((ui.hold ? 1u << B_PLAY : 0u) | (tp_cfg.freeze ? 1u << B_REC : 0u)
                      | (tp_cfg.arp ? 1u << B_ARP : 0u)
                      | (1u << PAGE_BTN[ui.page]),
                  lit);
    }
}

void app_input_only(void) { input(); }

/* the wear: a second of sound is a second of wear */
static void wear_tick(void)
{
    uint32_t now = plat_ms();
    if (!ui.sec_t)
        ui.sec_t = now;
    while (now - ui.sec_t >= 1000u) {
        ui.sec_t += 1000u;
        if (tp_voices || tp_frozen) {
            float before = wear_age();
            wear.seconds++;
            if (wear_age() != before)
                engine_push();
            if (wear.seconds - wear_saved >= 600u)
                wear_save();
        }
    }
}

static void speak(void)
{
    char t[96], n[12];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, "MELLO. ");
        text_cat(t, TP_PATCH_NAME[set.patch]);
        text_cat(t, ". ");
        text_cat(t, TP_TYPE_NAME[set.type]);
        text_cat(t, ". PAGE ");
        text_cat(t, PAGE_NAME[ui.page]);
        text_cat(t, ". WEAR ");
        int_text(wear_pct(), n);
        text_cat(t, n);
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

/* --------------------------------------------------------------- screen --- */
/* MELLO's colours: a warm near-black, cream and a burnt orange, the tape's own brown; the platform's five steps
 * (gfx.c) set to match */
#define BG RGB(20, 16, 14)
#define INK RGB(238, 226, 200)
#define ORANGE RGB(226, 112, 50)
#define OXIDE RGB(96, 62, 40)
#define OXIDE_DK RGB(58, 38, 26)
#define HUB RGB(232, 228, 218)
#define FACE RGB(46, 40, 36)             /* the deck's faceplate */
#define CHROME RGB(150, 140, 124)
static const uint16_t TPAL[5] = {RGB(58, 48, 42), RGB(122, 106, 90), RGB(176, 160, 138), ORANGE, INK};

static uint16_t mix(uint16_t a, uint16_t b, float t)    /* between two colours, 0..1 */
{
    int r = ((a >> 11) & 31) + (int)((float)(((b >> 11) & 31) - ((a >> 11) & 31)) * t),
        g = ((a >> 5) & 63) + (int)((float)(((b >> 5) & 63) - ((a >> 5) & 63)) * t),
        bl = (a & 31) + (int)((float)((b & 31) - (a & 31)) * t);
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

static void circle(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t x = r, y = 0, err = 1 - r;
    while (x >= y) {
        cv_pset(cx + x, cy + y, c);
        cv_pset(cx + y, cy + x, c);
        cv_pset(cx - y, cy + x, c);
        cv_pset(cx - x, cy + y, c);
        cv_pset(cx - x, cy - y, c);
        cv_pset(cx - y, cy - x, c);
        cv_pset(cx + y, cy - x, c);
        cv_pset(cx + x, cy - y, c);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

static void disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t y;
    for (y = -r; y <= r; y++) {
        int32_t w = (int32_t)fm_sqrtf((float)(r * r - y * y));
        cv_rect(cx - w, cy + y, 2 * w + 1, 1, c);
    }
}

/* a cassette's hub: the pack of tape round it, a white toothed hub turned to a */
static void hub(int32_t cx, int32_t cy, int32_t pack, int32_t hr, float a)
{
    int32_t i;
    disc(cx, cy, pack, OXIDE);
    circle(cx, cy, pack, OXIDE_DK);
    disc(cx, cy, hr, HUB);
    disc(cx, cy, hr - 3, BG);
    for (i = 0; i < 6; i++) {        /* the teeth */
        float t = a + (float)i * (1.0f / 6.0f);
        cv_rect(cx + (int32_t)((float)(hr - 3) * fm_cosf(t * 6.2831853f)) - 1,
                cy + (int32_t)((float)(hr - 3) * fm_sinf(t * 6.2831853f)) - 1, 2, 2, HUB);
    }
}

/* age, drawn: specks and scuffs over a box, as many as the tape is old; the same places every frame */
static void wear_marks(int32_t x, int32_t y, int32_t w, int32_t h, float age, uint16_t c, uint32_t seed)
{
    uint32_t i, n = (uint32_t)(age * (float)(w * h) / 90.0f);
    for (i = 0; i < n; i++) {
        uint32_t q = (i + seed) * 2654435761u;
        cv_pset(x + (int32_t)((q >> 8) % (uint32_t)w), y + (int32_t)((q >> 19) % (uint32_t)h), c);
    }
}

/* the label: paper, yellowing with age, two stripes, the patch's name, and the tape's kind in small */
static void label(int32_t x, int32_t y, int32_t w, int32_t h, float age, const char *kind)
{
    uint16_t paper = mix(INK, RGB(196, 166, 108), age);
    cv_rect(x, y, w, h, paper);
    cv_rect(x, y + h - 7, w, 2, ORANGE);
    cv_rect(x, y + h - 4, w, 1, mix(ORANGE, paper, 0.5f));
    {                                    /* the name centred, or to the left when it would run into the kind */
        int32_t nw = text_w(&FONT_B, TP_PATCH_NAME[set.patch]), kw = text_w(&FONT_XS, kind), nx = x + (w - nw) / 2;
        if (nx + nw > x + w - 8 - kw)
            nx = x + 6;
        cv_text(nx, y + 3, &FONT_B, TP_PATCH_NAME[set.patch], RGB(40, 30, 26));
    }
    cv_text(x + w - 4 - text_w(&FONT_XS, kind), y + 2, &FONT_XS, kind, RGB(120, 96, 70));
    wear_marks(x, y, w, h, age, mix(paper, RGB(120, 96, 70), 0.6f), 7u);
}

/* the shell of the tape in use, its reels turning at the loop's (or the deck's) speed */
static void shell(float age)
{
    float turns = tp_reel_turns, fill = 0.5f + 0.5f * fm_sin_turns(turns * 0.002f);
    int t = set.type;
    if (t == TP_REEL) {                  /* two open reels, a strip of masking tape between them */
        int32_t r = 35, cy = 44, lx = 58, rx = 182, i, k;
        for (k = 0; k < 2; k++) {
            int32_t cx = k ? rx : lx, pk = 14 + (int32_t)(19.0f * (k ? 1.0f - fill : fill));
            disc(cx, cy, r, RGB(150, 148, 142));
            disc(cx, cy, pk, OXIDE);
            for (i = 0; i < 3; i++) {    /* the flange's three cut-outs, the pack showing through */
                float a = turns + (float)i * (1.0f / 3.0f) + 0.16f;
                int32_t ox = (int32_t)(24.0f * fm_cosf(a * 6.2831853f)), oy = (int32_t)(24.0f * fm_sinf(a * 6.2831853f));
                disc(cx + ox, cy + oy, 8, pk > 22 ? OXIDE : BG);
            }
            circle(cx, cy, r, RGB(196, 194, 188));
            disc(cx, cy, 6, HUB);
            disc(cx, cy, 2, BG);
            wear_marks(cx - r, cy - r, 2 * r, 2 * r, age * 0.6f, RGB(110, 108, 102), (uint32_t)k * 31u);
        }
        cv_line(lx, cy + r - 2, 120, 84, OXIDE);
        cv_line(120, 84, rx, cy + r - 2, OXIDE);
        cv_rect(112, 80, 16, 6, RGB(150, 148, 142));            /* the heads */
        {
            uint16_t paper = mix(INK, RGB(196, 166, 108), age);
            int32_t w = text_w(&FONT_XS, TP_PATCH_NAME[set.patch]) + 10;
            cv_rect(120 - w / 2, 36, w, 14, paper);
            cv_text(120 - w / 2 + 5, 38, &FONT_XS, TP_PATCH_NAME[set.patch], RGB(40, 30, 26));
        }
        return;
    }
    if (t == TP_VHS) {                   /* a big black shell, a window over the reels, a white sticker */
        int32_t x = 10, y = 2, w = 220, h = 86;
        cv_rect(x, y, w, h, RGB(26, 26, 28));
        cv_rect(x + 2, y + 2, w - 4, h - 4, RGB(34, 34, 37));
        cv_rect(x + 48, y + 8, 124, 30, RGB(14, 14, 16));
        hub(x + 76, y + 23, 6 + (int32_t)(8.0f * fill), 6, turns);
        hub(x + 144, y + 23, 6 + (int32_t)(8.0f * (1.0f - fill)), 6, turns);
        wear_marks(x + 48, y + 8, 124, 30, age, RGB(60, 60, 64), 3u);   /* the window clouds */
        label(x + 14, y + 46, w - 28, 32, age, "T-120");
        wear_marks(x, y, w, h, age * 0.5f, RGB(70, 70, 74), 11u);
        return;
    }
    {                                    /* cassette, microcassette: a shell, the label above, the window below */
        int small = t == TP_MICRO;
        int32_t w = small ? 158 : 210, h = small ? 78 : 86, x = 120 - w / 2, y = small ? 6 : 2,
                wx = x + w / 2 - (small ? 44 : 62), ww = small ? 88 : 124, wy = y + 42, wh = small ? 26 : 32,
                sep = small ? 52 : 74, hr = small ? 6 : 8;
        uint16_t body = small ? RGB(132, 132, 128) : RGB(62, 56, 50);
        cv_rect(x, y, w, h, mix(body, BG, 0.35f));
        cv_rect(x + 2, y + 2, w - 4, h - 4, body);
        label(x + 10, y + 6, w - 20, 32, age, small ? "MC-30" : "C-60");
        cv_rect(wx, wy, ww, wh, RGB(24, 20, 18));
        hub(120 - sep / 2, wy + wh / 2, hr + 2 + (int32_t)((float)(wh / 2 - hr - 3) * fill), hr, turns);
        hub(120 + sep / 2, wy + wh / 2, hr + 2 + (int32_t)((float)(wh / 2 - hr - 3) * (1.0f - fill)), hr, turns);
        cv_rect(wx, wy, ww, 1, mix(body, BG, 0.5f));
        wear_marks(wx, wy, ww, wh, age, RGB(70, 64, 58), 5u);
        cv_rect(x + w / 2 - 40, y + h - 7, 80, 5, mix(body, BG, 0.25f));   /* the head opening */
        wear_marks(x, y, w, h, age * 0.5f, mix(body, INK, 0.25f), 13u);
        if (tp_drop > 0.2f)
            cv_rect(118, y + h - 7, 4, 5, ORANGE);                    /* a dropout, as it passes */
    }
}

/* the loop laid flat under the deck: recording, a dim strip; frozen, the oxide brown where it holds and dark where
 * it has come off; the head a cream line */
static void gauge(int32_t gx, int32_t gy, int32_t gw, int32_t gh)
{
    uint32_t len = tp_loop_len, ncell = (len + TP_CELL - 1u) / TP_CELL, pos = tp_loop_pos;
    int32_t i, head = gx + (int32_t)(pos * (uint32_t)gw / (len ? len : 1u));   /* < 2^26: 32 bits do */
    for (i = 0; i < gw; i++) {
        uint32_t a = (uint32_t)i * ncell / (uint32_t)gw, b = (uint32_t)(i + 1) * ncell / (uint32_t)gw, d = 0;
        uint16_t c;
        if (b <= a)
            b = a + 1u;
        for (; a < b && a < TP_NCELL; a++)
            if (tp_damage[a] > d)
                d = tp_damage[a];
        if (!tp_frozen)
            c = C_LINE;
        else
            c = d > 150u ? BG : d > 60u ? OXIDE_DK : d > 8u ? OXIDE : ORANGE;
        cv_rect(gx + i, gy, 1, gh, c);
    }
    cv_rect(head, gy - 2, 2, gh + 4, INK);
}

/* a VU meter: a cream face, its scale (-20 .. +3, red past 0), the needle; 0 VU is -12 dBFS (RMS) */

static void draw(void)
{
    char t[40], n[12];
    int32_t i, x;
    uint32_t now = plat_ms();
    float age = tp_cfg.age;

    cv_begin(240, 26, FACE);
    if (now < ui.msg_until) {
        x = cv_text(8, 4, &FONT_B, ui.msg[0], INK);
        cv_text(x + 8, 4, &FONT_B, ui.msg[1], ORANGE);
    } else {
        cv_text(8, 4, &FONT_B, "MELLO", INK);
        t[0] = 0;                        /* the state on the right: frozen, overdubbing, held, the octave; else the tape */
        if (set.oct) {
            text_cat(t, "OCT ");
            if (set.oct > 0)
                text_cat(t, "+");
            int_text(set.oct, n);
            text_cat(t, n);
            text_cat(t, "  ");
        }
        if (set.k[K_FILTER]) {
            value_text(K_FILTER, n, 0);
            text_cat(t, n);
            text_cat(t, "  ");
        }
        if (tp_cfg.arp)
            text_cat(t, "ARP  ");
        if (!t[0])                       /* (the loop, the layer and HOLD are on the deck's lamps) */
            text_cat(t, TP_TYPE_NAME[set.type]);
        cv_text(232 - text_w(&FONT_XS, t), 8, &FONT_XS, t, C_GRAY);
    }
    cv_blit(0, 0);

    cv_begin(240, 104, FACE);            /* the cassette door: the tape in its window, a chrome bezel round it */
    cv_rect(5, 0, 230, 103, CHROME);
    cv_rect(6, 1, 228, 101, mix(FACE, BG, 0.6f));
    cv_rect(7, 2, 226, 99, BG);
    shell(age);
    gauge(14, 93, 212, 5);
    cv_blit(0, 26);

    cv_begin(240, 58, FACE);
    {                                    /* the level in LEDs, the tape counter (the loop's place, seconds), the lamps */
        static float hold_db = -99.0f;
        static uint32_t hold_t;
        float m = fm_sqrtf(0.5f * (tp_vu[0] * tp_vu[0] + tp_vu[1] * tp_vu[1])),
              db = m > 1e-6f ? 6.0206f * fm_log2f(m) : -99.0f;   /* dBFS, RMS */
        static const char *const LAMP[3] = {"REC", "LOOP", "HOLD"};
        uint16_t on[3] = {RGB(236, 64, 44), ORANGE, RGB(240, 196, 90)};
        int lit[3], seg;
        uint32_t ds;                     /* the counter: tenths of a second */
        if (tp_frozen && tp_loop_len)
            ds = (uint32_t)((float)tp_loop_pos * 10.0f * (float)TP_LOOP_DIV / (float)TP_SR);
        else
            ds = (uint32_t)(tp_cfg.length * 10.0f + 0.5f);
        if (db >= hold_db || now - hold_t > 1200u) {   /* the peak LED, held a moment */
            hold_db = db;
            hold_t = now;
        }
        /* 16 LEDs, -40 to -7 dBFS RMS (about -3 dBFS peaks): green, amber from -16, red from -10 */
        cv_rect(6, 6, 116, 30, RGB(16, 13, 12));
        for (seg = 0; seg < 16; seg++) {
            float at = -40.0f + 2.2f * (float)seg;
            int peak = hold_db >= at && hold_db < at + 2.2f;
            uint16_t c = at >= -10.0f ? RGB(236, 64, 44) : at >= -16.0f ? RGB(240, 176, 60) : RGB(120, 200, 90);
            uint16_t off = at >= -10.0f ? RGB(60, 24, 20) : at >= -16.0f ? RGB(60, 46, 22) : RGB(30, 52, 28);
            cv_rect(10 + seg * 7, 11, 5, 20, db >= at || peak ? c : off);
        }
        cv_text(8, 41, &FONT_XS, "LEVEL", C_GRAY);
        cv_text(130, 3, &FONT_XS, tp_frozen ? "LOOP" : "LENGTH", C_GRAY);
        for (i = 0; i < 3; i++) {        /* the counter: three wheels, white on black, seconds and tenths */
            char d[2];
            uint32_t q = i == 0 ? (ds / 100u) % 10u : i == 1 ? (ds / 10u) % 10u : ds % 10u;
            int32_t cx = 170 + i * 20;
            d[0] = (char)('0' + q);
            d[1] = 0;
            cv_rect(cx, 2, 18, 24, i == 2 ? RGB(232, 224, 206) : RGB(12, 10, 9));
            cv_rect(cx, 13, 18, 1, i == 2 ? RGB(200, 190, 170) : RGB(34, 30, 28));
            cv_text(cx + 9 - text_w(&FONT_B, d) / 2, 6, &FONT_B, d, i == 2 ? RGB(20, 16, 14) : INK);
        }
        cv_rect(188, 21, 2, 2, INK);      /* the point: seconds . tenths */
        lit[0] = tp_cfg.overdub;
        lit[1] = tp_frozen;
        lit[2] = ui.hold != 0;
        for (i = 0; i < 3; i++) {
            int32_t lx = 128 + i * 35;
            disc(lx + 3, 43, 3, lit[i] ? on[i] : RGB(66, 56, 50));
            cv_text(lx + 9, 37, &FONT_XS, LAMP[i], lit[i] ? INK : C_GRAY);
        }
    }
    cv_blit(0, 130);

    cv_begin(240, 52, FACE);
    cv_rect(0, 0, 240, 1, mix(FACE, BG, 0.6f));
    for (i = 0; i < 4; i++) {
        int k = PAGE_K[ui.page][i];
        x = 6 + i * 56;
        if (k < 0)
            continue;
        value_text(k, t, 0);
        cv_text(x, 7, &FONT_XS, KNOB_NAME[k], C_GRAY);
        cv_text(x, 23, &FONT_B, t, INK);
    }
    for (i = 0; i < NPAGES; i++)
        cv_rect(230, 4 + 9 * i, 4, 4, ui.page == i ? ORANGE : C_LINE);
    cv_blit(0, 188);
}

void app_ui_init(void)
{
    int k;
    for (k = 0; k < 5; k++)
        pal[k] = TPAL[k];
    lcd_fill(0, 0, 240, 240, BG);
    ui.redraw = 1;
}

void app_frame(void)
{
    static uint32_t last_draw;
    uint32_t now = plat_ms();
    input();
    wear_tick();
    if (now > 3000u && plat_cpu_pct() > ui.cpu_peak)
        ui.cpu_peak = plat_cpu_pct();
    speak();
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (now - last_draw >= 50u)
        ui.redraw = 1;
    if (ui.redraw) {
        ui.redraw = 0;
        last_draw = now;
        draw();
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "type"))
        *got = set.type;
    else if (!strcmp(what, "patch"))
        *got = set.patch;
    else if (!strcmp(what, "hold"))
        *got = ui.hold;
    else if (!strcmp(what, "oct"))
        *got = set.oct;
    else if (!strcmp(what, "frozen"))
        *got = tp_frozen;
    else if (!strcmp(what, "voices"))
        *got = tp_voices;
    else if (!strcmp(what, "notes"))
        *got = (int)tp_notes;
    else if (!strcmp(what, "wear_s"))
        *got = (int)wear.seconds;
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else if (!strcmp(what, "drops"))
        *got = (int)tp_drops;
    else if (!strcmp(what, "passes"))
        *got = (int)tp_passes;
    else if (!strcmp(what, "loop_len"))
        *got = (int)tp_loop_len;
    else if (!strcmp(what, "page"))
        *got = ui.page;
    else if (!strcmp(what, "filter"))
        *got = set.k[K_FILTER];
    else if (!strcmp(what, "speed_pct"))   /* the loop's speed now, %, backwards negative */
        *got = (int)(tp_loop_speed * 100.0f + (tp_loop_speed < 0.0f ? -0.5f : 0.5f));
    else if (!strcmp(what, "arp"))
        *got = tp_cfg.arp;
    else if (!strcmp(what, "arp_n"))
        *got = tp_arp_n;
    else if (!strcmp(what, "overdub"))
        *got = tp_cfg.overdub;
    else if (!strcmp(what, "speed_k"))
        *got = set.k[K_SPEED];
    else if (!strcmp(what, "tune"))
        *got = 400 + set.k[K_TUNE];
    else if (!strcmp(what, "damage")) {
        uint32_t i, sum = 0;
        for (i = 0; i < TP_NCELL; i++)
            sum += tp_damage[i];
        *got = (int)sum;
    } else if (!strcmp(what, "peak")) {
        *got = (int)(tp_peak * 1000.0f);
        tp_peak = 0.0f;
    } else
        return 0;
    return 1;
}
#endif
