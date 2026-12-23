/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal (fm1-base's template); Menagerie's changes CC0 */
/* Menagerie on the FM-1, the app (fm1-base's template, made into Menagerie's player): the keys play one of Menagerie's
 * engines (voices.c, core/mg.c) with velocity and pressure; MIDI in plays it too.
 *   SELECT   the engine          PRESET  its preset           ALGO  which four settings the knobs turn
 *   K1..K4   those four settings OCT- OCT+  the octave        PLAY  drift on or off
 *   SAVE     keeps the engine, the preset, the settings as turned, the octave and drift
 * Part of the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c and announce.c are in scope. */
#include "fastmath.h"
#include "voices.h"

#define SET_MAGIC 0x4D4E4731u            /* "MNG1": the settings record; another magic loads defaults */
#define KNOBS 4u
#define MAXP 24u                         /* (core/mg.h MG_MAX_PARAMS) */
typedef struct {
    uint32_t magic;
    int8_t octave;                       /* -2 .. +2 */
    uint8_t engine, preset, page;
    uint8_t drift;
    uint8_t edited;                      /* the settings are the preset's as turned, not the preset's own */
    uint8_t rsv[2];
    float p[MAXP];                       /* the settings (the engine's order) */
} settings_t;
static settings_t set;
static uint8_t set_dirty;

static const mg_engine_t *eng(void) { return &MG_ENGINE[set.engine]; }
static uint32_t pages(void) { return (eng()->count + KNOBS - 1u) / KNOBS; }

static void sound_send(void)             /* the sound as set, to the voices */
{
    voices_ask(set.engine, set.p, eng()->npresets ? eng()->presets[set.preset].level : 0.0f);
}

static void preset_load(void)            /* the preset's own settings */
{
    uint32_t i;
    const mg_engine_t *e = eng();
    if (set.preset >= e->npresets) set.preset = 0;
    for (i = 0; i < MAXP; i++) set.p[i] = i < e->count ? (e->npresets ? e->presets[set.preset].values[i] : e->params[i].def) : 0.0f;
    set.edited = 0;
    if (set.page >= pages()) set.page = 0;
    sound_send();
}

/* ------------------------------------------------------------------ sound --- */
static volatile uint32_t midi_count;

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if (st < 0xF0u) { midi_count++; voices_midi(st, d1, d2); }
    }
    voices_render(lr, n, master_q12, 44100.0f);
}

void app_panic(void) { voices_panic(); }

/* --------------------------------------------------------------- settings --- */
static void settings_defaults(void)
{
    set.magic = SET_MAGIC;
    set.octave = 0;
    set.engine = 1;                      /* FM: the Bell */
    set.preset = 1;
    set.page = 0;
    set.drift = 0;
    preset_load();
}

static void settings_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC
        || set.octave < -2 || set.octave > 2 || set.engine >= MG_ENGINES || set.drift > 1u) {
        settings_defaults();
        return;
    }
    if (set.preset >= eng()->npresets) set.preset = 0;
    if (set.page >= pages()) set.page = 0;
    if (!set.edited) preset_load();
    else sound_send();
    voices_drift(set.drift);
}

void app_init(void) { settings_load(); }

/* --------------------------------------------------------------------- UI --- */
static struct {
    char msg[2][24];
    uint32_t msg_until;
    uint32_t keys, btn;
    uint8_t prs[NKEYS];
    uint32_t turned_at[KNOBS];
    uint8_t redraw;
} ui;

static void text_cat(char *d, const char *s)
{
    while (*d) d++;
    while (*s) *d++ = *s++;
    *d = 0;
}

static void text_up(char *d, const char *s, uint32_t max)   /* upper case, cut (the big fonts' letters) */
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

