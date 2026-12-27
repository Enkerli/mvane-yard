/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal (fm1-base's template); Swoop's changes CC0 */
/* Swoop on the FM-1, the app (fm1-base's template, made into Swoop's player). Swoop is a ribbon instrument over a
 * chord chart; on the FM-1 the keys stand in for its ribbons and pads:
 *   white keys  the lead, landing on the lane's notes: each white key plays the lane note nearest its own pitch, so
 *               the keyboard keeps its register and every key lands somewhere that fits the chord. One voice: the
 *               latest key held sounds, and the voice glides from note to note (K1)
 *   leaning     on a held white key (F3 to C5, the keys with pressure) slides the lead up toward the lane's next
 *               note, all the way at full lean (K2 sets how far): the pitches between the notes, Swoop's ribbon
 *   black keys  the chart's pads, left to right: choosing one changes the chord the lanes follow and sounds the pad
 *               (its bass and guide tones); the same pad again lets it go
 *   ALGO        the lane: guide tones, chord tones, pentatonic, tensions, or the next chord's tones (as built; the
 *               board's layout below changes which lanes it steps through, and in what order)
 *   EDIT        the layout (the suite's, swoop_layout.h): tapped, only this lane (ALGO then stays on it), again every
 *               lane back; held while ALGO turns, this lane moves earlier or later; held with HOME, as built
 *   PRESET      the chart          SELECT  the sound (the lead's and the pad's: one sound)   PLAY  the pad on or off
 *   K1 glide  K2 lean  K3 pad level                               OCT- OCT+  the white keys' octave
 *   SAVE        keeps all of it
 * USB MIDI out: MPE, the lead on channel 2 with its pitch in bends (48 semitones), the pad's notes on 3 to 5; the
 * zone's setup goes out at start and when the chart changes. The charts come from the MTILT Suite's Swoop model
 * (charts.h, swoop/tools/make-charts.mjs). Part of the unity build (device/unity.c, host/plat_host.c), after the
 * platform: gfx.c and announce.c are in scope. */
#include "fastmath.h"
#include "voices.h"
#include "charts.h"
#include "swoop_layout.h"

#define SET_MAGIC 0x53575031u            /* "SWP1": the settings record; another magic loads defaults */
typedef struct {
    uint32_t magic;
    int8_t octave;                       /* -2 .. +2 */
    uint8_t lead, padsnd, chart, lane, pads_on;
    uint8_t glide, lean, padlvl;         /* 0 .. 100 */
    uint8_t lorder, lhidden;             /* the layout: the lanes' order (2 bits each, first lowest), the hidden ones
                                          * (a bit each); 0 0 in an older record reads as built */
    uint8_t rsv[1];
} settings_t;
static settings_t set;
static uint8_t set_dirty;

typedef struct { uint8_t engine, preset; } sound_t;
/* sustained sounds that glide well (no Karplus-Strong: voices.c), a synth lead first (the suite's Hollow lead: Swoop
 * plays a lead for now). One sound for the lead and the pad (Alex, 2026-12-27), as on the page and the plugin. */
static const sound_t LEADS[] = {
    {MG_E_SUBTRACTIVE, 2}, {MG_E_FORMANT, 0}, {MG_E_WAVEFOLD, 1}, {MG_E_FM, 3}, {MG_E_SUBTRACTIVE, 1}, {MG_E_MODAL, 3},
};
#define NLEADS (sizeof LEADS / sizeof LEADS[0])
static const char *const LANE_NAME[SW_LANES] = {"Guides", "Chord", "Penta", "Tensions", "Next"};
static const char *const LANE_SAY[SW_LANES] = {"GUIDE TONES", "CHORD TONES", "PENTATONIC", "TENSIONS", "NEXT CHORD"};
static const uint8_t WHITE[16] = PLAT_WHITE_KEYS, BLACK[11] = PLAT_BLACK_KEYS;
#define SENSED_KEYS 20u                  /* F3 .. C5 have pressure (lib/touch.h) */
#define LEAD_CH 1u                       /* MIDI channels, from 0: the zone's manager is 0 */
#define PAD_CH 2u
#define MPE_RANGE 48.0f

static const sw_chart_t *chart(void) { return &SW_CHARTS[set.chart]; }
static uint32_t cur;                     /* the pad chosen */
static const sw_pad_t *padp(void) { return &chart()->pads[cur]; }
static const char *preset_name(const sound_t *s) { return MG_ENGINE[s->engine].presets[s->preset].name; }

/* ------------------------------------------------------------- MIDI out --- */
static uint32_t out_q[64], out_w, out_r;
static void out(uint32_t st, uint32_t d1, uint32_t d2)
{
    uint32_t nw = (out_w + 1u) % 64u;
    if (nw == out_r) return;             /* full: dropped (the setup and a glide's bends fit easily) */
    out_q[out_w] = (st >> 4) | st << 8 | (d1 & 0x7Fu) << 16 | (d2 & 0x7Fu) << 24;
    out_w = nw;
}
static void out_drain(void)
{
    while (out_r != out_w && plat_midi_out_room(TO_USB)) { plat_midi_send(out_q[out_r], TO_USB); out_r = (out_r + 1u) % 64u; }
}
static void rpn(uint32_t ch, uint32_t which, uint32_t v)
{
    out(0xB0u | ch, 101u, 0u); out(0xB0u | ch, 100u, which); out(0xB0u | ch, 6u, v);
}
static void mpe_setup(void)              /* the lower zone, 15 members; the members' bends +-48 */
{
    uint32_t ch;
    rpn(0, 6u, 15u);
    for (ch = LEAD_CH; ch < PAD_CH + 3u; ch++) rpn(ch, 0u, (uint32_t)MPE_RANGE);
}

/* ---------------------------------------------------------------- sound --- */
static void sounds_send(void)
{
    const sound_t *l = &LEADS[set.lead];
    voices_sound(PART_LEAD, l->engine, MG_ENGINE[l->engine].presets[l->preset].values, MG_ENGINE[l->engine].presets[l->preset].level);
    voices_sound(PART_PAD, l->engine, MG_ENGINE[l->engine].presets[l->preset].values, MG_ENGINE[l->engine].presets[l->preset].level);
    voices_level(PART_LEAD, 0.8f);
    voices_level(PART_PAD, (float)set.padlvl / 100.0f);
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu;
        if ((st & 0xF0u) == 0xB0u && (d1 == 123u || d1 == 120u)) voices_panic();
    }
    voices_render(lr, n, master_q12, 44100.0f);
}

void app_panic(void) { voices_panic(); }

/* -------------------------------------------------------------- the lanes --- */
/* the lane note nearest a pitch (a tie goes up); the lane's next note above one */
static int nearest(int w, uint32_t m)
{
    int d;
    if (!(m & 0xFFFu)) return w;
    for (d = 0; d < 12; d++) {
        if (m >> ((w + d) % 12) & 1u) return w + d;
        if (w - d >= 0 && m >> ((w - d) % 12) & 1u) return w - d;
    }
    return w;
}
static int above(int t, uint32_t m)
{
    int d;
    for (d = 1; d <= 12; d++) if (m >> ((t + d) % 12) & 1u) return t + d;
    return t + 12;
}
/* ---------------------------------------------------------------- the layout --- */
/* Which lanes ALGO steps through, in what order: the suite's layout (swoop_layout.h, the page's own rules). Its four
 * lanes are the page's ribbons (0 guides, 1 penta, 2 tensions, 3 next); guides gives ALGO two stops, guides and chord. */
static sw_layout_t lay;
static int lane_of_stop(int stop) { return stop == SW_GUIDES || stop == SW_CHORD ? 0 : stop == SW_PENTA ? 1 : stop == SW_TENSIONS ? 2 : 3; }
static void lane_fit(void)               /* the lane on one of the layout's stops (the first, if its own is hidden) */
{
    int st[5], n = sw_layout_stops(&lay, st), i;
    for (i = 0; i < n; i++) if (st[i] == set.lane) return;
    set.lane = (uint8_t)st[0];
}
static void lane_step(int32_t d)
{
    int st[5], n = sw_layout_stops(&lay, st), i, at = 0;
    for (i = 0; i < n; i++) if (st[i] == set.lane) at = i;
    at = (int)(((at + d) % n + n) % n);
    set.lane = (uint8_t)st[at];
}
static int layout_default(void) { return sw_layout_pack_order(&lay) == 0xE4u && lay.hidden == 0; }
static void layout_keep(void)
{
    set.lorder = sw_layout_pack_order(&lay);
    set.lhidden = lay.hidden;
    set_dirty = 1;
    lane_fit();
}
static int layout_focused(void) { int sh[4]; return sw_layout_shown(&lay, sh) == 1; }