/* a setting's value as the screen shows it: whole steps whole, the rest to two or three figures */
static void value_text(float v, char *b)
{
    int32_t whole;
    float a = fm_fabsf(v);
    if (a >= 100.0f || fm_floorf(v) == v) { int_text((int32_t)fm_floorf(v + 0.5f), b); return; }
    whole = (int32_t)a;
    if (v < 0.0f) *b++ = '-';
    int_text(whole, b);
    while (*b) b++;
    *b++ = '.';
    if (a >= 10.0f) { *b++ = (char)('0' + (int32_t)((a - (float)whole) * 10.0f + 0.5f) % 10); *b = 0; return; }
    {
        int32_t f = (int32_t)((a - (float)whole) * 100.0f + 0.5f);
        if (f > 99) f = 99;
        *b++ = (char)('0' + f / 10); *b++ = (char)('0' + f % 10); *b = 0;
    }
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

static void say_sound(void)
{
    char a[24], b[24];
    text_up(a, eng()->name, 23u);
    text_up(b, eng()->npresets ? eng()->presets[set.preset].name : "DEFAULTS", 23u);
    app_say(a, b);
}

static void speak(void)                  /* a screen reader that has just started listening hears the sound */
{
    char t[96], u[24];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        text_up(u, eng()->name, 23u); text_cat(t, u);
        text_cat(t, ". ");
        text_up(u, eng()->npresets ? eng()->presets[set.preset].name : "DEFAULTS", 23u); text_cat(t, u);
        if (set.drift) text_cat(t, ". DRIFT");
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

static void engine_step(int32_t d)
{
    int32_t e = ((int32_t)set.engine + d) % (int32_t)MG_ENGINES;
    if (e < 0) e += (int32_t)MG_ENGINES;
    set.engine = (uint8_t)e;
    set.preset = 0;
    set.page = 0;
    preset_load();
    set_dirty = 1;
    say_sound();
}

static void preset_step(int32_t d)
{
    int32_t n = (int32_t)eng()->npresets, p;
    if (n <= 0) return;
    p = ((int32_t)set.preset + d) % n;
    if (p < 0) p += n;
    set.preset = (uint8_t)p;
    preset_load();
    set_dirty = 1;
    say_sound();
}

static void knob_turn(uint32_t k, int32_t d)
{
    uint32_t which = set.page * KNOBS + k;
    const mg_param_t *q;
    float v;
    char t[24];
    if (which >= eng()->count) return;
    q = &eng()->params[which];
    if (q->curve == MG_INT) v = fm_clampf(set.p[which] + (float)d, q->min, q->max);
    else v = voices_from_unit(set.engine, which, voices_to_unit(set.engine, which, set.p[which]) + (float)d / 64.0f);
    set.p[which] = v;
    set.edited = 1;
    set_dirty = 1;
    sound_send();
    ui.turned_at[k] = plat_ms();
    value_text(v, t);
    {
        char l[24];
        text_up(l, q->label, 23u);
        app_say(l, t);
    }
}

static void octave_step(int32_t d)
{
    int32_t o = clamp(set.octave + d, -2, 2);
    char t[4];
    if (o == set.octave) return;
    voices_event(0xB0u, 123u, 0u);           /* a key held across the change would not find its note off */
    set.octave = (int8_t)o;
    set_dirty = 1;
    t[0] = o < 0 ? '-' : '+'; t[1] = (char)('0' + (o < 0 ? -o : o)); t[2] = 0;
    app_say("OCTAVE", t);
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {            /* key 0 is F3 (MIDI 53) */
        uint32_t bit = 1u << k;
        uint32_t note = (uint32_t)(53 + (int32_t)k + 12 * set.octave);
        if ((keys & bit) && !(ui.keys & bit)) {
            uint32_t v = touch_vel(k);
            ui.prs[k] = 0;
            voices_event(0x90u, note, v ? v : 1u);
            plat_midi_send(0x09u | 0x90u << 8 | note << 16 | v << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            ui.prs[k] = 0;
            voices_event(0x80u, note, 0u);
            plat_midi_send(0x08u | 0x80u << 8 | note << 16, TO_USB);
        } else if ((keys & bit) && touch_pressure(k) != ui.prs[k]) {
            ui.prs[k] = touch_pressure(k);
            voices_event(0xA0u, note, ui.prs[k]);
            plat_midi_send(0x0Au | 0xA0u << 8 | note << 16 | (uint32_t)ui.prs[k] << 24, TO_USB);
        }
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit)) continue;
        if (k == B_OCTDN) octave_step(-1);
        else if (k == B_OCTUP) octave_step(1);
        else if (k == B_PLAY) {
            set.drift = (uint8_t)!set.drift;
            set_dirty = 1;
            voices_drift(set.drift);
            app_say("DRIFT", set.drift ? "ON" : "OFF");
        } else if (k == B_SAVE) {
            if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) { set_dirty = 0; app_say("SAVED", ""); }
            else app_say("SAVE", "FAILED");
        }
    }
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0) continue;
        ui.redraw = 1;
        if (k == EN_SELECT) engine_step(e);
        else if (k == EN_PRESET) preset_step(e);
        else if (k == EN_ALGO) {
            int32_t p = ((int32_t)set.page + e) % (int32_t)pages();
            char t[8], u[12];
            if (p < 0) p += (int32_t)pages();
            set.page = (uint8_t)p;
            set_dirty = 1;
            int_text(p + 1, t); text_cat(t, "/"); int_text((int32_t)pages(), u); text_cat(t, u);
            app_say("SETTINGS", t);
        } else knob_turn(k - EN_K1, e);
    }
    if (keys != ui.keys || btn != ui.btn) ui.redraw = 1;
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn | (set_dirty ? 1u << B_SAVE : 0u) | (set.drift ? 1u << B_PLAY : 0u), keys);
}

void app_input_only(void) { input(); }