static uint32_t lane_mask(void) { return padp()->mask[set.lane]; }
static const sw_pad_t *lane_owner(void) { return set.lane == SW_NEXT ? &chart()->pads[(cur + 1u) % chart()->count] : padp(); }
static int key_pitch(uint32_t k) { return 53 + (int)k + 12 * set.octave; }
static int key_target(uint32_t k) { return nearest(key_pitch(k), lane_mask()); }

/* --------------------------------------------------------------- the lead --- */
static struct {
    uint8_t held[16], n;                 /* white keys held, in the order pressed: the latest sounds */
    float pitch, goal;                   /* where the voice is, where it is going (MIDI notes) */
    uint8_t gate, vel, note;             /* note: the MIDI note-on it went out as */
    int16_t bend_sent;
    uint32_t bend_at;
} ld;

static void lead_release(uint32_t k)
{
    uint32_t i, j;
    for (i = j = 0; i < ld.n; i++) if (ld.held[i] != k) ld.held[j++] = ld.held[i];
    ld.n = (uint8_t)j;
}

static void lead_step(uint32_t dt_ms, const uint8_t *prs)
{
    uint32_t k;
    float tau;
    if (!ld.n) {
        if (ld.gate) {
            ld.gate = 0;
            voices_lead(0, ld.pitch, 0);
            out(0x80u | LEAD_CH, ld.note, 0u);
        }
        return;
    }
    k = ld.held[ld.n - 1u];
    {
        int t = key_target(k), u = above(t, lane_mask());
        float f = 0.0f;
        if (k < SENSED_KEYS) {           /* the lean: a little rest first, so a key held still stays on its note */
            f = ((float)prs[k] - 10.0f) / 100.0f;
            f = fm_clampf(f, 0.0f, 1.0f) * (float)set.lean / 100.0f;
        }
        ld.goal = (float)t + f * (float)(u - t);
    }
    if (!ld.gate) {                      /* a first key: the voice starts on its note */
        ld.pitch = ld.goal;
        ld.gate = 1;
        ld.note = (uint8_t)clamp((int32_t)fm_floorf(ld.pitch + 0.5f), 0, 127);
        ld.bend_sent = (int16_t)(8192 + (int32_t)((ld.pitch - (float)ld.note) / MPE_RANGE * 8192.0f));
        out(0xE0u | LEAD_CH, (uint32_t)ld.bend_sent & 0x7Fu, (uint32_t)ld.bend_sent >> 7);
        out(0x90u | LEAD_CH, ld.note, ld.vel);
        voices_lead(1, ld.pitch, ld.vel);
        return;
    }
    tau = 3.0f + (float)set.glide * 4.0f;   /* K1: 3 to 403 ms to most of the way */
    ld.pitch += (ld.goal - ld.pitch) * fm_minf(1.0f, (float)dt_ms / tau);
    if (fm_fabsf(ld.goal - ld.pitch) < 0.002f) ld.pitch = ld.goal;
    voices_lead(1, ld.pitch, 0);
    {
        int32_t b = 8192 + (int32_t)((ld.pitch - (float)ld.note) / MPE_RANGE * 8192.0f);
        b = clamp(b, 0, 16383);
        if (b != ld.bend_sent && plat_ms() - ld.bend_at >= 4u) {
            ld.bend_sent = (int16_t)b;
            ld.bend_at = plat_ms();
            out(0xE0u | LEAD_CH, (uint32_t)b & 0x7Fu, (uint32_t)b >> 7);
        }
    }
}

/* ---------------------------------------------------------------- the pad --- */
static uint8_t pad_sounding, pad_out[3], pad_nout;

static void pad_stop(void)
{
    uint32_t i;
    for (i = 0; i < pad_nout; i++) out(0x80u | (PAD_CH + i), pad_out[i], 0u);
    pad_nout = 0;
    pad_sounding = 0;
    voices_pad(0, 0, 0);
}