static void draw(void)
{
    char t[24];
    uint32_t i, now = plat_ms(), pct = plat_master() * 100u / 4096u;
    cv_begin(240, 32, C_BLACK);
    if (now < ui.msg_until) {
        int32_t x = cv_text(10, 6, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 6, &FONT_B, ui.msg[1], C_HI);
    } else
        cv_text(10, 6, &FONT_B, APP_NAME, C_WHITE);
    cv_blit(0, 0);

    /* the engine, its family, the preset */
    cv_begin(240, 60, C_BLACK);
    text_up(t, eng()->name, 20u);
    cv_text(10, 2, &FONT_B, t, C_HI);
    text_up(t, eng()->family, 23u);
    cv_text(10, 24, &FONT_XS, t, C_GRAY);
    text_up(t, eng()->npresets ? eng()->presets[set.preset].name : "DEFAULTS", 23u);
    cv_text(10, 40, &FONT_XS, t, C_WHITE);
    if (set.edited) cv_text(200, 40, &FONT_XS, "EDIT", C_HI);
    cv_blit(0, 34);

    /* the four settings the knobs turn: name, value, and where it sits in its range */
    cv_begin(240, 96, C_BLACK);
    for (i = 0; i < KNOBS; i++) {
        uint32_t which = set.page * KNOBS + i;
        int32_t x = 4 + (int32_t)(i % 2u) * 118, y = (int32_t)(i / 2u) * 48;
        int lit = ui.turned_at[i] && now - ui.turned_at[i] < 400u;
        char l[24];
        if (which >= eng()->count) continue;
        t[0] = 'K'; t[1] = (char)('1' + i); t[2] = ' '; t[3] = 0;
        text_up(l, eng()->params[which].label, 14u);
        text_cat(t, l);
        cv_text(x, y, &FONT_XS, t, lit ? C_HI : C_GRAY);
        value_text(set.p[which], t);
        cv_text(x, y + 14, &FONT_XS, t, C_WHITE);
        cv_rect(x, y + 30, 110, 4, C_LINE);
        cv_rect(x, y + 30, (int32_t)(110.0f * voices_to_unit(set.engine, which, set.p[which])), 4, lit ? C_HI : C_GRAY);
    }
    cv_blit(0, 98);

    /* the page, the octave, drift, voices, volume */
    cv_begin(240, 40, C_BLACK);
    int_text((int32_t)set.page + 1, t); text_cat(t, "/");
    { char u[8]; int_text((int32_t)pages(), u); text_cat(t, u); }
    cv_text(4, 4, &FONT_XS, "SET", C_GRAY);
    cv_text(30, 4, &FONT_XS, t, C_HI);
    cv_text(70, 4, &FONT_XS, "OCT", C_GRAY);
    t[0] = set.octave < 0 ? '-' : '+'; t[1] = (char)('0' + (set.octave < 0 ? -set.octave : set.octave)); t[2] = 0;
    cv_text(96, 4, &FONT_XS, t, C_HI);
    cv_text(124, 4, &FONT_XS, "DRIFT", set.drift ? C_HI : C_DIM);
    cv_text(178, 4, &FONT_XS, "VOL", C_GRAY);
    int_text((int32_t)pct, t); text_cat(t, "%");
    cv_text(204, 4, &FONT_XS, t, C_HI);
    int_text((int32_t)voices_sounding(), t);
    cv_text(4, 20, &FONT_XS, "VOICES", C_GRAY);
    cv_text(52, 20, &FONT_XS, t, C_WHITE);
    cv_blit(0, 198);
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.redraw = 1;
}

void app_frame(void)
{
    static uint32_t last_pct, last_sounding, last_midi;
    uint32_t i, now = plat_ms(), pct = plat_master() * 100u / 4096u;
    input();
    speak();
    for (i = 0; i < KNOBS; i++)
        if (ui.turned_at[i] && now - ui.turned_at[i] >= 400u) { ui.turned_at[i] = 0; ui.redraw = 1; }
    if (pct != last_pct || voices_sounding() != last_sounding || midi_count != last_midi || (ui.msg_until && now >= ui.msg_until)) {
        last_pct = pct;
        last_sounding = voices_sounding();
        last_midi = midi_count;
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
    settings_load();
    set_dirty = 0;
    ui.redraw = 1;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "octave")) *got = set.octave;
    else if (!strcmp(what, "engine")) *got = set.engine;
    else if (!strcmp(what, "preset")) *got = set.preset;
    else if (!strcmp(what, "page")) *got = set.page;
    else if (!strcmp(what, "drift")) *got = set.drift;
    else if (!strcmp(what, "dirty")) *got = set_dirty;
    else if (!strcmp(what, "edited")) *got = set.edited;
    else if (!strcmp(what, "sounding")) *got = (int)voices_sounding();
    else if (!strncmp(what, "unit", 4)) {   /* unitN: setting N's place, in thousandths */
        uint32_t n = (uint32_t)atoi(what + 4);
        *got = n < eng()->count ? (int)(1000.0f * voices_to_unit(set.engine, n, set.p[n]) + 0.5f) : -1;
    } else return 0;
    return 1;
}
#endif