static void pad_play(uint32_t vel)
{
    uint32_t i;
    const sw_pad_t *p = padp();
    for (i = 0; i < pad_nout; i++) out(0x80u | (PAD_CH + i), pad_out[i], 0u);
    pad_nout = p->npad;
    for (i = 0; i < pad_nout; i++) { pad_out[i] = p->pad[i]; out(0x90u | (PAD_CH + i), p->pad[i], vel); }
    voices_pad(p->pad, p->npad, vel);
    pad_sounding = 1;
}

/* --------------------------------------------------------------- settings --- */
static void settings_defaults(void)
{
    set.magic = SET_MAGIC;
    set.octave = 0;
    set.lead = 0;
    set.padsnd = 0;                      /* unused: the pad plays the lead's sound */
    set.chart = 0;
    set.lane = SW_GUIDES;
    set.pads_on = 1;
    set.glide = 15;                      /* ~60 ms: the Cardenza's */
    set.lean = 100;
    set.padlvl = 55;
    set.lorder = 0xE4u;                  /* 0 1 2 3: as built */
    set.lhidden = 0;
}

static void settings_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC
        || set.octave < -2 || set.octave > 2 || set.lead >= NLEADS || set.chart >= SW_NCHARTS
        || set.lane >= SW_LANES || set.glide > 100u || set.lean > 100u || set.padlvl > 100u)
        settings_defaults();
    sw_layout_unpack(&lay, set.lorder, set.lhidden);   /* an older record's 0 0 reads as built */
    set.lorder = sw_layout_pack_order(&lay);
    set.lhidden = lay.hidden;
    lane_fit();
    cur = 0;
    sounds_send();
}

void app_init(void) { settings_load(); mpe_setup(); }

/* --------------------------------------------------------------------- UI --- */
static struct {
    char msg[2][24];
    uint32_t msg_until, last_ms;
    uint32_t keys, btn;
    uint8_t prs[NKEYS];
    uint8_t redraw;
    uint8_t edit_used;                   /* EDIT held: something happened (a lane moved, HOME), so letting go doesn't focus */
} ui;

static void text_cat(char *d, const char *s)
{
    while (*d) d++;
    while (*s) *d++ = *s++;
    *d = 0;
}

static void text_up(char *d, const char *s, uint32_t max)
{
    uint32_t i;
    for (i = 0; i < max && s[i]; i++) d[i] = (char)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32 : s[i]);
    d[i] = 0;
}

static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do t[n++] = (char)('0' + u % 10u); while ((u /= 10u) && n < 11);
    if (v < 0) *b++ = '-';
    while (n) *b++ = t[--n];
    *b = 0;
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++) ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++) ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.redraw = 1;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) { text_cat(t, " "); text_cat(t, ui.msg[1]); }
        ann_say(t, 0, ANN_NOW);
    }
}

static void speak(void)                  /* a screen reader that has just started listening hears where things are */
{
    char t[96], u[24];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        text_up(u, chart()->name, 23u); text_cat(t, u);
        text_cat(t, ". ");
        text_cat(t, padp()->symbol);
        text_cat(t, ". ");
        text_cat(t, LANE_SAY[set.lane]);
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

static void choose_pad(uint32_t b, uint32_t vel)
{
    char t[8];
    if (b >= chart()->count) { app_say("NO PAD", "THERE"); return; }
    if (b == cur && pad_sounding) { pad_stop(); app_say(padp()->symbol, "OFF"); return; }
    cur = b;
    if (set.pads_on) pad_play(vel);
    int_text((int32_t)b + 1, t);
    app_say(padp()->symbol, t);
}

static void chart_step(int32_t d)
{
    int32_t c = ((int32_t)set.chart + d) % (int32_t)SW_NCHARTS;
    if (c < 0) c += (int32_t)SW_NCHARTS;
    pad_stop();
    set.chart = (uint8_t)c;
    cur = 0;
    set_dirty = 1;
    mpe_setup();                         /* a DAW plugged in since the start hears the zone again */
    {
        char a[24];
        text_up(a, chart()->name, 23u);
        app_say(a, padp()->symbol);
    }
}

static void wrap_step(uint8_t *v, int32_t d, uint32_t n)
{
    int32_t x = ((int32_t)*v + d) % (int32_t)n;
    if (x < 0) x += (int32_t)n;
    *v = (uint8_t)x;
}

static void knob_turn(uint32_t k, int32_t d)
{
    char t[24];
    if (k == 3) return;                  /* K4: free (it chose the pad's sound; the pad now plays the lead's) */
    set_dirty = 1;
    if (k == 0) { set.glide = (uint8_t)clamp(set.glide + d * 2, 0, 100); int_text(3 + set.glide * 4, t); text_cat(t, " MS"); app_say("GLIDE", t); }
    else if (k == 1) { set.lean = (uint8_t)clamp(set.lean + d * 2, 0, 100); int_text(set.lean, t); text_cat(t, "%"); app_say("LEAN", t); }
    else if (k == 2) { set.padlvl = (uint8_t)clamp(set.padlvl + d * 2, 0, 100); voices_level(PART_PAD, (float)set.padlvl / 100.0f); int_text(set.padlvl, t); text_cat(t, "%"); app_say("PAD LEVEL", t); }
}

static void octave_step(int32_t d)
{
    int32_t o = clamp(set.octave + d, -2, 2);
    char t[4];
    if (o == set.octave) return;
    set.octave = (int8_t)o;
    set_dirty = 1;
    t[0] = o < 0 ? '-' : '+'; t[1] = (char)('0' + (o < 0 ? -o : o)); t[2] = 0;
    app_say("OCTAVE", t);
}

static int white_of(uint32_t k) { uint32_t i; for (i = 0; i < 16u; i++) if (WHITE[i] == k) return (int)i; return -1; }
static int black_of(uint32_t k) { uint32_t i; for (i = 0; i < 11u; i++) if (BLACK[i] == k) return (int)i; return -1; }

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, now = plat_ms();
    int32_t e;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            uint32_t v = k < SENSED_KEYS ? touch_vel(k) : touch_vel_contact(k);
            if (!v) v = 90u;
            ui.prs[k] = 0;
            if (white_of(k) >= 0) {
                lead_release(k);
                if (ld.n < 16u) ld.held[ld.n++] = (uint8_t)k;
                if (!ld.gate) ld.vel = (uint8_t)v;
            } else if (black_of(k) >= 0) choose_pad((uint32_t)black_of(k), v);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            ui.prs[k] = 0;
            if (white_of(k) >= 0) lead_release(k);
        } else if ((keys & bit) && k < SENSED_KEYS) ui.prs[k] = touch_pressure(k);
    }
    if (!(btn & 1u << B_EDIT) && (ui.btn & 1u << B_EDIT) && !ui.edit_used) {   /* EDIT tapped: only this lane, or all back */
        sw_layout_focus(&lay, lane_of_stop(set.lane));
        layout_keep();
        app_say(layout_focused() ? "ONLY" : "EVERY LANE", layout_focused() ? LANE_SAY[set.lane] : "BACK");
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit)) continue;
        if (k == B_EDIT) ui.edit_used = 0;
        else if (k == B_HOME && (btn & 1u << B_EDIT)) {   /* EDIT and HOME: the lanes as built */
            sw_layout_default(&lay);
            layout_keep();
            ui.edit_used = 1;
            app_say("LANES", "AS BUILT");
        } else if (k == B_OCTDN) octave_step(-1);
        else if (k == B_OCTUP) octave_step(1);
        else if (k == B_PLAY) {
            set.pads_on = (uint8_t)!set.pads_on;
            set_dirty = 1;
            if (!set.pads_on) pad_stop();
            app_say("PAD SOUND", set.pads_on ? "ON" : "OFF");
        } else if (k == B_SAVE) {
            if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) { set_dirty = 0; app_say("SAVED", ""); }
            else app_say("SAVE", "FAILED");
        }
    }
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0) continue;
        ui.redraw = 1;
        if (k == EN_SELECT) {
            char t[24];
            wrap_step(&set.lead, e, NLEADS);
            set_dirty = 1;
            sounds_send();
            text_up(t, preset_name(&LEADS[set.lead]), 23u);
            app_say("LEAD", t);
        } else if (k == EN_PRESET) chart_step(e);
        else if (k == EN_ALGO && (btn & 1u << B_EDIT)) {   /* EDIT held: this lane moves earlier or later */
            sw_layout_move(&lay, lane_of_stop(set.lane), e > 0 ? 1 : -1);
            layout_keep();
            ui.edit_used = 1;
            {
                int st[5], n = sw_layout_stops(&lay, st), i, at = 0;
                char t[8];
                for (i = 0; i < n; i++) if (st[i] == set.lane) at = i;
                int_text(at + 1, t); text_cat(t, " OF "); { char u[4]; int_text(n, u); text_cat(t, u); }
                app_say(LANE_SAY[set.lane], t);
            }
        } else if (k == EN_ALGO) {
            lane_step(e);
            set_dirty = 1;
            app_say("LANE", LANE_SAY[set.lane]);
        } else knob_turn(k - EN_K1, e);
    }
    lead_step(ui.last_ms ? now - ui.last_ms : 0u, ui.prs);
    ui.last_ms = now;
    out_drain();
    if (keys != ui.keys || btn != ui.btn) ui.redraw = 1;
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn | (set_dirty ? 1u << B_SAVE : 0u) | (set.pads_on ? 1u << B_PLAY : 0u) | (layout_default() ? 0u : 1u << B_EDIT), keys);
}

void app_input_only(void) { input(); }

#define PEACH RGB(255, 192, 171)         /* the icon's three lines */
#define LIME RGB(223, 255, 129)
#define LAVENDER RGB(173, 166, 255)

static void draw(void)
{
    char t[32];
    uint32_t i, now = plat_ms(), pct = plat_master() * 100u / 4096u;
    const sw_pad_t *p = padp(), *o = lane_owner();
    uint32_t m = lane_mask();
    cv_begin(240, 32, C_BLACK);
    if (now < ui.msg_until) {
        int32_t x = cv_text(10, 6, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 6, &FONT_B, ui.msg[1], C_HI);
    } else
        cv_text(10, 6, &FONT_B, APP_NAME, C_WHITE);
    cv_blit(0, 0);

    /* the chart: its name, then its pads as the black keys hold them, the chosen one lit */
    cv_begin(240, 52, C_BLACK);
    cv_text(10, 0, &FONT_XS, chart()->name, C_GRAY);
    {
        int32_t x = 10;
        for (i = 0; i < chart()->count && x < 236; i++) {
            uint16_t c = i == cur ? (pad_sounding ? PEACH : C_WHITE) : C_DIM;
            x = cv_text(x, 18, &FONT_B, chart()->pads[i].symbol, c) + 10;
        }
    }
    cv_blit(0, 34);

    /* the lane and where the lead is: its note, its degree over the chord, how far between notes */
    cv_begin(240, 52, C_BLACK);
    cv_text(10, 0, &FONT_XS, "LANE", C_GRAY);
    cv_text(48, 0, &FONT_XS, LANE_NAME[set.lane], LIME);
    if (layout_focused()) cv_text(200, 0, &FONT_XS, "ONLY", C_GRAY);
    else if (!layout_default()) cv_text(200, 0, &FONT_XS, "EDIT", C_GRAY);
    if (set.lane == SW_NEXT) { cv_text(120, 0, &FONT_XS, "OVER", C_GRAY); cv_text(156, 0, &FONT_XS, o->symbol, C_WHITE); }
    if (ld.gate) {
        int n = (int)fm_floorf(ld.pitch + 0.5f);
        int32_t cents = (int32_t)fm_floorf((ld.pitch - (float)n) * 100.0f + 0.5f), x;
        x = cv_text(10, 18, &FONT_B, o->name[((n % 12) + 12) % 12], LAVENDER);
        x = cv_text(x + 8, 18, &FONT_B, o->degree[((n % 12) + 12) % 12], C_HI);
        if (cents) { t[0] = cents > 0 ? '+' : 0; t[1] = 0; if (cents > 0) int_text(cents, t + 1); else int_text(cents, t); text_cat(t, " c"); cv_text(x + 12, 18, &FONT_B, t, C_GRAY); }
    } else
        cv_text(10, 18, &FONT_XS, "white keys play, black keys choose", C_DIM);
    cv_blit(0, 88);

    /* the white keys' landings: the note each one plays in this lane */
    cv_begin(240, 40, C_BLACK);
    for (i = 0; i < 16u; i++) {
        int32_t x = (int32_t)i * 15;
        int tgt = nearest(key_pitch(WHITE[i]), m);
        int held = (ui.keys >> WHITE[i]) & 1u;
        cv_rect(x + 1, 0, 13, 22, held ? LAVENDER : C_LINE);
        cv_text(x + 2, 4, &FONT_XS, o->name[tgt % 12], held ? C_BLACK : C_GRAY);
        if (WHITE[i] < SENSED_KEYS) cv_rect(x + 1, 24, 13, 2, C_DIM);   /* these keys lean */
    }
    cv_blit(0, 142);

    /* the knobs, the octave, the pad's sound, the volume */
    cv_begin(240, 56, C_BLACK);
    cv_text(4, 0, &FONT_XS, "GLIDE", C_GRAY);
    int_text(3 + set.glide * 4, t); text_cat(t, "ms");
    cv_text(4, 14, &FONT_XS, t, C_HI);
    cv_text(64, 0, &FONT_XS, "LEAN", C_GRAY);
    int_text(set.lean, t); text_cat(t, "%");
    cv_text(64, 14, &FONT_XS, t, C_HI);
    cv_text(118, 0, &FONT_XS, "PAD", C_GRAY);
    int_text(set.padlvl, t); text_cat(t, "%");
    cv_text(118, 14, &FONT_XS, t, set.pads_on ? C_HI : C_DIM);
    cv_text(160, 0, &FONT_XS, "lead's sound", set.pads_on ? C_GRAY : C_DIM);
    cv_text(4, 34, &FONT_XS, preset_name(&LEADS[set.lead]), PEACH);
    cv_text(124, 34, &FONT_XS, "OCT", C_GRAY);
    t[0] = set.octave < 0 ? '-' : '+'; t[1] = (char)('0' + (set.octave < 0 ? -set.octave : set.octave)); t[2] = 0;
    cv_text(150, 34, &FONT_XS, t, C_HI);
    int_text((int32_t)pct, t); text_cat(t, "%");
    cv_text(178, 34, &FONT_XS, "VOL", C_GRAY);
    cv_text(204, 34, &FONT_XS, t, C_HI);
    cv_blit(0, 184);
    (void)p;
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.redraw = 1;
}

void app_frame(void)
{
    static uint32_t last_pct, last_sounding, last_note;
    uint32_t now = plat_ms(), pct = plat_master() * 100u / 4096u, note = ld.gate ? (uint32_t)(ld.pitch * 20.0f) : 0u;
    input();
    speak();
    if (pct != last_pct || voices_sounding() != last_sounding || note != last_note || (ui.msg_until && now >= ui.msg_until)) {
        last_pct = pct;
        last_sounding = voices_sounding();
        last_note = note;
        if (now >= ui.msg_until) ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (ui.redraw) { ui.redraw = 0; draw(); }
}

/* ------------------------------------------------------------ companion --- */
int app_file_busy(void) { return 0; }
void app_file_changed(uint32_t obj)
{
    if (obj != OBJ_SETTINGS) return;
    pad_stop();
    settings_load();
    set_dirty = 0;
    ui.redraw = 1;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "octave")) *got = set.octave;
    else if (!strcmp(what, "chart")) *got = set.chart;
    else if (!strcmp(what, "pad")) *got = (int)cur;
    else if (!strcmp(what, "lane")) *got = set.lane;
    else if (!strcmp(what, "lead")) *got = set.lead;
    else if (!strcmp(what, "padsnd")) *got = set.padsnd;
    else if (!strcmp(what, "lorder")) *got = set.lorder;
    else if (!strcmp(what, "lhidden")) *got = set.lhidden;
    else if (!strcmp(what, "pads_on")) *got = set.pads_on;
    else if (!strcmp(what, "pad_sounding")) *got = pad_sounding;
    else if (!strcmp(what, "dirty")) *got = set_dirty;
    else if (!strcmp(what, "sounding")) *got = (int)voices_sounding();
    else if (!strcmp(what, "gate")) *got = ld.gate;
    else if (!strcmp(what, "cents")) *got = ld.gate ? (int)fm_floorf(ld.pitch * 100.0f + 0.5f) : -1;   /* the lead, in cents */
    else if (!strcmp(what, "goal")) *got = ld.gate ? (int)fm_floorf(ld.goal * 100.0f + 0.5f) : -1;
    else return 0;
    return 1;
}
#endif
