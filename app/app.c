/* SPDX-License-Identifier: GPL-3.0-only */
/* mvane yard. Everything played becomes MIDI-like events on one bus, which feeds the synths (synth.c's YARD,
 * clipper/'s Clipper), USB-MIDI out (MPE, lower zone) and the always-on history (core/rec). REC captures from the
 * history after the fact, PLAY replays the take through the same bus, SAVE keeps it in the flash, and the companion
 * services give it to a computer as take.mvt (tools/mvt2mid.py makes a MIDI file of it).
 *
 * What each control does, page by page and layer by layer, is in docs/MANUAL.md ("Controls") and on the cheat sheet
 * (web/cheatsheet.html, made by tools/panel_map.py with the panel map and the tasks); knob_info, knob_turn and
 * select_turn below are where the knobs' meanings live, the button loop in app_frame the buttons'. Change those and
 * the two documents together.
 *
 * MIDI in (USB, TRS) plays the synth with MPE (per-note bend, slide, pressure) and goes into the history.
 * Part of the unity build (base/device/unity.c, base/host/plat_host.c), after the platform. */
#include "fastmath.h"
#include "chords.c"
#include "rec.c"
#include "upi.c"                         /* (0.18) UPI, Serpe's rhythm notation: the ARP's RHYTHM */
#include "arrange.c"                     /* (0.21) the suite's arranger in C (docs/ARRANGE.md) */
#include "intone.c"                      /* (0.22) adaptive intonation by chord context (docs/INTONATION.md): TUNING */
#include "arrtake.c"                     /* (0.21) a recording arranged for a section: RECORDINGS' SECTION, VERSION */
#include "synth.h"
#include "clp.h"
typedef char app_block_fits_synth[APP_BLOCK <= SYNTH_BLOCK ? 1 : -1];   /* synth_render's buffer holds a block */

#define HIST_WORDS (1u << 14)            /* 64 KiB of history: 16,384 events, however long they took to play (0.19: 128
                                          * KiB before; the other 64 for WINDCORE's horns, docs/VANE_PORT.md) */
#define TAKE_MAX ((1u << 15) + REC_PRE)  /* the longest take a slot holds: 0.18's whole history, so a take saved before
                                          * still loads (a saved one: in the flash, read in place) */
#define PHRASE_GAP_MS 3000u              /* REC tap: what followed the last silence this long */
#define SLEEP_MS 4000u                   /* the history sleeps: a longer pause is kept as this long */
#define ARP_NMODES 9u                    /* the ARP's modes (ARP_MODES) */
static uint32_t arp_nrhy(void);          /* (0.18: RHYTHM's list, below with the ARP) */
static void rhy_index(void);
#define HOLD_KEY 25u                     /* F#5, the last black key */

/* ---------------------------------------------------------------- settings --- */
#include "settings.h"
#include "loud.h"
#include "vcomp.h"                        /* LOUD: the output's compressor (GLO on SOUND, K3) */
typedef struct {                         /* (MVA9, 0.11-beta's: up to PHONES MAX) */
    uint32_t magic;
    uint8_t mode, tonic, scale;
    int8_t octave;
    uint8_t p[SP_N_SET];
    uint8_t type, style, bass, usb_full, voices, bank, play, slot;
    uint16_t sound;
    uint8_t quant, mpe_out, bend, page, phones;
} settings_11b_t;
typedef struct {                         /* (MVA8, a 0.11 build's: the same without PHONES MAX) */
    uint32_t magic;
    uint8_t mode, tonic, scale;
    int8_t octave;
    uint8_t p[SP_N_SET];
    uint8_t type, style, bass, usb_full, voices, bank, play, slot;
    uint16_t sound;
    uint8_t quant, mpe_out, bend, page;
} settings_11_t;
typedef struct {                         /* 0.10's record (MVA7): the same, YARD's first nine parameters only */
    uint32_t magic;
    uint8_t mode, tonic, scale;
    int8_t octave;
    uint8_t p[SP_N_10];
    uint8_t type, style, bass, usb_full, voices, bank, play, slot;
    uint16_t sound;
    uint8_t quant, mpe_out, bend, page;
} settings_10_t;
typedef struct {                         /* 0.9's record (MVA6): the same, YARD's first four parameters only */
    uint32_t magic;
    uint8_t mode, tonic, scale;
    int8_t octave;
    uint8_t p[SP_N_09];
    uint8_t type, style, bass, usb_full, voices, bank, play, slot;
    uint16_t sound;
    uint8_t quant, mpe_out, bend, page;
} settings_09_t;
static settings_t set;
static uint8_t set_dirty;

static void rhy_ways_defaults(void)      /* (0.18) the RHYTHM layer's ways, as they start */
{
    static const uint8_t D[4][4] = {{3, 8, 0, 0}, {5, 16, 0, 0}, {0, 1, 2, 0}, {1, 1, 3, 0}};   /* E(3,8), B(5,16), SOS, ..- */
    mvane_copy(set.rhy_par, D, sizeof D);
    set.rhy_mode = 0, set.rhy_mpad[0] = set.rhy_mpad[1] = set.rhy_mpad[2] = 0;
}
static void settings_defaults(void)
{
    static const uint8_t P[SP_N_SET] = {56, 60, 30, 24, 64, 0, 0, 0, 0, 0, 0, 0, 0};   /* (YARD SAW: SYNTH_SOUNDS' first) */
    uint32_t i;
    set.magic = SET_MAGIC;
    set.mode = 1;
    set.tonic = 0;
    set.scale = 1;                       /* MAJOR (CHORD_SCALES, bright to dark: LYDIAN first) */
    set.octave = 0;
    for (i = 0; i < SP_N_SET; i++)
        set.p[i] = P[i];
    set.onset = set.onset_lvl = 0;
    set.table = set.morph = set.mmod = set.tpad = 0;
    set.level = SYNTH_SOUNDS[0].p[SP_LEVEL];   /* (SAW's, as PRESETS gives it) */
    set.loud = 0;
    set.type = 0;
    set.style = CHORD_OPEN;
    set.bass = 1;
    set.usb_full = 1;
    set.voices = 5;
    set.bank = 1;
    set.type = CHORD_BANK + 1u;          /* M7 */
    set.sound = 0;
    set.quant = 1;                       /* BASIC: the roots the scale's degrees */
    set.mpe_out = 1;
    set.bend = 2;                        /* 48 */
    set.page = 0;
    set.phones = 20;
    set.spread = 0;
    set.pcs = (uint16_t)(0x8000u | 2741u);
    set.loop = 0;
    set.arp_mode = 0, set.arp_rate = 3, set.arp_gate = 50, set.arp_oct = 1, set.arp_bpm = 120;
    set.arp_vel = 0;
    set.arp_rot = 0, set.arp_ons = 0, set.spare[0] = set.spare[1] = 0;   /* (0.18) RHYTHM as written */
    set.rhy = 0, set.rhy_short = set.rhy_long = 0, set.rhy_prot = 0, set.rhy_pons = 0, set.rhy_pad = 0;
    set.rhy_steps = 0xADADu;             /* (STEPS starts as 0xDADA: K1 to K4 D A D A, K1 the lowest digit) */
    mvane_zero(set.rhy_user, sizeof set.rhy_user);
    rhy_ways_defaults();
    set.arr_sec = 0, set.tune = 0, set.arr_picks = 0;   /* (0.21) the arranger: untaught; (0.22) TUNING EQUAL */
    mvane_zero(set.arr_taste, sizeof set.arr_taste);
}

static void settings_load(void)
{
    uint32_t i, bad = 0;
    union {
        settings_t now;
        uint8_t v17[SETTINGS_17_SIZE];   /* (MVA:, 0.11 to 0.17: this record's first 52 bytes) */
        uint8_t v18a[SETTINGS_18A_SIZE];   /* (MVA;, an 0.18 build's: its first 56) */
        uint8_t v18b[SETTINGS_18B_SIZE];   /* (MVA<, an 0.18 build's: its first 512) */
        uint8_t v18[SETTINGS_18_SIZE];   /* (MVA=, 0.18's: its first 532) */
        uint8_t v19[SETTINGS_19_SIZE];   /* (MVA>, 0.19 and 0.20's: its first 536) */
        settings_11b_t v11b;
        settings_11_t v11;
        settings_10_t v10;
        settings_09_t old;
    } r;
    int n = plat_store_load(OBJ_SETTINGS, &r, sizeof r);
    if (n == (int)sizeof r.now && r.now.magic == SET_MAGIC)
        set = r.now;
    else if (n == (int)SETTINGS_19_SIZE && r.now.magic == SET_MAGIC_19) {   /* 0.19 and 0.20's: the arranger untaught */
        settings_defaults();
        mvane_copy(&set, r.v19, SETTINGS_19_SIZE);
        set.magic = SET_MAGIC;
    } else if (n == (int)SETTINGS_18_SIZE && r.now.magic == SET_MAGIC_18) {   /* 0.18's: TABLE, MORPH, MORPH BY 0 */
        settings_defaults();
        mvane_copy(&set, r.v18, SETTINGS_18_SIZE);
        set.magic = SET_MAGIC;
    } else if (n == (int)SETTINGS_18B_SIZE && r.now.magic == SET_MAGIC_18B) {   /* an 0.18 build's: the layer's ways new */
        settings_defaults();
        mvane_copy(&set, r.v18b, SETTINGS_18B_SIZE);
        set.magic = SET_MAGIC;
    } else if (n == (int)SETTINGS_18A_SIZE && r.now.magic == SET_MAGIC_18A) {   /* an 0.18 build's: no rhythms of yours */
        settings_defaults();
        mvane_copy(&set, r.v18a, SETTINGS_18A_SIZE);
        set.magic = SET_MAGIC, set.rhy = (uint8_t)(set.arp_latch >> 3);
    } else if (n == (int)SETTINGS_17_SIZE && r.now.magic == SET_MAGIC_17) {   /* 0.11 to 0.17's: ROTATE and ONSETS 0 */
        settings_defaults();
        mvane_copy(&set, r.v17, SETTINGS_17_SIZE);
        set.magic = SET_MAGIC, set.arp_rot = 0, set.arp_ons = 0, set.spare[0] = set.spare[1] = 0;
        set.rhy = (uint8_t)(set.arp_latch >> 3);
    } else if (n == (int)sizeof r.v11b && r.v11b.magic == SET_MAGIC_11B) {   /* 0.11-beta's: SPREAD 0 */
        settings_defaults();
        mvane_copy(&set, &r.v11b, sizeof r.v11b);
        set.magic = SET_MAGIC, set.spread = 0, set.pcs = 0, set.loop = 0;
        set.arp_vel = 0;
    } else if (n == (int)sizeof r.v11 && r.v11.magic == SET_MAGIC_11) {   /* a 0.11 build's: the same, PHONES 100% */
        settings_defaults();
        mvane_copy(&set, &r.v11, sizeof r.v11);
        set.magic = SET_MAGIC, set.phones = 20;
    }
    else if (n == (int)sizeof r.v10 && r.v10.magic == SET_MAGIC_10) {   /* 0.10's: moved on, the new four at 0 */
        settings_10_t o = r.v10;
        settings_defaults();
        set.mode = o.mode, set.tonic = o.tonic, set.scale = o.scale, set.octave = o.octave;
        for (i = 0; i < SP_N_10; i++)
            set.p[i] = o.p[i];
        set.type = o.type, set.style = o.style, set.bass = o.bass, set.usb_full = o.usb_full, set.voices = o.voices;
        set.bank = o.bank, set.play = o.play, set.slot = o.slot, set.sound = o.sound;
        set.quant = o.quant, set.mpe_out = o.mpe_out, set.bend = o.bend, set.page = o.page;
    }
    else if (n == (int)sizeof r.old && r.old.magic == SET_MAGIC_09) {   /* 0.9's: moved on, YARD's new ones as SAW's */
        settings_09_t o = r.old;
        settings_defaults();
        set.mode = o.mode, set.tonic = o.tonic, set.scale = o.scale, set.octave = o.octave;
        for (i = 0; i < SP_N_09; i++)
            set.p[i] = o.p[i];
        set.type = o.type, set.style = o.style, set.bass = o.bass, set.usb_full = o.usb_full, set.voices = o.voices;
        set.bank = o.bank, set.play = o.play, set.slot = o.slot, set.sound = o.sound;
        set.quant = o.quant, set.mpe_out = o.mpe_out, set.bend = o.bend, set.page = o.page;
    } else
        bad = 1;
    for (i = 0; i < SP_N_SET; i++)
        bad |= set.p[i] > 127u;
    bad |= set.onset > 127u || set.onset_lvl > 127u || set.level > 127u || set.table > 127u || set.morph > 127u
           || set.mmod > 127u || (set.loud & 3u) >= LOUD_STEPS
           || (set.loud >> 2) >= VCOMP_STEPS;
    if (bad || set.mode > 1u || set.tonic > 11u || set.scale >= CHORD_NSCALES + 16u || set.octave < -2 || set.octave > 2
        || set.type >= CHORD_NTYPES || set.style >= CHORD_STYLES || set.bass > 1u || set.usb_full > 1u
        || set.voices < 3u || set.voices > CHORD_MAX || set.bank > 1u || set.play > 3u || set.quant > 2u
        || set.mpe_out > 1u || set.bend > 4u || set.page > 1u || set.phones < 2u || set.phones > 20u || set.spread > 127u
        || set.loop > 1u || (set.pcs && (set.pcs & 0x7000u) != 0u))
        settings_defaults();
    if (set.arp_bpm < 40u || set.arp_bpm > 240u || set.arp_mode >= ARP_NMODES || set.arp_rate > 5u || set.arp_gate < 5u
        || set.arp_gate > 100u || set.arp_oct < 1u || set.arp_oct > 4u)   /* (before the ARP: its defaults) */
        set.arp_mode = 0, set.arp_rate = 3, set.arp_gate = 50, set.arp_oct = 1, set.arp_bpm = 120;
    if ((set.arp_latch >> 1 & 3u) > 2u)  /* (bit 0 LATCH; bits 1-2, 0.17.1: SOURCE, 0..2) */
        set.arp_latch = 0;
    if (set.tune > 3u)                   /* (0.22) TUNING: EQUAL and the three just ones */
        set.tune = 0;
    set.arp_latch &= 7u;                 /* (bits 3-7: RHYTHM before MVA<, moved to set.rhy above) */
    if (set.arp_rot >= UPI_MAX || set.arp_ons > UPI_MAX)   /* (0.18) ROTATE and ONSETS: within a pattern's 64 steps */
        set.arp_rot = 0, set.arp_ons = 0;
    if (set.rhy_short > UPI_MAX || set.rhy_long > UPI_MAX || set.rhy_pons > UPI_MAX || set.rhy_prot > 63
        || set.rhy_prot < -63)
        set.rhy_short = set.rhy_long = 0, set.rhy_prot = 0, set.rhy_pons = 0;
    if (set.rhy_mode > 4u || !set.rhy_par[0][1] || set.rhy_par[0][1] > UPI_MAX || set.rhy_par[0][0] > set.rhy_par[0][1]
        || !set.rhy_par[1][1] || set.rhy_par[1][1] > UPI_MAX || set.rhy_par[1][0] > set.rhy_par[1][1]
        || set.rhy_par[2][1] < 1u || set.rhy_par[2][1] > 8u || set.rhy_par[2][2] < 1u || set.rhy_par[2][2] > 8u
        || set.rhy_par[3][0] > 6u || set.rhy_par[3][1] > 6u || set.rhy_par[3][2] > 6u || set.rhy_par[3][3] > 6u)
        rhy_ways_defaults();             /* (0.18) the layer's ways: as they start */
    rhy_index();                         /* (your rhythms: which slots hold one) */
    if (set.rhy >= arp_nrhy())
        set.rhy = 0;
    if (set.arr_sec > 3u)                /* (0.21) the arranger's section */
        set.arr_sec = 0;
    if (!(set.pcs & 0x8000u)) {          /* (before 0.12: the named scale's set, in 0.11's list) */
        static const uint16_t OLD[8] = {2741, 1453, 1709, 2477, 661, 1723, 1267, 2925};
        set.pcs = (uint16_t)(0x8000u | OLD[set.scale % 8u]);
    }
}

static void text_cat(char *d, const char *s);
static void int_text(int32_t v, char *b);
/* the scale: its pitch-class set, the tonic always in; its number as set (an even one: the tonic added) */
static uint16_t scale_mask(void) { return (uint16_t)((set.pcs & 0xFFFu) | 1u); }
static uint32_t scale_num(void) { return set.pcs & 0xFFFu; }
/* The scales SCALE and SELECT step through: the named ones (CHORD_SCALES, bright to dark), then the user's own (up
 * to US_N, in the bank: SAVE on SEL's SCALE layer keeps the number set; the page names them); scale_list_n of them */
#define US_N 16u
static uint16_t us_pcs[US_N];
static char us_name[US_N][13];           /* "" : shown as its number */
static uint8_t us_slot[US_N], nus;
static uint32_t scale_list_n(void) { return CHORD_NSCALES + nus; }
static uint32_t scale_list_num(uint32_t i)
{
    return i < CHORD_NSCALES ? CHORD_SCALES[i].mask : us_pcs[(i - CHORD_NSCALES) % US_N];
}
/* the list's scale with this set, or -1 */
static int32_t scale_named(void)
{
    uint32_t i;
    for (i = 0; i < scale_list_n(); i++)
        if ((scale_list_num(i) | 1u) == scale_mask() && (i < CHORD_NSCALES || us_name[i - CHORD_NSCALES][0]))
            return (int32_t)i;
    return -1;
}
static int32_t scale_listed(void)        /* in the list at all (a user's without a name too), or -1 */
{
    uint32_t i;
    for (i = 0; i < scale_list_n(); i++)
        if ((scale_list_num(i) | 1u) == scale_mask())
            return (int32_t)i;
    return -1;
}
static const char *scale_list_name(uint32_t i)   /* "" for a user's without a name */
{
    return i < CHORD_NSCALES ? CHORD_SCALES[i].name : us_name[(i - CHORD_NSCALES) % US_N];
}
#include "scale_names.h"
/* its name: the list's (the user's own name first), else a known one (tools/scale_names.py), else 0 */
static const char *scale_name_of(void)
{
    int32_t n = scale_named();
    uint32_t i;
    if (n >= 0)
        return scale_list_name((uint32_t)n);
    for (i = 0; i < SCALE_NNAMES; i++)
        if ((SCALE_NAMES[i].pcs | 1u) == scale_mask())
            return SCALE_NAMES[i].name;
    return 0;
}
/* its name, or its number: "MAJOR", "PCS 1365" */
static void scale_text(char *out)
{
    const char *nm = scale_name_of();
    out[0] = 0;
    if (nm)
        text_cat(out, nm);
    else {
        text_cat(out, "PCS ");
        int_text((int32_t)scale_num(), out + 4);
    }
}
static void scale_step(int32_t d)        /* SCALE, SELECT on SCALE: the list's next or previous */
{
    uint32_t n = scale_list_n();
    int32_t at = scale_listed();
    if (at < 0)                          /* (a number not in the list: from the one last stepped to) */
        at = d > 0 ? (int32_t)set.scale - 1 : (int32_t)set.scale + 1;
    set.scale = (uint8_t)((((at + d) % (int32_t)n) + (int32_t)n) % (int32_t)n);
    set.pcs = (uint16_t)(0x8000u | scale_list_num(set.scale));
}
static void scale_set(uint32_t num)      /* a new number: the named one it is, if any, for SCALE's steps */
{
    int32_t n;
    set.pcs = (uint16_t)(0x8000u | (num > 4095u ? 4095u : num));
    n = scale_listed();
    if (n >= 0)
        set.scale = (uint8_t)n;
}

/* YARD's sounds on PRESETS: its nine (synth.c SYNTH_SOUNDS), then the user's (0.10): a bank of YB_N in the store
 * (OBJ_YARD), a file for the computer (yard.ysb: tools/yard.py sounds, the page), each saved on the panel with FX held
 * and SAVE. The bank: "MVYB", version 1, its size; then YB_N sounds of 32 bytes: a name (12, NUL-padded), flags (bit 0
 * used, bit 1 mono), the parameters (synth.h's SP_*, 0..127: nine in version 1, nineteen by 0.19), zeros */
#define YB_MAGIC 0x4259564Du             /* "MVYB" */
#define FL_N 112u                        /* (0.17.1: tuning factory sounds' levels made a copy of each, six of
                                          * CZ STRING) the factory sounds with a level of the user's own */
#define YB_FAV 4u                        /* (0.17: "a way to identify favourites") a sound's flag, YARD's and Clipper's:
                                          * listed first in PRESETS, in FAVOURITES, as well as in its family */
#define YB_N 32u
typedef struct {
    char name[12];
    uint8_t flags;                       /* 1 used, 2 mono, 4 a favourite (0.17) */
    uint8_t p[SP_N];                     /* (0.19: SP_N 19, the 32 bytes exactly; before, zeros after: TABLE MORPH
                                          * MORPH BY 0 in a bank from before) */
} yb_sound_t;
/* (0.11) the user's Clipper sounds, after YARD's in the same bank (version 2; version 1 had YARD's only): each a
 * name, flags (bit 0 used), the factory sound it starts from (its engine and preset), the reverb's model (-1: as
 * it is), and up to CLP_OV_MAX changed parameters (Clipper's P_* and a value, little-endian) */
#define CB_MAGIC 0x4243564Du             /* "MVCB" */
typedef struct {
    char name[12];
    uint8_t flags, engine, preset;       /* (flags: 1 used, 4 a favourite, 0.17) */
    int8_t rtype;
    uint8_t n, pad[3];
    struct {
        uint8_t id, lo, hi;
    } ch[CLP_OV_MAX];
    uint8_t pad2[2];
} cb_sound_t;
typedef struct {
    uint32_t magic;
    uint8_t version, n, pad[2];
    yb_sound_t s[YB_N];
    uint32_t cmagic;                     /* (version 2) */
    uint8_t cn, cpad[3];
    cb_sound_t c[YB_N];
    uint32_t smagic;                     /* (version 3, 0.12) the user's scales */
    uint8_t sn, spad[3];
    struct {
        char name[12];                   /* "": shown as its number */
        uint16_t pcs;                    /* 0x8000 | the number: used */
        uint8_t pad[2];
    } sc[US_N];
    uint32_t hmagic;                     /* (version 4, 0.17) "MVHB": the house effects, under every Clipper sound */
    uint8_t hon;                         /* 1: on */
    int8_t hrtype;                       /* the reverb's model (-1: as each sound has it) */
    uint8_t hv[5];                       /* DRIVE CHORUS DELAY REVERB SPACE, 0..127 (0xFF: as each sound has it) */
    uint8_t hpad[5];
    uint32_t lmagic;                     /* (version 5, 0.17.1) "MVLB": the user's levels of factory sounds */
    uint8_t ln, lpad[3];
    uint8_t fl[FL_N][3];                 /* each: engine (255: YARD's), preset (YARD's: its place), level (int8, half dB
                                          * over its measured one; 0: an empty entry) */
} yard_bank_t;
#define SB_MAGIC 0x4253564Du             /* "MVSB" */
#define HB_MAGIC 0x4248564Du             /* "MVHB" (0.17: the house effects) */
#define LB_MAGIC 0x424C564Du             /* "MVLB" (0.17.1: the user's levels of factory sounds) */
#define YB_V1_SIZE (8u + 32u * YB_N)
#define YB_V2_SIZE (YB_V1_SIZE + 8u + 64u * YB_N)
#define YB_V3_SIZE (YB_V2_SIZE + 8u + 16u * US_N)
#define YB_V4_SIZE (YB_V3_SIZE + 16u)
typedef char yb_bank_size[sizeof(yard_bank_t) == YB_V4_SIZE + 8u + 3u * FL_N && sizeof(yard_bank_t) <= PLAT_STORE_MAX ? 1 : -1];
typedef char cb_sound_is_64[sizeof(cb_sound_t) == 64u ? 1 : -1];
typedef char yb_sound_is_32[sizeof(yb_sound_t) == 32u ? 1 : -1];
static yard_bank_t ybank;
static synth_sound_t yuser[YB_N];        /* the used ones, in slot order, as PRESETS lists them */
static char yuser_name[YB_N][13];
static uint8_t yuser_slot[YB_N], nyuser, yuser_fav[YB_N];
static void yard_bank_index(void)
{
    uint32_t i, k;
    nyuser = 0;
    for (i = 0; i < YB_N; i++) {
        yb_sound_t *b = &ybank.s[i];
        if (!(b->flags & 1u))
            continue;
        for (k = 0; k < 12u; k++)
            yuser_name[nyuser][k] = b->name[k] >= ' ' && b->name[k] <= '~' ? b->name[k] : (b->name[k] ? '?' : 0);
        yuser_name[nyuser][12] = 0;
        if (!yuser_name[nyuser][0])
            yuser_name[nyuser][0] = 'U', yuser_name[nyuser][1] = (char)('1' + i % 9u), yuser_name[nyuser][2] = 0;
        yuser[nyuser].name = yuser_name[nyuser];
        yuser[nyuser].mono = (uint8_t)((b->flags >> 1) & 1u);
        yuser_fav[nyuser] = (uint8_t)(b->flags & YB_FAV ? 1u : 0u);
        for (k = 0; k < SP_N; k++)
            yuser[nyuser].p[k] = b->p[k] > 127u ? 127u : b->p[k];
        yuser_slot[nyuser++] = (uint8_t)i;
    }
}
/* the user's Clipper sounds in PRESETS's order: each one's place in the bank and its factory sound's in clp's list
 * (one whose sound is not in this build is left out) */
static uint8_t cuser_slot[YB_N], ncuser, cuser_fav[YB_N];
static uint16_t cuser_base[YB_N];
static char cuser_name[YB_N][13];
static void clp_bank_index(void)
{
    uint32_t i, k;
    ncuser = 0;
    for (i = 0; i < YB_N; i++) {
        cb_sound_t *b = &ybank.c[i];
        uint32_t at = clp_sound_of_key((uint32_t)b->engine << 8 | b->preset);
        if (!(b->flags & 1u) || at >= clp_sounds())
            continue;
        for (k = 0; k < 12u; k++)
            cuser_name[ncuser][k] = b->name[k] >= ' ' && b->name[k] <= '~' ? b->name[k] : (b->name[k] ? '?' : 0);
        cuser_name[ncuser][12] = 0;
        if (!cuser_name[ncuser][0])
            cuser_name[ncuser][0] = 'C', cuser_name[ncuser][1] = (char)('1' + i % 9u), cuser_name[ncuser][2] = 0;
        if (b->n > CLP_OV_MAX)
            b->n = CLP_OV_MAX;
        cuser_base[ncuser] = (uint16_t)at;
        cuser_fav[ncuser] = (uint8_t)(b->flags & YB_FAV ? 1u : 0u);
        cuser_slot[ncuser++] = (uint8_t)i;
    }
}
static void yard_bank_load(void)
{
    int n = plat_store_load(OBJ_YARD, &ybank, sizeof ybank);
    if (n == (int)YB_V1_SIZE && ybank.magic == YB_MAGIC && ybank.version == 1u)   /* 0.10's: YARD's only */
        mvane_zero(&ybank.cmagic, sizeof ybank - YB_V1_SIZE);
    else if (n == (int)YB_V2_SIZE && ybank.magic == YB_MAGIC && ybank.version == 2u && ybank.cmagic == CB_MAGIC)
        mvane_zero(&ybank.smagic, sizeof ybank - YB_V2_SIZE);   /* 0.11's: no scales */
    else if (n == (int)YB_V3_SIZE && ybank.magic == YB_MAGIC && ybank.version == 3u && ybank.cmagic == CB_MAGIC
             && ybank.smagic == SB_MAGIC)
        mvane_zero(&ybank.hmagic, sizeof ybank - YB_V3_SIZE);   /* 0.12 to 0.16's: no house effects */
    else if (n == (int)YB_V4_SIZE && ybank.magic == YB_MAGIC && ybank.version == 4u && ybank.cmagic == CB_MAGIC
             && ybank.smagic == SB_MAGIC && ybank.hmagic == HB_MAGIC)
        mvane_zero(&ybank.lmagic, sizeof ybank - YB_V4_SIZE);   /* 0.17's: no levels of factory sounds */
    else if (n != (int)sizeof ybank || ybank.magic != YB_MAGIC || ybank.version != 5u || ybank.cmagic != CB_MAGIC
             || ybank.smagic != SB_MAGIC || ybank.hmagic != HB_MAGIC || ybank.lmagic != LB_MAGIC)
        mvane_zero(&ybank, sizeof ybank);
    if (ybank.hmagic != HB_MAGIC) {      /* (none yet: off, every value as each sound has it) */
        uint32_t k;
        ybank.hon = 0, ybank.hrtype = -1;
        for (k = 0; k < sizeof ybank.hv; k++)
            ybank.hv[k] = 0xFFu;
    }
    ybank.magic = YB_MAGIC, ybank.version = 5, ybank.n = YB_N;
    ybank.hmagic = HB_MAGIC;
    ybank.lmagic = LB_MAGIC, ybank.ln = FL_N;
    ybank.cmagic = CB_MAGIC, ybank.cn = YB_N;
    ybank.smagic = SB_MAGIC, ybank.sn = US_N;
    {                                    /* the user's scales, in slot order */
        uint32_t i, k;
        nus = 0;
        for (i = 0; i < US_N; i++)
            if (ybank.sc[i].pcs & 0x8000u) {
                for (k = 0; k < 12u; k++) {
                    char c = ybank.sc[i].name[k];
                    us_name[nus][k] = c >= ' ' && c <= '~' ? c : (c ? '?' : 0);
                }
                us_name[nus][12] = 0;
                us_pcs[nus] = (uint16_t)(ybank.sc[i].pcs & 0xFFFu);
                us_slot[nus++] = (uint8_t)i;
            }
    }
    yard_bank_index();
    clp_bank_index();
    clp_house(ybank.hon, ybank.hv, ybank.hrtype);
}
/* PRESETS's list (0.10, the maintainer 2026-11-22): the families CHORDS EZ, LEADS EZ, HITS EZ, CHORDS HRD, LEADS HRD, HITS HRD,
 * OTHER (clp.h), each YARD's own sounds first, then the user's, then Clipper's. An entry: PL_YARD | YARD's own,
 * PL_USER | the user's (its place in yuser), PL_CLP | Clipper's (its place in clp's list); set.sound its place here */
#define PL_YARD 0x0000u
#define PL_USER 0x4000u
#define PL_CLP 0x8000u
#define PL_CUSER 0xC000u                 /* the user's Clipper sounds (their place in cuser_*) */
#define PL_KIND 0xC000u
#define PL_MAX (SYNTH_NSOUNDS_MAX + 2u * YB_N + 512u)
#define SYNTH_NSOUNDS_MAX 32u
static uint16_t plist[PL_MAX];
static uint8_t pfam[PL_MAX];
static uint32_t plist_n;
#define FAM_FAV 7u                       /* (0.17) FAVOURITES: the user's sounds marked so, before every family */
#define FAM_WIND 8u                      /* (0.19) WINDCORE: its sounds, a family of their own after the EZ ones */
#define FAM_CLAIR 9u                     /* (0.22) CLAIR: the electric piano's, after WINDCORE's */
static uint32_t yard_fam(const synth_sound_t *y)   /* YARD's: mono a lead, PLUCK up a hit, else chords (all EZ);
                                                    * WINDCORE's, its own */
{
    if (SYNTH_WIND(y->p))
        return FAM_WIND;
    if (SYNTH_CLAIR(y->p))
        return FAM_CLAIR;
    return y->mono ? 1u : y->p[SP_PLUCK] >= 64u ? 2u : 0u;
}
static const char *fam_name(uint32_t f)
{
    return f == FAM_FAV ? "FAVOURITES" : f == FAM_WIND ? "WINDCORE" : f == FAM_CLAIR ? "CLAIR" : clp_family_name(f);
}
static void plist_build(void)
{
    static const uint8_t ORDER[9] = {0, 1, 2, FAM_WIND, FAM_CLAIR, 3, 4, 5, 6};   /* (the families as PRESETS lists them) */
    uint32_t f, o, i, n = 0;
    for (i = 0; i < nyuser && n < PL_MAX; i++)   /* (each also in its own family, below) */
        if (yuser_fav[i])
            pfam[n] = FAM_FAV, plist[n++] = (uint16_t)(PL_USER | i);
    for (i = 0; i < ncuser && n < PL_MAX; i++)
        if (cuser_fav[i])
            pfam[n] = FAM_FAV, plist[n++] = (uint16_t)(PL_CUSER | i);
    for (o = 0; o < 9u; o++) {
        f = ORDER[o];
        for (i = 0; i < SYNTH_NSOUNDS && n < PL_MAX; i++)
            if (yard_fam(&SYNTH_SOUNDS[i]) == f)
                pfam[n] = (uint8_t)f, plist[n++] = (uint16_t)(PL_YARD | i);
        for (i = 0; i < nyuser && n < PL_MAX; i++)
            if (yard_fam(&yuser[i]) == f)
                pfam[n] = (uint8_t)f, plist[n++] = (uint16_t)(PL_USER | i);
        for (i = 0; i < ncuser && n < PL_MAX; i++)   /* (in the family of the sound each starts from) */
            if (clp_sound_family(cuser_base[i]) == f)
                pfam[n] = (uint8_t)f, plist[n++] = (uint16_t)(PL_CUSER | i);
        for (i = 0; i < clp_sounds() && n < PL_MAX; i++)
            if (clp_sound_family(i) == f)
                pfam[n] = (uint8_t)f, plist[n++] = (uint16_t)(PL_CLP | i);
    }
    plist_n = n;
}
static uint32_t plist_find(uint16_t code)       /* its place, or 0 (the first: SAW) */
{
    uint32_t i;
    for (i = 0; i < plist_n && plist[i] != code; i++)
        ;
    return i < plist_n ? i : 0u;
}
static uint16_t pl_now(void) { return set.sound < plist_n ? plist[set.sound] : (uint16_t)PL_YARD; }
static int cuser_on(void) { return (pl_now() & PL_KIND) == PL_CUSER; }    /* a user's Clipper sound */
static int clp_on(void) { return (pl_now() & PL_KIND) == PL_CLP || cuser_on(); }   /* a Clipper sound plays */
static uint32_t clp_at(void)             /* .. its (factory sound's) index in clp's list */
{
    return cuser_on() ? cuser_base[(pl_now() & 0x0FFFu) % YB_N] : pl_now() & 0x0FFFu;
}
static int user_on(void) { return (pl_now() & PL_KIND) == PL_USER; }      /* a user's YARD sound */
static const synth_sound_t *ycur(void)          /* the YARD sound playing (a Clipper one: SAW's) */
{
    uint16_t c = pl_now();
    return (c & PL_KIND) == PL_USER ? &yuser[(c & 0x0FFFu) % YB_N]
                                    : &SYNTH_SOUNDS[(c & PL_KIND) == PL_YARD ? (c & 0x0FFFu) % SYNTH_NSOUNDS : 0u];
}
#define YARD_NOW (*ycur())

/* (0.17.1) the user's level of a factory sound: key engine << 8 | preset (YARD's: 0xFF00 | its place); half dB over
 * its measured level, 0 none */
static uint32_t fac_key(void)            /* the factory sound playing's key, 0xFFFF: not a factory sound */
{
    uint16_t c = pl_now();
    return (c & PL_KIND) == PL_CLP ? clp_sound_key(c & 0x0FFFu) & 0xFFFFu
           : (c & PL_KIND) == PL_YARD ? 0xFF00u | ((c & 0x0FFFu) % SYNTH_NSOUNDS) : 0xFFFFu;
}
static int32_t fac_level(uint32_t key)
{
    uint32_t i;
    for (i = 0; i < FL_N && key != 0xFFFFu; i++)
        if (ybank.fl[i][2] && ybank.fl[i][0] == (key >> 8) && ybank.fl[i][1] == (key & 0xFFu))
            return (int8_t)ybank.fl[i][2];
    return 0;
}
static void rt_flash(void);
static int fac_level_put(uint32_t key, int32_t hd)   /* kept in the bank (saved); 0 dB removes it; 0, or -1 full or
                                                     * not saved */
{
    uint32_t i, at = FL_N;
    for (i = 0; i < FL_N; i++)
        if (ybank.fl[i][2] && ybank.fl[i][0] == (key >> 8) && ybank.fl[i][1] == (key & 0xFFu))
            at = i;
    for (i = 0; i < FL_N && at == FL_N && hd; i++)
        if (!ybank.fl[i][2])
            at = i;
    if (at == FL_N)
        return hd ? -1 : 0;
    ybank.fl[at][0] = (uint8_t)(key >> 8);
    ybank.fl[at][1] = (uint8_t)key;
    ybank.fl[at][2] = (uint8_t)(int8_t)hd;
    rt_flash();
    return plat_store_save(OBJ_YARD, &ybank, sizeof ybank) ? -1 : 0;
}

/* the sound as stored to its place in the list (after clp_init), and back (to store): 0x8000 | Clipper's key;
 * 0x4000 | YARD's own; 0x4100 | a user sound's slot */
static void sound_from_store(void)
{
    uint32_t key, i, v = set.sound;
    uint16_t code = PL_YARD;
    if (v < 0x4000u && v) {              /* before 0.10: 1.. a Clipper sound, its place in the order as made */
        key = clp_sound_old_key(v - 1u);
        i = clp_sound_of_key(key);
        code = (uint16_t)(i < clp_sounds() ? PL_CLP | i : PL_YARD);
    } else if (v & 0x8000u) {            /* 0.10: 0x8000 | its key */
        i = clp_sound_of_key(v & 0x7FFFu);
        code = (uint16_t)(i < clp_sounds() ? PL_CLP | i : PL_YARD);
    } else if ((v & 0xFF00u) == 0x4200u) {   /* a user's Clipper sound, by its slot (gone: SAW) */
        for (i = 0; i < ncuser && cuser_slot[i] != (v & 0xFFu); i++)
            ;
        code = (uint16_t)(i < ncuser ? PL_CUSER | i : PL_YARD);
    } else if ((v & 0xFF00u) == 0x4100u) {   /* a user sound, by its slot (gone: SAW) */
        for (i = 0; i < nyuser && yuser_slot[i] != (v & 0xFFu); i++)
            ;
        code = (uint16_t)(i < nyuser ? PL_USER | i : PL_YARD);
    } else                               /* 0 (the saw), or 0x4000 | a YARD sound */
        code = (uint16_t)(PL_YARD | ((v & 0x3FFFu) < SYNTH_NSOUNDS ? v & 0x3FFFu : 0u));
    set.sound = (uint16_t)plist_find(code);
}
static uint16_t sound_to_store(void)
{
    uint16_t c = pl_now();
    if ((c & PL_KIND) == PL_CUSER)
        return (uint16_t)(0x4200u | cuser_slot[(c & 0x0FFFu) % YB_N]);
    if ((c & PL_KIND) == PL_CLP)
        return (uint16_t)(0x8000u | (clp_sound_key(c & 0x0FFFu) & 0x7FFFu));
    if ((c & PL_KIND) == PL_USER)
        return (uint16_t)(0x4100u | yuser_slot[(c & 0x0FFFu) % YB_N]);
    return (uint16_t)(0x4000u | (c & 0x0FFFu));
}

/* ------------------------------------------------------------- the render --- */
/* MASTER's curve times PHONES MAX (app.h APP_GAIN: the audio interrupt's) */
static volatile uint32_t phones_q12 = 4096u;
uint32_t app_gain(uint32_t pos) { return ((pos * pos) >> 12) * phones_q12 >> 12; }
static void phones_apply(void) { phones_q12 = set.phones * 4096u / 20u; }

/* the main loop sends the render its events through a single-producer, single-consumer queue. When it is full
 * (the render held up: a flash write, a burst of controllers) an event is lost and counted; once the render has caught
 * up, sq_recover silences the engine and plays again what should sound, from what the queue last carried per channel
 * (sq_on, sq_vel, sq_bend, sq_press, sq_cc). Status 0 in the queue is that silence (no MIDI status is 0). */
#define SQ_N 256u
static volatile uint32_t sq[SQ_N];
static volatile uint32_t sq_w, sq_r;
static uint32_t sq_lost, sq_lost_seen, sq_recoveries;
static uint32_t sq_on[16][4];            /* notes on, per channel, as the queue carried them */
static uint8_t sq_vel[16], sq_press[16], sq_cc[16][5];
static uint16_t sq_bend[16];
static const uint8_t SQ_CCS[5] = {1, 2, 11, 64, 74};   /* the controllers recovery sends again: modulation, breath,
                                                        * expression, sustain, slide */
static void sq_forget(void)
{
    uint32_t c, k;
    for (c = 0; c < 16u; c++) {
        for (k = 0; k < 4u; k++)
            sq_on[c][k] = 0;
        sq_vel[c] = 100, sq_press[c] = 0, sq_bend[c] = 0x2000u;
        for (k = 0; k < 5u; k++)
            sq_cc[c][k] = SQ_CCS[k] == 11u ? 127u : 0u;
    }
}
static void sq_note(uint32_t st, uint32_t d1, uint32_t d2)   /* what sounds, by what was sent */
{
    uint32_t kind = st & 0xF0u, ch = st & 0x0Fu, k;
    if (kind == 0x90u && d2)
        sq_on[ch][d1 >> 5] |= 1u << (d1 & 31u), sq_vel[ch] = (uint8_t)d2;
    else if (kind == 0x80u || kind == 0x90u)
        sq_on[ch][d1 >> 5] &= ~(1u << (d1 & 31u));
    else if (kind == 0xE0u)
        sq_bend[ch] = (uint16_t)(d1 | d2 << 7);
    else if (kind == 0xD0u)
        sq_press[ch] = (uint8_t)d1;
    else if (kind == 0xB0u) {
        if (d1 == 123u || d1 == 120u) {
            for (k = 0; k < 4u; k++)
                sq_on[ch][k] = 0;
        }
        for (k = 0; k < 5u; k++)
            if (SQ_CCS[k] == d1)
                sq_cc[ch][k] = (uint8_t)d2;
    }
}
static void sq_put(uint32_t st, uint32_t d1, uint32_t d2)
{
    uint32_t w = sq_w;
    sq[w & (SQ_N - 1u)] = st << 16 | d1 << 8 | d2;
    sq_w = w + 1u;
}
static void synth_send(uint32_t st, uint32_t d1, uint32_t d2)
{
    sq_note(st, d1, d2);                 /* (kept whether or not it fits: recovery plays the intended state) */
    if (sq_w - sq_r >= SQ_N) {
        sq_lost++;
        return;
    }
    sq_put(st, d1, d2);
}
static void sq_recover(void)             /* main loop: after a loss, once the queue is empty */
{
    uint32_t c, k, b;
    if (sq_lost == sq_lost_seen || sq_r != sq_w)
        return;
    sq_lost_seen = sq_lost;
    sq_recoveries++;
    sq_put(0, 0, 0);                     /* the engine silenced, then the state again, the notes last */
    for (c = 0; c < 16u; c++) {
        sq_put(0xE0u | c, sq_bend[c] & 0x7Fu, sq_bend[c] >> 7);
        sq_put(0xD0u | c, sq_press[c], 0);
        for (k = 0; k < 5u; k++)
            sq_put(0xB0u | c, SQ_CCS[k], sq_cc[c][k]);
    }                                    /* 1 + 16 * 7 = 113 events; the notes after them, while they fit */
    for (c = 0; c < 16u; c++)
        for (k = 0; k < 4u; k++)
            for (b = 0; b < 32u; b++)
                if (sq_on[c][k] >> b & 1u && sq_w - sq_r < SQ_N)
                    sq_put(0x90u | c, k * 32u + b, sq_vel[c] ? sq_vel[c] : 100u);
}

/* the engine the render plays: 0 mvane yard's synth (synth.c), 1 Clipper's (clp.c); a change silences the other first */
static volatile uint8_t eng_want, eng_now;
/* the render's own timing (0.10, the maintainer 2026-11-22: xruns that seem to come with a change of sound): each block's time
 * against its budget; the worst since the latest change of sound past its first second (rt_pk), the worst in that
 * first second (rt_sw), in % of the budget. The main loop marks the change (rt_mark) */
static volatile uint32_t rt_pk, rt_sw, rt_blocks, rt_mark_at;
static volatile uint8_t rt_marked;
static uint32_t rt_sw_ms, rt_fl_ms, xr_prev, xr_sw, xr_fl;   /* (main loop) the latest change of sound, the latest
                                                               * flash write; the xruns within a second of each */
static uint8_t rt_fl_seen;
static void rt_mark(void) { rt_marked = 1, rt_sw_ms = plat_ms(); }
static void rt_flash(void) { rt_fl_ms = plat_ms(), rt_fl_seen = 1; }   /* a flash write: the audio stops for each
                                                                         * sector erased (fm1-base) */
static void xr_watch(void)               /* main loop: the xruns that came within a second of a change of sound, or of a
                                          * flash write (SAVE, a file from the computer) */
{
    uint32_t x = plat_xruns(), now = plat_ms();
    if (x != xr_prev) {
        if (rt_fl_seen && now - rt_fl_ms < 1000u)
            xr_fl += x - xr_prev;
        else if (now - rt_sw_ms < 1000u)
            xr_sw += x - xr_prev;
        xr_prev = x;
    }
}
static void app_render_(int32_t *lr, uint32_t n, uint32_t master_q12);
#ifdef PLAT_HOST
/* (0.22, host checks) the output's sharpest corner since clickreset: the largest second difference of the left channel
 * (|x[i] - 2 x[i-1] + x[i-2]|, the output's units): a click is a corner far sharper than the sound around it (expect
 * click) */
static int32_t ck_x1, ck_x2;
static uint32_t ck_max;
static void click_meter(const int32_t *lr, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        int32_t x = lr[2u * i], d = x - 2 * ck_x1 + ck_x2;
        uint32_t a = (uint32_t)(d < 0 ? -d : d);
        if (a > ck_max)
            ck_max = a;
        ck_x2 = ck_x1, ck_x1 = x;
    }
}
#endif
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t t0 = plat_ticks24(), us, pct, budget = n * 1000000u / 44100u;
    app_render_(lr, n, master_q12);
#ifdef PLAT_HOST
    click_meter(lr, n);
#endif
    us = (plat_ticks24() - t0) / PLAT_TICKS_PER_US;
    pct = budget ? us * 100u / budget : 0u;
    if (rt_marked) {                     /* a change of sound: both start over */
        rt_marked = 0;
        rt_mark_at = rt_blocks;
        rt_pk = rt_sw = 0;
    }
    if (rt_blocks - rt_mark_at < 172u) { /* (172 blocks: a second) */
        if (pct > rt_sw)
            rt_sw = pct;
    } else if (pct > rt_pk)
        rt_pk = pct;
    rt_blocks++;
}
static void app_render_(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    if (eng_want != eng_now) {
        synth_panic();
        clp_panic();
        eng_now = eng_want;
    }
    while (sq_r != sq_w) {
        uint32_t w = sq[sq_r & (SQ_N - 1u)];
        if (!(w >> 16)) {                /* recovery's silence */
            if (eng_now)
                clp_panic();
            else
                synth_panic();
        } else if (eng_now)
            clp_event(w >> 16, (w >> 8) & 0xFFu, w & 0xFFu);
        else
            synth_event(w >> 16, (w >> 8) & 0xFFu, w & 0xFFu);
        sq_r = sq_r + 1u;
    }
    if (eng_now)
        clp_render(lr, n, master_q12);
    else {
        synth_render(lr, n, master_q12);
        clp_fx_side(lr, n);              /* (0.20) the house effects, YARD's and WINDCORE's sounds too */
    }
    {
        static vcomp_t vc;               /* (0.17.2) POLY COMP: the engine's held notes, then LOUD on what it gives */
        static loud_t loud;              /* (LOUD: after both engines, the same for either) */
        vcomp_block(&vc, lr, n, set.loud >> 2, eng_now ? clp_voices() : synth_voices(),
                    eng_now ? clp_voices_active() : synth_voices_active(), 44100.0f);
        loud_block(&loud, lr, n, set.loud & 3u, 44100.0f);
    }
}

void app_panic(void) { synth_panic(); clp_panic(); }

static void yard_mode(void)              /* YARD's mono: PLAY's MONO, or the sound's own */
{
    synth_mode((set.play & 1u) | YARD_NOW.mono, set.play >> 1);
}
static void sound_apply(void)            /* the sound setting to the engines (main loop) */
{
    if (set.sound >= plist_n)
        set.sound = 0;
    if (cuser_on()) {                    /* a user's Clipper sound: the factory sound, its changes over it */
        const cb_sound_t *b = &ybank.c[cuser_slot[(pl_now() & 0x0FFFu) % YB_N]];
        uint8_t id[CLP_OV_MAX];
        int16_t v[CLP_OV_MAX];
        uint32_t k;
        for (k = 0; k < b->n && k < CLP_OV_MAX; k++)
            id[k] = b->ch[k].id, v[k] = (int16_t)(b->ch[k].lo | b->ch[k].hi << 8);
        clp_select_with(clp_at(), id, v, k, b->rtype);
    } else if (clp_on()) {
        int32_t hd = fac_level(fac_key());   /* (0.17.1) a level of the user's own: the factory sound at it */
        if (hd) {
            uint8_t id = (uint8_t)CLP_ID_LEVEL;
            int16_t v = (int16_t)hd;
            clp_select_with(clp_at(), &id, &v, 1, -1);
        } else
            clp_select(clp_at());
    } else
        yard_mode();
    eng_want = (uint8_t)clp_on();
    if (clp_on())                        /* the PLAY page's GLIDE is the player's, not the sound's: Clipper's sound
                                          * loads its own, so it gets the knob's again (its CC5, after the load) */
        synth_send(0xB0u, SYNTH_CC_GLIDE, synth_param(SP_GLIDE));
}
static int sound_mono(void) { return clp_on() ? clp_sound_mono(clp_at()) : YARD_NOW.mono; }
static void sound_change_hold(void);     /* (below: what sounds lets go, a held chord comes back on the new sound) */
static void glide_engines_to(uint32_t to);   /* (below: the engines' own glide, or none under MPE glide) */
#define glide_engines() glide_engines_to(LIVE)

/* --------------------------------------------------------------------- bus --- */
#define TO_SYNTH 1u
#define TO_OUT 2u
#define TO_HIST 4u
static uint32_t hist_buf[HIST_WORDS] PLAT_POOL;
static float wind_buf[SYNTH_WIND_BUF] PLAT_POOL;   /* (0.19) WINDCORE's four horns: their engines and delay lines,
                                                    * 40 KB of the pool */
static rec_ring hist;
static rec_take take;                   /* a capture (in the history, locked) or a saved take (in the flash) */
static rec_player player;
static uint8_t take_dirty;
static uint8_t take_save_failed;       /* the last autosave's flash write failed: wait for a change or SAVE */
/* The recording changed: the slot no longer holds it, and a write that failed for the old one may succeed for this */
static void take_changed(void)
{
    take_dirty = 1, take_save_failed = 0;
}
static uint8_t ch_notes[16];             /* notes sounding per channel (out): the MPE allocator's view */
static uint32_t ch_free_at[16];
static uint8_t knob[SP_N];               /* the knobs as the panel last sent them */
/* YARD's values in the settings record: its first thirteen in p[], ONSET's two in their own fields (0.15: the record
 * kept its size) */
static void set_p_get(uint8_t p[SP_N])
{
    uint32_t i;
    for (i = 0; i < SP_N_SET; i++)
        p[i] = set.p[i];
    p[SP_ONSET] = set.onset, p[SP_ONSET_LVL] = set.onset_lvl, p[SP_LEVEL] = set.level;
    p[SP_TABLE] = set.table, p[SP_MORPH] = set.morph, p[SP_MMOD] = set.mmod;
}
static void set_p_put(const uint8_t p[SP_N])
{
    uint32_t i;
    for (i = 0; i < SP_N_SET; i++)
        set.p[i] = p[i];
    set.onset = p[SP_ONSET], set.onset_lvl = p[SP_ONSET_LVL], set.level = p[SP_LEVEL];
    set.table = p[SP_TABLE], set.morph = p[SP_MORPH], set.mmod = p[SP_MMOD];
}

#define FROM_ARP 16u                     /* (bus: the ARP's own notes, not arpeggiated again) */
#define FROM_TAKE 32u                    /* (a recording playing: never arpeggiated) */
static int arp_take(uint32_t st, uint32_t d1, uint32_t d2, uint32_t to);   /* (the ARP's: a note it takes in, 1) */
static void sound_by_code(uint16_t code);   /* (below: a sound by its code, as a take's change of sound asks) */
static uint16_t pc_code16(uint32_t c14);
static void bus(uint32_t st, uint32_t d1, uint32_t d2, uint32_t to)
{
    uint32_t kind = st & 0xF0u, ch = st & 0x0Fu;
    d1 &= 0x7Fu, d2 &= 0x7Fu;
    if (kind == 0xC0u) {                 /* (0.20) a change of sound, a take's (pc_log writes the history's own) */
        if ((to & FROM_TAKE) && (to & TO_SYNTH))
            sound_by_code(pc_code16(d1 << 7 | d2));
        return;
    }
    if (kind == 0x90u && d2)             /* (the ARP's notes and the keys it takes both count: a key keeps its channel) */
        ch_notes[ch]++;
    else if ((kind == 0x80u || kind == 0x90u) && ch_notes[ch]) {
        ch_notes[ch]--;
        ch_free_at[ch] = plat_ms();
    }
    if ((kind == 0x80u || kind == 0x90u) && !(to & FROM_ARP) && (to & TO_SYNTH) && arp_take(st, d1, d2, to)) {
        if ((to & FROM_TAKE) && (to & TO_HIST))   /* (a recording's note in an overdub: kept as it was, not arpeggiated) */
            rec_put(&hist, plat_ms(), (uint8_t)st, (uint8_t)d1, (uint8_t)d2);
        return;                          /* the ARP on: a note played joins its notes instead of sounding */
    }
    if (kind == 0xB0u && d1 == SYNTH_CC_GLIDE && !ch)
        d2 = 0;                          /* (0.20) the engines never glide on their own (an older take's CC5, MIDI in's):
                                          * the legato glide is the glide */
    if (to & TO_SYNTH)
        synth_send(st, d1, d2);
    if (to & TO_OUT) {
        uint32_t os = !set.mpe_out && kind < 0xF0u ? kind : st;   /* (0.20) MPE OUT off: one channel out */
        plat_midi_send(kind >> 4 | os << 8 | d1 << 16 | d2 << 24, TO_USB);
    }
    if (to & TO_HIST)
        rec_put(&hist, plat_ms(), (uint8_t)st, (uint8_t)d1, (uint8_t)d2);
}
#define LIVE (TO_SYNTH | TO_OUT | TO_HIST)

/* ------------------------------------------------------------------ ARP --- */
/* The ARP plays what would sound (NOTES: the keys held; CHORDS: the chord's voices; MIDI in's notes) one step at a
 * time, at its tempo and rate: each step a note of them by its mode (CHORD: all of them), for GATE of the step, over
 * OCTAVES octaves, on the channel of the note it comes from (so that note's pressure and bend shape it), at its
 * velocity. ARP tapped: on, off (as most firmwares have it, the maintainer 2026-11-22); held: its layer, two pages (SELECT):
 * MODE RATE GATE OCTAVES; TEMPO and LATCH (the notes kept after they are let go, until a new press after all were
 * let go). What it plays is what is recorded; a recording
 * plays back as it was, not arpeggiated */
#define ARP_MAX 16u
#define ARP_SEQ (ARP_MAX * 4u)
static const char *const ARP_MODES[ARP_NMODES] = {"UP", "DOWN", "UP-DOWN", "DOWN-UP", "UP+DOWN", "RANDOM", "AS PLAYED",
                                                 "CHORD", "SCALE"};   /* (0.16 SCALE: random over the scale) */
static const char *const ARP_RATES[6] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
static const uint8_t ARP_DIV[6] = {1, 2, 3, 4, 6, 8};   /* steps a beat */
static struct {
    uint8_t on;                          /* 0 off, 1 on, 2 latch */
    uint8_t n, held;                     /* its notes; how many still held (LATCH: 0, all let go) */
    uint8_t note[ARP_MAX], ch[ARP_MAX], vel[ARP_MAX], down[ARP_MAX];   /* in the order played */
    uint8_t take[ARP_MAX];               /* (0.17.1) 1: the note came from the recording playing (SOURCE TAKE, BOTH) */
    uint8_t snd_n, snd_note[ARP_SEQ], snd_ch[ARP_SEQ], snd_take[ARP_SEQ];   /* sounding now (CHORD: several) */
    uint32_t next_ms, off_ms, rnd, vrnd, step;   /* (vrnd: FEEL's, apart from RANDOM's; step: steps since the first) */
    int32_t pos, dir;                    /* where in the run, and which way (the bouncing modes) */
    upi_pattern rhy;                     /* (0.18) RHYTHM's pattern as it plays now (this loop's, when progressive) */
    upi_pattern rbase;                   /* (as set now: shaped by SHORT LONG ONSETS ROTATE; the screen shows it) */
    upi_prog rg;                         /* (its progression: the text's, or the RHYTHM layer's ONS TO) */
    upi_pattern pbase, pcur;             /* (as it plays: the one adopted at a pattern's start; the transform's cursor) */
    upi_prog pg;
    int8_t pprot;                        /* (its ROT BY) */
    uint16_t rgen, pgen;                 /* (made, adopted: a change waits for the pattern's next start) */
    uint32_t rk, rpos;                   /* (loops since it was adopted; steps since then) */
    uint8_t rhy_i, rhy_ok, accent;       /* (which; parsed; this step's onset accented) */
    uint8_t rhy_rot, rhy_ons, rhy_sh, rhy_lo, rhy_pons;   /* (the values it was made with) */
    int8_t rhy_prot;
    uint16_t rhy_st;
    uint32_t rhy_wk;                     /* (the layer's way and its values, hashed) */
    uint32_t onsets;                     /* RHYTHM's onsets since the first step (the accents carry on across loops) */
} arp;
/* (0.17: "if the current arp is playing at vel 127 and I lightly hit a key, the effect is more jarring than it
 * should be"; "we should probably vary velocity in arpeggiated notes") A step's velocity: VELO keeps that much of the
 * contrast between its note's velocity and the mean of the notes held (100% AS PLAYED, 0% EVEN: all at the mean; 40%
 * by default), never under ARP_VEL_MIN; FEEL (30% by default) accents the beat (its first step up, the half beat a
 * little, the others down) and adds a little randomness, as a player's hand would */
/* (0.17.1: "recorded notes should be eligible for arpeggiation in much the same way as notes received live")
 * SOURCE, the ARP's third page: what it takes in. LIVE (as before): the keys, the chords and MIDI in; a recording
 * plays as it was. TAKE: the recording playing (its notes in the key and scale now set), the live playing direct.
 * BOTH: the two together. Kept in arp_latch's bits 1-2 (no room left in the settings record). The ARP's own steps are
 * recorded only from live notes: a step from the recording is not (the recording keeps its notes, so an overdub's
 * layer has the take as it was, not its arpeggio, and it is arpeggiated again as it plays) */
static const char *const ARP_SOURCES[3] = {"LIVE", "TAKE", "BOTH"};
static uint32_t arp_source(void) { return (set.arp_latch >> 1 & 3u) % 3u; }   /* (bits 1-2: RHYTHM above, 0.18) */
/* (0.18: "Serpe-like rhythms, for the ARP mainly") RHYTHM, on the third page beside SOURCE: which of the ARP's
 * steps play, as a pattern in UPI, Serpe's notation (core/upi.h; leftmost the first step). An onset plays the next
 * note of the run (or the chord, CHORD); a rest plays nothing and lets the last note ring: GATE is then a share of the
 * time to the next onset, so a pattern's long notes are long. Accents ({100}...: per onset, carried on across loops,
 * so 3 over 8 onsets precesses) lift the velocity halfway to 127. The step is still RATE: at 1/16, E(3,8) is the
 * tresillo over half a bar. EVEN: every step, as before. Kept in arp_latch's bits 3-7; the list is in the firmware
 * for now, the page's own rhythms next */
static const struct {
    const char *name, *upi;
} ARP_RHYTHMS[] = {{"EVEN", ""},
                   {"TRESILLO", "E(3,8)"},
                   {"CINQUILLO", "E(5,8)"},
                   {"SON CLAVE", "[0,3,6,10,12]:16"},
                   {"RUMBA CLAVE", "[0,3,7,10,12]:16"},
                   {"BOSSA", "[0,3,6,10,13]:16"},
                   {"BEMBE", "E(7,12)"},
                   {"E 5 OF 16", "E(5,16)"},
                   {"E 7 OF 16", "E(7,16)"},
                   {"E 9 OF 16", "E(9,16)"},
                   {"SHIKO", "[0,4,6,10,12]:16"},   /* (was 3+3+2: the tresillo again, as the maintainer heard) */
                   {"AKSAK 2+2+3", "A(2,2,3)"},
                   {"AKSAK 2+2+2+3", "A(2,2,2,3)"},
                   {"3 OVER 4", "P(3,0)+P(4,0)"},
                   {"ACCENT 3 IN 8", "{100}11111111"},
                   {"ACCENT 5 IN 16", "{10000}E(12,16)"},
                   {"SHUFFLE", "101"},
                   {"SOS", "M:sos"}};
#define ARP_NRHY (sizeof ARP_RHYTHMS / sizeof ARP_RHYTHMS[0])
/* RHYTHM's list: the firmware's (ARP_RHYTHMS), then STEPS (four hex digits on the RHYTHM layer, set.rhy_steps), then
 * yours (set.rhy_user, the slots that hold one, in slot order: RHYTHM's SAVE keeps one, the page names them) */
#define RHY_STEPS ((uint32_t)ARP_NRHY)
#define RHY_USER_N (sizeof set.rhy_user / sizeof set.rhy_user[0])
static uint8_t rhy_slot[RHY_USER_N], nrhy_user;
static void rhy_index(void)
{
    uint32_t k;
    nrhy_user = 0;
    for (k = 0; k < RHY_USER_N; k++)
        if (set.rhy_user[k].text[0])
            rhy_slot[nrhy_user++] = (uint8_t)k;
}
static uint32_t arp_nrhy(void) { return (uint32_t)ARP_NRHY + 1u + nrhy_user; }
static uint32_t arp_rhy(void) { return set.rhy < arp_nrhy() ? set.rhy : 0u; }
static const char HEXD[] = "0123456789ABCDEF";
/* (0.18) the RHYTHM layer's ways (its pages): each makes the layer's own rhythm as UPI text, so ROTATE, ONSETS, SHORT,
 * LONG, progressive and SAVE treat it as any other. MORSE's words; AKSAK's parts: empty, short, short-short, long,
 * long-short, short-long, long-long (an empty part lengthens the one before it, short to long, long by a rest;
 * empties at the end do nothing) */
static const char *const RHY_WORDS[] = {"SOS", "CQ", "OM", "PI", "DUB", "SON", "JAZZ", "FUNK", "SOUL", "SAMBA", "SALSA",
                                        "TANGO", "BLUES", "RUMBA"};
#define RHY_NWORDS (sizeof RHY_WORDS / sizeof RHY_WORDS[0])
static const char *const RHY_PARTS[7] = {"", ".", "..", "-", "-.", ".-", "--"};
static const char *const RHY_PART_N[7] = {"EMPTY", "SHORT", "SHORT SHORT", "LONG", "LONG SHORT", "SHORT LONG", "LONG LONG"};
static void rhy_made_text(char *t)       /* (24 bytes) */
{
    const uint8_t *q = set.rhy_mode ? set.rhy_par[set.rhy_mode - 1u] : 0;
    char x[8];
    uint32_t k;
    t[0] = 0;
    if (set.rhy_mode == 0u) {            /* STEPS: 0x and four digits, K1 first (leftmost = the first steps) */
        t[0] = '0', t[1] = 'x';
        for (k = 0; k < 4u; k++)
            t[2u + k] = HEXD[set.rhy_steps >> (4u * k) & 15u];
        t[6] = 0;
    } else if (set.rhy_mode == 1u) {     /* EUCLID: E(onsets,steps,rotate) */
        text_cat(t, "E("), int_text(q[0], x), text_cat(t, x), text_cat(t, ","), int_text(q[1], x), text_cat(t, x);
        if (q[2])
            text_cat(t, ","), int_text(q[2], x), text_cat(t, x);
        text_cat(t, ")");
    } else if (set.rhy_mode == 2u) {     /* BARLOW: B(onsets,steps), or Wolrab's W */
        text_cat(t, q[2] ? "W(" : "B("), int_text(q[0], x), text_cat(t, x), text_cat(t, ","), int_text(q[1], x);
        text_cat(t, x), text_cat(t, ")");
    } else if (set.rhy_mode == 3u) {     /* MORSE: D:short,long WORD */
        text_cat(t, "D:"), int_text(q[1], x), text_cat(t, x), text_cat(t, ","), int_text(q[2], x), text_cat(t, x);
        text_cat(t, " "), text_cat(t, RHY_WORDS[q[0] % RHY_NWORDS]);
    } else {                             /* AKSAK: D:2,3 and its parts' dots and dashes */
        char sym[20];
        uint32_t n = 0, last = 0, j;
        for (k = 0; k < 4u; k++)         /* (the last part not empty: empties after it do nothing) */
            if (q[k] % 7u)
                last = k + 1u;
        for (k = 0; k < last; k++) {
            const char *p = RHY_PARTS[q[k] % 7u];
            if (!*p && n) {              /* empty: the part before it lengthened */
                if (sym[n - 1u] == '.')
                    sym[n - 1u] = '-';
                else if (n < 18u)
                    sym[n++] = ' ';
            }
            for (j = 0; p[j] && n < 18u; j++)
                sym[n++] = p[j];
        }
        sym[n] = 0;
        if (n) {
            text_cat(t, "D:2,3 ");
            text_cat(t, sym);
        }
    }
}
static void rhy_text(uint32_t i, char *t)  /* rhythm i's UPI, NUL-ended (24 bytes) */
{
    uint32_t k;
    if (i < ARP_NRHY) {
        for (k = 0; ARP_RHYTHMS[i].upi[k] && k < 23u; k++)
            t[k] = ARP_RHYTHMS[i].upi[k];
        t[k] = 0;
    } else if (i == RHY_STEPS)           /* the RHYTHM layer's own, the way it was made last */
        rhy_made_text(t);
    else {
        const char *u = set.rhy_user[rhy_slot[(i - ARP_NRHY - 1u) % RHY_USER_N]].text;
        for (k = 0; k < 16u && u[k]; k++)
            t[k] = u[k];
        t[k] = 0;
    }
}
static void rhy_name(uint32_t i, char *t)  /* what the screen calls it (16 bytes) */
{
    uint32_t k;
    if (i < ARP_NRHY) {
        for (k = 0; ARP_RHYTHMS[i].name[k] && k < 15u; k++)
            t[k] = ARP_RHYTHMS[i].name[k];
        t[k] = 0;
    } else if (i == RHY_STEPS) {         /* "STEPS 0xDADA", "EUCLID 3 OF 8", "MORSE SOS" ... */
        char x[24];
        static const char *const W[5] = {"STEPS ", "EUCLID ", "BARLOW ", "MORSE ", "AKSAK "};
        const uint8_t *q = set.rhy_par[(set.rhy_mode + 3u) % 4u];
        t[0] = 0;
        text_cat(t, W[set.rhy_mode % 5u]);
        if (set.rhy_mode == 1u || set.rhy_mode == 2u) {
            int_text(q[0], x), text_cat(t, x), text_cat(t, " OF "), int_text(q[1], x), text_cat(t, x);
        } else if (set.rhy_mode == 3u)
            text_cat(t, RHY_WORDS[q[0] % RHY_NWORDS]);
        else {
            rhy_made_text(x);
            text_cat(t, set.rhy_mode && x[0] ? x + 6 : x);   /* (AKSAK: its symbols, after "D:2,3 ") */
        }
        t[15] = 0;
    } else {
        const char *u = set.rhy_user[rhy_slot[(i - ARP_NRHY - 1u) % RHY_USER_N]].name;
        for (k = 0; k < 10u && u[k]; k++)
            t[k] = u[k] >= ' ' && u[k] <= '~' ? u[k] : '?';
        t[k] = 0;
        if (!k) {                        /* no name: its text */
            char x[24];
            rhy_text(i, x);
            for (k = 0; x[k] && k < 15u; k++)
                t[k] = x[k];
            t[k] = 0;
        }
    }
}
static uint32_t arp_rhy_written;         /* (0.18) the rhythm's onsets as written, before ONSETS */
static uint32_t rhy_ways_key(void)       /* the layer's way and every way's values, as one number (FNV-1a) */
{
    uint32_t h = 2166136261u ^ set.rhy_mode, k;
    const uint8_t *b = &set.rhy_par[0][0];
    for (k = 0; k < sizeof set.rhy_par; k++)
        h = (h ^ b[k]) * 16777619u;
    return h;
}
static void arp_rhythm_adopt(void)      /* (0.18) the rhythm as set becomes the one playing, from its first step */
{
    arp.pbase = arp.rbase, arp.pcur = arp.rbase, arp.pg = arp.rg, arp.pprot = set.rhy_prot;
    arp.rhy = arp.rbase, arp.rk = 0, arp.rpos = 0, arp.pgen = arp.rgen;
}
static void arp_rhythm(void)             /* RHYTHM's pattern, when the choice or a value of its changed */
{
    uint32_t i = arp_rhy();
    char t[24];
    if (arp.rhy_ok && arp.rhy_i == i && arp.rhy_rot == set.arp_rot && arp.rhy_ons == set.arp_ons
        && arp.rhy_sh == set.rhy_short && arp.rhy_lo == set.rhy_long && arp.rhy_prot == set.rhy_prot
        && arp.rhy_pons == set.rhy_pons && arp.rhy_st == set.rhy_steps && arp.rhy_wk == rhy_ways_key())
        return;
    arp.rhy_i = (uint8_t)i, arp.rhy_ok = 1, arp.rhy_rot = set.arp_rot, arp.rhy_ons = set.arp_ons;
    arp.rhy_sh = set.rhy_short, arp.rhy_lo = set.rhy_long, arp.rhy_prot = set.rhy_prot, arp.rhy_pons = set.rhy_pons;
    arp.rhy_st = set.rhy_steps, arp.rhy_wk = rhy_ways_key(), arp.rgen++;
    rhy_text(i, t);
    if (!t[0] || upi_parse_prog(t, &arp.rbase, &arp.rg) != 0)
        arp.rbase.n = 0, arp.rg.kind = 0; /* EVEN (or not understood: as EVEN) */
    if (arp.rbase.n) {                   /* (0.18) SHORT and LONG, ONSETS, ROTATE: the same for every notation */
        upi_short_long(&arp.rbase, set.rhy_short, set.rhy_long);
        arp_rhy_written = upi_onsets(&arp.rbase);
        upi_transform(&arp.rbase, set.arp_ons, set.arp_rot);
    } else
        arp_rhy_written = 0;
    if (!arp.rg.kind && set.rhy_pons) {  /* (the layer's ONS TO, when the text has no progression of its own: as a bare
                                          * '>' on that text, by the base's own generator, 2026-12-02) */
        uint32_t k;
        for (k = 0; t[k]; k++)
            ;
        arp.rg.kind = 1, arp.rg.type = upi_default_transformer(t, k), arp.rg.n = (int16_t)set.rhy_pons;
    }
    if (!arp.on || !arp.n)               /* (nothing playing: at once; playing: at the pattern's next start, arp_tick) */
        arp_rhythm_adopt();
}
static void rhy_select(uint32_t r)       /* RHYTHM r: the firmware's and STEPS as written; yours as you kept them */
{
    if (r == arp_rhy())
        return;
    set.rhy = (uint8_t)r;
    set.arp_rot = set.arp_ons = set.rhy_short = set.rhy_long = set.rhy_pons = 0, set.rhy_prot = 0;
    if (r > RHY_STEPS) {
        const uint8_t k = rhy_slot[(r - RHY_STEPS - 1u) % RHY_USER_N];
        set.arp_rot = set.rhy_user[k].rot, set.arp_ons = set.rhy_user[k].ons;
        set.rhy_short = set.rhy_user[k].shrt, set.rhy_long = set.rhy_user[k].lng;
        set.rhy_prot = set.rhy_user[k].prot, set.rhy_pons = set.rhy_user[k].pons;
    }
    set_dirty = 1;
}
static void arp_rhythm_loop(void)        /* (0.18) a pattern's start: a change made meanwhile, or progressive's next */
{
    if (arp.pgen != arp.rgen) {          /* (changes while it played land here, on the downbeat) */
        arp_rhythm_adopt();
        return;
    }
    if (!arp.pbase.n || (!arp.pg.kind && !arp.pprot))
        return;
    arp.rk++;
    if (arp.pg.kind)
        upi_prog_next(&arp.pg, &arp.pbase, &arp.pcur, arp.rk);
    arp.rhy = arp.pcur;
    if (arp.pprot && arp.rhy.n)          /* the layer's ROT BY: turned that much more each loop */
        upi_transform(&arp.rhy, 0, (uint32_t)(((int32_t)arp.pprot * (int32_t)(arp.rk % arp.rhy.n)
                                               % (int32_t)arp.rhy.n + (int32_t)arp.rhy.n) % (int32_t)arp.rhy.n));
}
static int arp_latch_on(void) { return set.arp_latch & 1u; }
static int arp_wants(uint32_t to)        /* a note from here goes into the ARP (when it is on) */
{
    return to & FROM_TAKE ? arp_source() != 0u : arp_source() != 1u;
}
#define ARP_TO(take) (take ? (LIVE & ~TO_HIST) | FROM_ARP : LIVE | FROM_ARP)   /* (a step: recorded if from live notes) */
#define ARP_VEL_MIN 32
static uint8_t arp_last_vel;             /* (the last step's: the host's checks) */
static uint32_t arp_velo(void) { return set.arp_vel >> 4 ? ((set.arp_vel >> 4) - 1u) * 10u : 40u; }
static uint32_t arp_feel(void) { return set.arp_vel & 15u ? ((set.arp_vel & 15u) - 1u) * 10u : 30u; }
static uint32_t arp_velocity(uint32_t k)
{
    uint32_t i, sum = 0, div = ARP_DIV[set.arp_rate % 6u], in = arp.step % div, feel = arp_feel();
    int32_t mean, v;
    for (i = 0; i < arp.n; i++)
        sum += arp.vel[i];
    mean = arp.n ? (int32_t)(sum / arp.n) : arp.vel[k];
    v = mean + ((int32_t)arp.vel[k] - mean) * (int32_t)arp_velo() / 100;
    if (feel) {
        arp.vrnd = arp.vrnd * 1664525u + 1013904223u;
        v += (in == 0u ? 16 : div >= 4u && in == div / 2u ? 4 : -8) * (int32_t)feel / 100;
        v += ((int32_t)((arp.vrnd >> 16) % 21u) - 10) * (int32_t)feel / 100;
    }
    v = v < ARP_VEL_MIN ? ARP_VEL_MIN : v > 127 ? 127 : v;
    if (arp.accent)                      /* (0.18) RHYTHM's accent: halfway to 127 */
        v += (127 - v + 1) / 2;
    arp_last_vel = (uint8_t)v;
    return (uint32_t)v;
}
static int glide_on(void);               /* (below, with the legato glide) */
static uint32_t glide_ms(void);
static void gl_start(uint32_t ch, int32_t semis, uint32_t dur, uint32_t to);
static void arp_silence(void)            /* its sounding notes off */
{
    uint32_t i;
    for (i = 0; i < arp.snd_n; i++)
        bus(0x80u | arp.snd_ch[i], arp.snd_note[i], 0, ARP_TO(arp.snd_take[i]));
    arp.snd_n = 0;
}
static void arp_clear(void)              /* everything let go (OFF, panic, a change of mode) */
{
    arp_silence();
    arp.n = arp.held = 0;
}
static int arp_take(uint32_t st, uint32_t d1, uint32_t d2, uint32_t to)
{
    uint32_t i, ch = st & 15u, tk = to & FROM_TAKE ? 1u : 0u;
    int on = (st & 0xF0u) == 0x90u && d2;
    if (!arp.on)
        return 0;
    for (i = 0; i < arp.n; i++)
        if (arp.note[i] == d1 && arp.ch[i] == ch && arp.take[i] == tk)
            break;
    if (!arp_wants(to) && (on || i == arp.n))   /* (not from its SOURCE: as it is; but an off finds a note it holds) */
        return 0;
    if (tk && !on && i == arp.n)         /* (a recording's off for a note it played direct: to the synth) */
        return 0;
    if (on) {
        if (arp.on == 2u && !arp.held)   /* LATCH: a new press after all were let go starts anew */
            arp.n = 0, i = 0;
        if (i == arp.n) {
            if (arp.n >= ARP_MAX)
                return 1;
            arp.n++;
            arp.note[i] = (uint8_t)d1, arp.ch[i] = (uint8_t)ch, arp.take[i] = (uint8_t)tk;
        } else if (arp.down[i])
            return 1;
        arp.vel[i] = (uint8_t)d2, arp.down[i] = 1, arp.held++;
        if (arp.n == 1u && !arp.snd_n) { /* the first note: a step at once (12 ms on: the rest of a chord pressed
                                          * together joins it), from the start of the run */
            arp.next_ms = plat_ms() + 12u, arp.pos = -1, arp.dir = 1, arp.step = 0, arp.onsets = 0;
        }
    } else if (i < arp.n) {
        if (arp.down[i])
            arp.down[i] = 0, arp.held--;
        if (arp.on != 2u) {              /* (LATCH keeps it) */
            for (; i + 1u < arp.n; i++) {
                arp.note[i] = arp.note[i + 1u], arp.ch[i] = arp.ch[i + 1u], arp.take[i] = arp.take[i + 1u];
                arp.vel[i] = arp.vel[i + 1u], arp.down[i] = arp.down[i + 1u];
            }
            arp.n--;
        }
    }
    return 1;
}
static void arp_drop_take(void)          /* (0.17.1) the recording stopped: its notes leave the ARP, LATCH or not */
{
    uint32_t i, w = 0;
    for (i = 0; i < arp.n; i++)
        if (!arp.take[i])
            arp.note[w] = arp.note[i], arp.ch[w] = arp.ch[i], arp.vel[w] = arp.vel[i], arp.down[w] = arp.down[i],
            arp.take[w++] = 0;
        else if (arp.down[i] && arp.held)
            arp.held--;
    arp.n = (uint8_t)w;
}
static int arp_has_take(void)
{
    uint32_t i;
    for (i = 0; i < arp.n; i++)
        if (arp.take[i])
            return 1;
    return 0;
}
static uint32_t arp_run(uint8_t *idx, int8_t *oct)   /* the run, low to high (AS PLAYED: as played) over the octaves */
{
    uint32_t i, j, n = 0, o;
    uint8_t order[ARP_MAX];
    for (i = 0; i < arp.n; i++)
        order[i] = (uint8_t)i;
    if (set.arp_mode != 6u)
        for (i = 1; i < arp.n; i++)
            for (j = i; j > 0 && arp.note[order[j - 1u]] > arp.note[order[j]]; j--) {
                uint8_t t = order[j];
                order[j] = order[j - 1u], order[j - 1u] = t;
            }
    for (o = 0; o < set.arp_oct; o++)
        for (i = 0; i < arp.n; i++)
            idx[n] = order[i], oct[n++] = (int8_t)o;
    return n;
}
static void arp_tick(uint32_t now)
{
    uint8_t idx[ARP_SEQ];
    int8_t oct[ARP_SEQ];
    uint32_t n, step, i, ioi;
    int32_t from;
    if (arp.snd_n && (int32_t)(now - arp.off_ms) >= 0 && set.arp_gate < 100u)
        arp_silence();
    if (!arp.on || !arp.n) {
        if (arp.snd_n)
            arp_silence();
        return;
    }
    if ((int32_t)(now - arp.next_ms) < 0)
        return;
    step = 60000u / set.arp_bpm / ARP_DIV[set.arp_rate % 6u];
    if ((int32_t)(now - arp.next_ms) > (int32_t)step)   /* (late by more than a step: from now) */
        arp.next_ms = now;
    arp_rhythm();
    ioi = 1;
    arp.accent = 0;
    if (!arp.step)                       /* (the first step: the rhythm as set, from its start) */
        arp_rhythm_adopt();
    else if (arp.rhy.n ? arp.rpos % arp.rhy.n == 0u : arp.pgen != arp.rgen)
        arp_rhythm_loop();               /* (0.18) a pattern's start (EVEN: any step): a change, or progressive's next */
    if (arp.rhy.n) {                     /* (0.18) RHYTHM: a rest plays nothing, the last note rings on */
        uint32_t s = arp.rpos % arp.rhy.n;
        arp.rpos++;
        if (!upi_onset(&arp.rhy, s)) {
            arp.next_ms += step;
            arp.step++;
            return;
        }
        ioi = upi_ioi(&arp.rhy, s);
        arp.accent = (uint8_t)upi_accent(&arp.rhy, arp.onsets++);
    }
    /* (0.20) the step before, still sounding (GATE 100%, or a rest that let it ring): legato, the next one glides from
     * it (one note a step; CHORD's steps: not) */
    from = arp.snd_n == 1u && set.arp_mode != 7u && glide_on() ? (int32_t)arp.snd_note[0] : -1;
    arp_silence();                       /* (GATE 100%: legato, the last one held to here) */
    n = arp_run(idx, oct);
    if (set.arp_mode == 8u) {            /* SCALE (0.16): a random tone of the scale, from the lowest note held up
                                          * OCTAVES octaves (and its top), never the same twice in a row; on the lowest
                                          * note's channel, at its velocity */
        uint32_t lo = 0, k, c, cand[64], nc = 0, top, note;
        uint16_t mask = scale_mask();
        for (k = 1; k < arp.n; k++)
            if (arp.note[k] < arp.note[lo])
                lo = k;
        top = arp.note[lo] + 12u * set.arp_oct;
        for (c = arp.note[lo]; c <= top && c <= 127u && nc < 64u; c++)
            if (mask >> ((c + 12u - set.tonic) % 12u) & 1u)
                cand[nc++] = c;
        if (nc > 1u) {                   /* (not the last one again) */
            uint32_t w = 0;
            for (c = 0; c < nc; c++)
                if ((int32_t)cand[c] != arp.pos)
                    cand[w++] = cand[c];
            nc = w;
        }
        arp.rnd = arp.rnd * 1664525u + 1013904223u;
        note = nc ? cand[(arp.rnd >> 16) % nc] : arp.note[lo];
        arp.pos = (int32_t)note;         /* (SCALE: pos is the last note itself) */
        if (from >= 0)
            gl_start(arp.ch[lo], from - (int32_t)note, glide_ms(), ARP_TO(arp.take[lo]));
        bus(0x90u | arp.ch[lo], note, arp_velocity(lo), ARP_TO(arp.take[lo]));
        arp.snd_note[0] = (uint8_t)note, arp.snd_ch[0] = arp.ch[lo], arp.snd_take[0] = arp.take[lo], arp.snd_n = 1;
    } else if (set.arp_mode == 7u) {     /* CHORD: all of them */
        for (i = 0; i < n && arp.snd_n < ARP_SEQ; i++) {
            uint32_t k = idx[i], note = arp.note[k] + 12u * (uint32_t)oct[i];
            if (note > 127u)
                continue;
            bus(0x90u | arp.ch[k], note, arp_velocity(k), ARP_TO(arp.take[k]));
            arp.snd_take[arp.snd_n] = arp.take[k];
            arp.snd_note[arp.snd_n] = (uint8_t)note, arp.snd_ch[arp.snd_n++] = arp.ch[k];
        }
    } else {
        int32_t p = arp.pos, m = (int32_t)n;
        uint32_t k, note;
        if (set.arp_mode == 5u) {        /* RANDOM: not the same twice in a row */
            arp.rnd = arp.rnd * 1664525u + 1013904223u;
            p = m > 1 ? (int32_t)((arp.rnd >> 16) % (uint32_t)(m - 1)) : 0;
            if (m > 1 && p >= arp.pos)
                p++;
        } else if (set.arp_mode == 0u || set.arp_mode == 6u)   /* UP, AS PLAYED */
            p = (p + 1) % m;
        else if (set.arp_mode == 1u)     /* DOWN */
            p = p <= 0 ? m - 1 : (p - 1) % m;
        else {                           /* UP-DOWN, DOWN-UP: bouncing, the ends once; UP+DOWN: the ends twice */
            int rep = set.arp_mode == 4u;
            if (arp.pos < 0)
                p = set.arp_mode == 3u ? m - 1 : 0, arp.dir = set.arp_mode == 3u ? -1 : 1;
            else if (m == 1)
                p = 0;
            else {
                p += arp.dir;
                if (p >= m)
                    arp.dir = -1, p = rep ? m - 1 : m - 2;
                else if (p < 0)
                    arp.dir = 1, p = rep ? 0 : 1;
            }
        }
        if (p >= m)
            p = m - 1;
        arp.pos = p;
        k = idx[p], note = arp.note[k] + 12u * (uint32_t)oct[p];
        if (note <= 127u) {
            if (from >= 0)
                gl_start(arp.ch[k], from - (int32_t)note, glide_ms(), ARP_TO(arp.take[k]));
            bus(0x90u | arp.ch[k], note, arp_velocity(k), ARP_TO(arp.take[k]));
            arp.snd_note[0] = (uint8_t)note, arp.snd_ch[0] = arp.ch[k], arp.snd_take[0] = arp.take[k], arp.snd_n = 1;
        }
    }
    arp.off_ms = arp.next_ms + step * ioi * set.arp_gate / 100u;   /* (RHYTHM: GATE of the time to the next onset) */
    arp.next_ms += step;
    arp.step++;
}
static void all_off(void);
static uint8_t rhy_pg;                   /* (0.18) the RHYTHM layer's (LFO's) page: 0 STEPS, 1 EUCLID, 2 BARLOW, 3 MORSE,
                                          * 4 AKSAK (the ways to make its own rhythm), 5 SHAPE (SHORT LONG ROT BY ONS TO) */
#define RHY_PAGES 6u
#define RHY_SHAPE 5u
static uint8_t arp_pg;                   /* the ARP layer's page: 0 MODE RATE GATE OCTAVES, 1 TEMPO LATCH VELO FEEL,
                                          * 2 SOURCE (0.17.1) */
static void arp_handover(uint32_t on);    /* (below, after the panel's state) */
static void arp_set(uint32_t on)         /* 0 off, 1 on, 2 on with LATCH */
{
    static const char *const N[3] = {"OFF", "ON", "ON, LATCH"};
    if (!arp.on || !on) {                /* in or out: what sounds stops first (its offs would not find it) */
        /* (0.16: "engaging the ARP stops the held chord") what is held, a chord (its key or HOLD) or keys in
         * NOTES, is played again on the other side: into the ARP, or sounding as itself */
        arp_handover(on);
    } else if (arp.on == 2u && on != 2u)
        arp_clear();                     /* (out of LATCH: what was kept goes) */
    arp.on = (uint8_t)on;
    app_say("ARP", N[on % 3u]);
}

/* A take plays in the scale and key now set: its notes were played in those in force when PLAY started it (pl_mask,
 * pl_tonic); after a change each goes to the same degree of the new scale (a scale of another size: the degree in
 * proportion), the same octave, a note outside the scale kept as far from the degree below it, the key's move the
 * shortest (-5 .. +6). A note's off and pressure follow its on (pl_map) */
/* Overdub: REC while a take loops. From then (0.17; before, from the top of the next pass) the take's own playing goes into the history with
 * what is played over it, and at the pass's end that pass (rec_capture_from, from its mark: the loop's length) is
 * the take: a layer. Again each pass, until REC again (at the end of that pass) or PLAY. REC held: the last layer
 * undone (one). The history keeps the take before as the undo (locked with the new) */
static struct {
    uint8_t armed, on, ending, has_undo, layers;
    uint32_t mark;                       /* the pass's start in the history (a time word) */
    rec_take undo;
} ov;
static uint16_t pl_mask;
static uint8_t pl_tonic, pl_map[16][128];   /* 1 + the note sounding for the take's note; 0: none */
static uint8_t pl_last;                  /* (the take's last note on, as it plays: the host's checks) */
static uint16_t scale_mask(void);
static uint32_t pcs_tone(uint16_t m, uint32_t j)   /* the j-th tone of a set, in semitones above its tonic */
{
    uint32_t k, n = 0;
    for (k = 0; k < 12u; k++)
        if (m >> k & 1u && n++ == j)
            return k;
    return 0;
}
static uint32_t take_note(uint32_t n)
{
    uint16_t mb = scale_mask();
    uint32_t pc, k, i = 0, na = 0, nb = chord_scale_size(mb), ti = 0;
    int32_t shift = ((int32_t)set.tonic - (int32_t)pl_tonic + 12) % 12, out;
    if (mb == pl_mask && !shift)
        return n;
    if (shift > 6)
        shift -= 12;
    pc = (n + 12u - pl_tonic) % 12u;
    for (k = 0; k < 12u; k++)            /* the degree at or below the note (the tonic always in) */
        if (pl_mask >> k & 1u) {
            if (k <= pc)
                i = na, ti = k;
            na++;
        }
    out = (int32_t)n - (int32_t)ti + (int32_t)pcs_tone(mb, i * nb / na) + shift;
    return (uint32_t)(out < 0 ? 0 : out > 127 ? 127 : out);
}
static int arr_heard(void);
static void arr_play_msg(uint8_t st, uint8_t d1, uint8_t d2);
static void play_emit(void *ctx, uint8_t st, uint8_t d1, uint8_t d2)
{
    uint32_t ch = st & 15u, kind = st & 0xF0u, m = d1;
    (void)ctx;
    if (arr_heard()) {                   /* (0.21) arranged: the section plays it (the arranger, below) */
        arr_play_msg(st, d1, d2);
        return;
    }
    if (kind == 0x90u && d2)
        m = take_note(d1), pl_map[ch][d1] = (uint8_t)(m + 1u), pl_last = (uint8_t)m;
    else if (kind == 0x80u || kind == 0x90u || kind == 0xA0u) {
        if (pl_map[ch][d1])
            m = pl_map[ch][d1] - 1u;
        if (kind != 0xA0u)
            pl_map[ch][d1] = 0;
    }
    bus(st, m, d2, TO_SYNTH | TO_OUT | FROM_TAKE | (ov.on ? TO_HIST : 0u));
}
static void arr_play_begin(void);
static void take_play(uint32_t at)       /* from its start, in the scale and key now set */
{
    pl_mask = scale_mask(), pl_tonic = set.tonic;
    mvane_zero(pl_map, sizeof pl_map);
    if (arr_heard())
        arr_play_begin();
    rec_play_start(&player, &take, at);
}

static void tune_let_go(uint32_t ch);    /* (0.22: below, with TUNING) */
static uint32_t mpe_channel(void)        /* a member channel (MIDI 2..16): free longest, else the one with fewest notes
                                          * (0.20: MPE OUT off too: inside, each note has its own bend for the legato
                                          * glide; out, bus puts them all on channel 1) */
{
    uint32_t c, best = 1, now = plat_ms();
    for (c = 1; c < 16u; c++)
        if (ch_notes[c] < ch_notes[best] ||
            (ch_notes[c] == ch_notes[best] && now - ch_free_at[c] > now - ch_free_at[best]))
            best = c;
    if (!ch_notes[best])                 /* (0.22) a free channel a tuned note left bent: straight again */
        tune_let_go(best);
    return best;
}

/* (0.20: "pitchbend range only moves in octaves even though the typical range outside of MPE is 2st") 2 added; kept
 * last in the stored values (a setting from before means what it meant), first on the knob: 2 12 24 48 96 */
#define BEND_N 5u
static const uint8_t BEND_RANGES[BEND_N] = {12, 24, 48, 96, 2};
static const uint8_t BEND_ORDER[BEND_N] = {4, 0, 1, 2, 3};
static uint32_t bend_now(void) { return BEND_RANGES[set.bend < BEND_N ? set.bend : 2u]; }

/* ------------------------------------------------------------- TUNING --- */
/* (0.22) Adaptive intonation by chord context (core/intone.c, docs/INTONATION.md): each chord a slice of one harmonic
 * series, every note a harmonic of one fundamental divided down by octaves, its offset from equal temperament a pitch
 * bend on the note's own channel. TUNING (set.tune): EQUAL (none of this); JUST with the minor seventh 7/4 in every
 * chord with a third, in dominant chords alone, or in none. Two places tune: CHORDS (each chord as it sounds, from the
 * last: common tones stay where they were, the rest of the chord moves to them) and the arranger (each part from the
 * chord under the line note, core/arrtake.c). A note keeps the pitch it started with: a note held into the next chord
 * is not bent again, the next chord is read around it */
static int_options tune_o;
static const int_options *tune_opts(void)   /* TUNING's rules, or 0: EQUAL */
{
    if (!set.tune || set.tune > 3u)
        return 0;
    int_default_options(&tune_o);
    tune_o.seventh = (uint8_t)(set.tune - 1u);
    return &tune_o;
}
static float tune_c[16];                 /* each channel's tuning (cents), CHORDS' (gl_bend adds it to the glide) */
static uint16_t tune_bent;               /* channels the arranger's tuning bent */
static void bend_split(uint32_t ch, float semis, uint32_t hist)   /* a bend of semis semitones on channel ch: the synths
                                                   * (48 a full bend) and MPE OUT (BEND's range) apart, as gl_bend */
{
    float fi = 8192.0f + semis * (8192.0f / 48.0f), fo = 8192.0f + semis * (8192.0f / (float)bend_now());
    int32_t in = clamp((int32_t)(fi + 0.5f), 0, 16383), out = clamp((int32_t)(fo + 0.5f), 0, 16383);
    bus(0xE0u | ch, (uint32_t)in & 0x7Fu, (uint32_t)in >> 7, TO_SYNTH | hist);
    if (set.mpe_out)
        bus(0xE0u | ch, (uint32_t)out & 0x7Fu, (uint32_t)out >> 7, TO_OUT);
}
static void tune_let_go(uint32_t ch)     /* a free channel straight again, for the next note (whatever TUNING is now) */
{
    if (tune_c[ch] == 0.0f && !(tune_bent >> ch & 1u))
        return;
    tune_c[ch] = 0.0f, tune_bent &= (uint16_t)~(1u << ch);
    bend_split(ch, 0.0f, TO_HIST);
}
/* CHORDS' reading: the chord sounding, read from the one before; after TUNE_FRESH_MS with no chord, the next starts
 * afresh (its root at equal temperament), so that the drift a progression makes (free: rule 3) stays within reach of
 * the bend's range and of the other instruments */
#define TUNE_FRESH_MS 3000u
static int_reading ch_rd;
static uint8_t ch_rd_ok;
static uint32_t ch_rd_ms;                /* when a chord last sounded, or was let go */
static void mpe_config(void)             /* MPE configuration message: lower zone, 15 member channels (MPE OUT off: none);
                                          * the members' bend range */
{
    uint32_t c;
    bus(0xB0u, 101u, 0u, TO_OUT);
    bus(0xB0u, 100u, 6u, TO_OUT);
    bus(0xB0u, 6u, set.mpe_out ? 15u : 0u, TO_OUT);
    if (!set.mpe_out)
        return;
    for (c = 1; c < 16u; c++) {
        bus(0xB0u | c, 101u, 0u, TO_OUT);
        bus(0xB0u | c, 100u, 0u, TO_OUT);
        bus(0xB0u | c, 6u, bend_now(), TO_OUT);
    }
}

/* ------------------------------------------------------------- VIBE FM --- */
/* VIBE FM's converter (TheFirmwareHub) builds the firmware to WebAssembly on a platform of its own, in one unit with
 * the app. Its platform now has every call mvane yard makes (the second core's, the USB host's, the microsecond
 * ticks, as its errors after 0.13-beta said), so the app defines none of them for it: a weak stand-in in the same unit is still a second
 * definition, which the converter refuses */

/* -------------------------------------------------------------- the takes --- */
/* Takes kept in the flash: TAKE_SLOTS slots (takes.c). A WebAssembly build that is not fm1-base's own emulator
 * (VIBE FM's converter: its platform has neither plat_file_* nor plat_data_*) keeps the take in RAM only.
 * MVY_TAKE_FLASH 0 or 1 overrides */
#ifndef MVY_TAKE_FLASH
#if defined(__wasm__) && !defined(PLAT_HOST)
#define MVY_TAKE_FLASH 0
#else
#define MVY_TAKE_FLASH 1
#endif
#endif
#if MVY_TAKE_FLASH
#include "takes.c"
/* 0.4's single take (plat_file_*, A/B at the data area's start): brought into RAM once, for the first SAVE */
static const plat_file_t OLD_TAKEF = {PLAT_DATA_LO, PLAT_DATA_LO + 30u * 4096u, 30u * 4096u};
#else
#define TAKE_SLOTS 8u
static int takes_init(void) { return 1; }
static int takes_size(uint32_t k) { (void)k; return -1; }
static const uint8_t *takes_data(uint32_t k) { (void)k; return 0; }
static uint32_t takes_free_sectors(void) { return 0; }
static int takes_begin(uint32_t k, uint32_t n) { (void)k, (void)n; return -1; }
static int takes_write(uint32_t o, const void *s, uint32_t n) { (void)o, (void)s, (void)n; return -1; }
static int takes_commit(uint32_t c) { (void)c; return -1; }
static int takes_delete(uint32_t k) { (void)k; return -1; }
#endif
static uint8_t old_take;                 /* 0.4's take is in RAM, not yet in a slot */

/* ---------------------------------------------------------- the arranger --- */
/* (0.21) The recording arranged for a section (docs/ARRANGE.md, "the playflow"): RECORDINGS' K3 SECTION (OFF, SOLI,
 * QUARTET, CHOIR) splits the take into its line and the chords under it and voices the line for the section in three
 * versions; K4 VERSION picks one, at once (the line note sounding struck again in it), so they can be compared as the
 * take loops. The take itself is never changed: it plays through the arrangement (core/arrtake.c), each part on its
 * own channel (MIDI 2 to 6: a part a track in a DAW with MPE OUT on), the line's breath and pressure on every part.
 * SAVE keeps the version heard in the slot, as notes, and the taste learns from the pick (over the other versions);
 * the taste is in the settings (set.arr_taste), so SAVE keeps it too. Arranging takes a chunk of 16 line notes a
 * frame, so the panel keeps moving; the chunks are arranged apart (a long line's voicings meet at their joins) */
typedef char arr_taste_size[SET_TASTE_N == ARR_NFEAT ? 1 : -1];
#define ARR_SEED 7u
static const arr_section *const ARR_SECS[3] = {&ARR_SAX_SOLI, &ARR_QUARTET, &ARR_CHOIR};
static const char *const ARR_SEC_N[4] = {"OFF", "SOLI", "QUARTET", "CHOIR"};
static void arr_redraw(void);            /* (the screen again: below, with the panel's state) */
static int tune_shown(void);             /* (0.22: TUNING's layer open: below) */
static union {
    arr_scratch s;                       /* arranging */
    art_raw raw[ART_MAX_ONS];            /* splitting, just before */
} arr_work PLAT_POOL;
static arr_result arr_res[ART_VERSIONS] PLAT_POOL;
static art_take arr_tk PLAT_POOL;
static art_words arr_wd PLAT_POOL;
static art_player arr_pl;
static struct {
    uint8_t sec;                         /* the section heard: 0 none (the recording as it was), 1..3 */
    uint8_t want;                        /* K3's (while busy: the one being arranged) */
    uint8_t ver;                         /* K4's, 0..2 */
    uint8_t busy;                        /* arranging, a chunk a frame */
    uint8_t was_dirty;                   /* take_dirty before the section: OFF gives it back */
    uint8_t replay;                      /* the recording was playing: it plays again, arranged, when done */
} arrg;
static int arr_heard(void) { return arrg.sec && !arrg.busy; }
static void arr_out(void *ctx, uint8_t st, uint8_t d1, uint8_t d2);
static void arr_bend(void *ctx, uint8_t ch, float semis);
static void arr_play_msg(uint8_t st, uint8_t d1, uint8_t d2) { art_play(&arr_pl, st, d1, d2, arr_out, 0); }
static void arr_play_begin(void)         /* the take from its start, arranged: what the last pass left sounding let go */
{
    if (arr_pl.a)
        art_play_end(&arr_pl, arr_out, 0);
    art_play_start(&arr_pl, &arr_tk, arrg.ver);
    art_play_tune(&arr_pl, tune_opts(), arr_bend);   /* (0.22) TUNING: each part bent to the chord under the line note */
}
static void arr_weights(float w[ARR_NFEAT])   /* the taste: the defaults and what the picks moved */
{
    uint32_t f;
    arr_default_weights(w);
    for (f = 0; f < ARR_NFEAT; f++)
        w[f] += (float)set.arr_taste[f] * 0.001f;
}
static void arr_forget(void)             /* the take changed: nothing arranged */
{
    arrg.sec = arrg.want = arrg.ver = arrg.busy = arrg.replay = 0;
}
static void arr_out(void *ctx, uint8_t st, uint8_t d1, uint8_t d2)   /* the arrangement playing: as play_emit plays */
{
    uint32_t kind = st & 0xF0u, hist = ov.on ? TO_HIST : 0u;
    (void)ctx;
    if (kind == 0x80u || kind == 0x90u || kind == 0xA0u)
        d1 = (uint8_t)take_note(d1);     /* (in the scale and key now set, as the take's own notes) */
    bus(st, d1, d2, TO_SYNTH | TO_OUT | FROM_TAKE | hist);
}
static void arr_bend(void *ctx, uint8_t ch, float semis)   /* (0.22) tuned: a part's bend, to the synths (48) and to MPE
                                                            * OUT (BEND's range) apart */
{
    (void)ctx;
    bend_split(ch, semis, ov.on ? TO_HIST : 0u);
    tune_bent |= (uint16_t)(1u << ch);
    if (tune_shown())                    /* (the screen's reading, as it plays) */
        arr_redraw();
}
static void arr_learn_pick(void)         /* the version kept: the taste moves toward it, away from the others */
{
    float w[ARR_NFEAT], w0[ARR_NFEAT];
    const float *rej[ART_VERSIONS];
    uint32_t v, n = 0, f;
    if (arr_tk.nver < 2u)
        return;
    for (v = 0; v < arr_tk.nver; v++)
        if (v != arrg.ver)
            rej[n++] = arr_tk.features[v];
    arr_weights(w);
    arr_learn(w, arr_tk.features[arrg.ver], rej, n, 0.15f);
    arr_default_weights(w0);
    for (f = 0; f < ARR_NFEAT; f++) {
        float d = (w[f] - w0[f]) * 1000.0f;
        set.arr_taste[f] = (int16_t)(d > 32767.0f ? 32767 : d < -32767.0f ? -32767 : (int32_t)(d + (d < 0 ? -0.5f : 0.5f)));
    }
    if (set.arr_picks < 0xFFFFu)
        set.arr_picks++;
    set_dirty = 1;
}
static void take_play(uint32_t at);
static void arr_section_step(int32_t d)  /* K3: the section */
{
    int32_t want = arrg.want;
    int r;
    if (!want && d > 0)                  /* (from OFF: the one chosen last first) */
        want = set.arr_sec ? set.arr_sec : 1;
    else
        want = clamp(want + d, 0, 3);
    if (want == arrg.want)
        return;
    if (!take.count) {
        app_say("SECTION", "NO RECORDING");
        return;
    }
    if (ov.on || ov.armed) {
        app_say("SECTION", "NOT WHILE OVERDUBBING");
        return;
    }
    arrg.replay = arrg.replay || player.playing;
    if (player.playing)
        rec_play_stop(&player, play_emit, 0);
    if (!want) {                         /* the recording as it was */
        if (arrg.sec)
            take_dirty = arrg.was_dirty;
        arrg.sec = arrg.want = arrg.busy = 0;
        app_say("SECTION", "OFF: AS RECORDED");
        if (arrg.replay)
            arrg.replay = 0, take_play(plat_ms());
        arr_redraw();
        return;
    }
    if (!arrg.sec)
        arrg.was_dirty = take_dirty;
    arrg.sec = 0;                        /* (nothing heard arranged until it is done) */
    r = art_split(&arr_tk, &take, 60000u / (set.arp_bpm ? set.arp_bpm : 120u), arr_work.raw);
    if (r != ART_OK) {
        take_dirty = arrg.was_dirty;
        arrg.want = arrg.busy = 0;
        app_say("SECTION", r == ART_ERR_NO_CHORDS ? "NO CHORDS UNDER THE LINE" : "NO LINE");
        if (arrg.replay)
            arrg.replay = 0, take_play(plat_ms());
        return;
    }
    art_begin(&arr_tk, ARR_SECS[want - 1]);
    arrg.want = (uint8_t)want, arrg.busy = 1;
    set.arr_sec = (uint8_t)want, set_dirty = 1;
    app_say("ARRANGING", ARR_SEC_N[want]);
    arr_redraw();
}
static void arr_tick(void)               /* app_frame: a chunk at a time */
{
    float w[ARR_NFEAT];
    char t[24];
    if (!arrg.busy)
        return;
    arr_weights(w);
    if (art_step(&arr_tk, w, ARR_SEED, &arr_work.s, arr_res) > 0)
        return;
    arrg.busy = 0, arrg.sec = arrg.want;
    if (arrg.ver >= arr_tk.nver)
        arrg.ver = 0;
    take_changed();                      /* (the slot does not hold this yet: SAVE keeps it) */
    t[0] = 0;
    text_cat(t, ARR_SEC_N[arrg.sec]);
    text_cat(t, arr_tk.nver > 1u ? ": VERSIONS 1-" : ": ONE VERSION");
    if (arr_tk.nver > 1u) {
        char n[2] = {(char)('0' + arr_tk.nver), 0};
        text_cat(t, n);
    }
    app_say(arr_tk.lost ? "ARRANGED (PART)" : "ARRANGED", t);
    if (arrg.replay)
        arrg.replay = 0, take_play(plat_ms());
    arr_redraw();
}
static void arr_version_step(int32_t d)  /* K4: the version heard */
{
    char t[24];
    int32_t v;
    if (!arr_heard()) {
        app_say("VERSION", arrg.busy ? "ARRANGING" : "K3: A SECTION FIRST");
        return;
    }
    v = clamp((int32_t)arrg.ver + d, 0, (int32_t)arr_tk.nver - 1);
    if (v == arrg.ver)
        return;
    arrg.ver = (uint8_t)v;
    if (player.playing)
        art_play_version(&arr_pl, arrg.ver, arr_out, 0);
    t[0] = (char)('1' + v), t[1] = 0;
    if (arr_tk.lean[v] < ARR_NTECH) {    /* (the technique it leans on, as the suite names it, in capitals) */
        char *c;
        text_cat(t, ": MORE ");
        text_cat(t, ARR_TECH_NAMES[arr_tk.lean[v]]);
        for (c = t; *c; c++)
            if (*c >= 'a' && *c <= 'z')
                *c = (char)(*c - 'a' + 'A');
    }
    app_say("VERSION", t);
    arr_redraw();
}

static void take_load(void)              /* the current slot's take into RAM (none: an empty take) */
{
    arr_forget();
    int n = takes_size(set.slot);
    const uint8_t *p = takes_data(set.slot);
    rec_unlock(&hist);                   /* a capture not saved is let go */
    mvane_zero(&take, sizeof take);
    ov.has_undo = 0, ov.layers = 0;
    if (n > 0 && p && rec_load(&take, p, (uint32_t)n) != 0)
        take.count = 0;
    take_dirty = 0;
}

static uint8_t take_pending;             /* (0.18) SAVE while the recording played: kept as soon as it stops */
/* the take's words to keep, a chunk at a time: as they are, or (0.21) as the arrangement heard plays them */
static struct { uint32_t i; uint8_t arr; } tkw;
static void tw_start(void)
{
    tkw.i = 0, tkw.arr = (uint8_t)arr_heard();
    if (tkw.arr)
        art_words_start(&arr_wd, &arr_tk, arrg.ver, &take), art_play_tune(&arr_wd.p, tune_opts(), 0);   /* (as heard:
                                                                 * kept as bends in the synths' range, 48) */
}
static uint32_t tw_next(uint32_t *out, uint32_t max)
{
    uint32_t k = 0;
    if (tkw.arr)
        return art_words_next(&arr_wd, out, max);
    for (; k < max && tkw.i < take.count; k++)
        out[k] = rec_word(&take, tkw.i++);
    return k;
}
static int take_save(void)               /* the RAM take into the current slot */
{
    uint32_t head[REC_HEAD_WORDS], chunk[128], crc, i, k, n = take.count;
    int arranged = arr_heard();
    if (!MVY_TAKE_FLASH)
        return take_dirty = 0, 0;        /* kept in RAM (in the history): nowhere to save it */
    if (arranged)                        /* (its words counted first: the header has their number) */
        for (tw_start(), n = 0; (k = tw_next(chunk, 128u)) != 0;)
            n += k;
    rec_file_head(&take, head);
    head[2] = n;
    crc = rec_crc32(0, (const uint8_t *)head, sizeof head);   /* the FM-1 and the host are little-endian */
    for (tw_start(); (k = tw_next(chunk, 128u)) != 0;)   /* through a small buffer: the take is not one array */
        crc = rec_crc32(crc, (const uint8_t *)chunk, 4u * k);
    if (takes_begin(set.slot, 4u * (REC_HEAD_WORDS + n)) || takes_write(0, head, sizeof head))
        return -1;
    for (tw_start(), i = 0; (k = tw_next(chunk, 128u)) != 0; i += k)
        if (takes_write(4u * (REC_HEAD_WORDS + i), chunk, 4u * k))
            return -1;
    if (takes_commit(crc))
        return -1;
    if (arranged)                        /* (0.21) the version kept: the taste learns from the pick */
        arr_learn_pick();
    old_take = 0;
    take_load();                         /* from the flash now: the history is free again */
    return 0;
}

void app_init(void)
{
    settings_load();
    arp_pg = 0, rhy_pg = 0;              /* (the layers open on their first page; the host's reboot keeps statics) */
    phones_apply();
    sq_forget();
    set_p_get(knob);                     /* (the settings' YARD values, ONSET's two with them) */
    synth_wind_buffer(wind_buf, SYNTH_WIND_BUF);
    synth_init(knob);
    rec_init(&hist, hist_buf, HIST_WORDS);
    hist.sleep_ms = SLEEP_MS;
    if (set.slot >= TAKE_SLOTS)
        set.slot = 0;
#if MVY_TAKE_FLASH
    if (!takes_init()) {                 /* no slots yet: 0.4's take, if there is one, waits in the history for SAVE
                                          * (copied: its flash is where the first save writes) */
        int n = plat_file_size(&OLD_TAKEF);
        const uint8_t *p = plat_file_data(&OLD_TAKEF);
        rec_take old;
        if (n > 0 && p && rec_load(&old, p, (uint32_t)n) == 0 && old.count && old.count <= HIST_WORDS) {
            uint32_t i;
            for (i = 0; i < old.count; i++)
                hist_buf[i] = rec_word(&old, i);
            hist.head = old.count;
            mvane_zero(&take, sizeof take);
            take.ring = &hist, take.start = 0, take.nring = take.count = old.count;
            take.duration_ms = old.duration_ms;
            hist.lock = 0, hist.locked = 1;
            take_dirty = old_take = 1;
        }
    } else
#endif
        take_load();
    plat_usb_audio_full(set.usb_full);
    synth_mode(set.play & 1u, set.play >> 1);
    clp_init();
    yard_bank_load();
    plist_build();
    sound_from_store();
    if (plat_cpu2_set(1) == 0) {         /* the second core renders half the voices, Clipper's or YARD's */
        clp_cores(2u);
        synth_cores(plat_cpu2_run, plat_cpu2_wait);
    } else
        clp_cores(1u);
    synth_clock(plat_ticks24, PLAT_TICKS_PER_US);   /* (0.19: each core's share, CORES on EDIT's last page) */
    clp_mode(set.play & 1u, set.play >> 1);
    sound_apply();
    glide_engines_to(TO_SYNTH);          /* (the start: nothing in the history) */
}

/* ---------------------------------------------------------------- helpers --- */
static const char *const NOTE_N[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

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

static void time_text(uint32_t ms, char *b)   /* m:ss, or seconds and tenths under a minute ("8.4 S") */
{
    uint32_t s = ms / 1000u;
    char t[12];
    b[0] = 0;
    if (ms < 60000u) {
        int_text((int32_t)s, b);
        t[0] = '.', t[1] = (char)('0' + ms % 1000u / 100u), t[2] = 0;
        text_cat(b, t);
        text_cat(b, " S");
        return;
    }
    int_text((int32_t)(s / 60u), b);
    text_cat(b, ":");
    t[0] = (char)('0' + s % 60u / 10u), t[1] = (char)('0' + s % 10u), t[2] = 0;
    text_cat(b, t);
}

/* ------------------------------------------------------------------- play --- */
static struct {
    char msg[2][24];
    uint32_t msg_until;
    uint32_t keys, btn;
    uint8_t vel[NKEYS], prs[NKEYS], prs_sent[NKEYS];
    uint32_t prs_at[NKEYS];
    uint8_t key_ch[NKEYS], key_note[NKEYS];
    uint32_t key_seq[NKEYS];             /* (0.20) the order the keys went down (the legato glide's mono: the latest) */
    uint32_t key_at[NKEYS];              /* (0.20) when each went down (the legato glide's poly: held a while) */
    int32_t chord_key;                   /* the key whose chord sounds (-1 none; held by HOLD: still set) */
    /* the black keys as Coral Flower's Lock: keys pressed together latch together (the qualities bank merges them:
     * chord_build_qualities; the other bank takes the last); the only latched key tapped again unlatches, and the
     * white keys play single notes. qheld the keys down, qgest the press under way, qlatch the latched set */
    uint16_t qheld, qgest, qlatch;
    uint8_t yfx;                         /* YARD's pages: 0 DETUNE SUB RES PLUCK, 1 WAVE PW NOISE FILTER, 2 ONSET, 3 TABLE
                                          * (SELECT) */
    uint8_t cedit;                       /* a Clipper sound's editing: 0 ENGINE 1-4, 1 ENGINE 5-8, 2 ENVELOPE (SELECT) */
    uint8_t qtoggle;
    uint32_t qstamp[CHORD_BANK], qclock;
    uint8_t chord_degree, chord_vel, hold;
    int8_t chord_lift;
    uint8_t chord_n, chord_note[CHORD_MAX + 1u], chord_ch[CHORD_MAX + 1u];
    chord_voicing prev;
    uint8_t have_prev;
    char chord_name[16];
    uint32_t rec_t, save_t;              /* (save_t: SAVE pressed on a sound's layer: a tap or a hold, 0.17) */
    uint32_t link;
    uint32_t hist_ms, hist_at;
    uint32_t slot_warn;                  /* when a slot change last warned of an unsaved take */
    int8_t held, latched;                /* the layer button held, the layer a tap left open (-1: none) */
    uint32_t resound_at;                 /* a held chord sounds again on the new sound then (0: none) */
    uint8_t held_used;                   /* a knob turned while it was held: no tap */
    uint32_t knob_at[NE];                /* when each encoder last turned (its label lit) */
    uint8_t redraw;
} ui;
static void arr_redraw(void) { ui.redraw = 1; }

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

static int32_t out_note(int32_t n) { return clamp(n + 12 * set.octave, 0, 127); }

/* The legato glide (0.20; MPE glide, 0.11, made the only glide). A note that comes while another still sounds, legato,
 * starts on its own channel bent to the pitch of the note it comes from, and the bend eases back to 0 over GLIDE: a
 * chord's moving voices from the notes they take over (the nearest pairs; SPREAD: the lowest fastest, the highest up
 * to four times slower), a key pressed while others are held from one of theirs (mono: the latest; poly: the
 * nearest), an ARP step from the one before while it still sounds (GATE 100%, or a rest that lets it ring). HOLD's
 * chord sounds on, so the next one is legato. A detached note, nothing sounding before it, does not glide. The bend
 * is MIDI, so YARD, WINDCORE, every Clipper engine and an MPE synth on MPE OUT glide alike, and a take keeps the
 * gesture. The engines' own glide is off (CC5 0): theirs glided where they could, not where the playing was legato
 * (YARD's and Clipper's poly glide took a free voice, so a note played over a held one never glided and a detached
 * one did; WINDCORE had none; the maintainer 2026-12-03: "glide should happen anytime legato is involved") */
#define GL_N (CHORD_MAX + 1u)
static struct {
    uint8_t ch, on, hist;                /* hist: TO_HIST, or 0 (its note not recorded: an ARP step under a take) */
    int16_t off;                         /* the bend's start, in 1/64 semitone (0 at the end) */
    uint32_t t0, dur, last;
} gl[GL_N];
static uint8_t gl_from[GL_N], gl_nfrom, gl_src[GL_N];
static int glide_on(void) { return knob[SP_GLIDE] != 0u; }
static int32_t glide_range(void)          /* the widest glide: the synths' bend range, 48 (0.20: whatever BEND is; MPE OUT
                                          * sends a glide wider than BEND from BEND's end, the rest of the way at once) */
{
    return 48;
}
static uint32_t glide_ms(void)           /* GLIDE's time, as the synths have it: 5 ms .. 2 s (0: none) */
{
    uint32_t g = knob[SP_GLIDE];
    return g ? (uint32_t)(5.0f * fm_exp2f((float)g * (8.6f / 127.0f))) : 0u;
}
static void gl_bend(uint32_t ch, int32_t off64, uint32_t hist)   /* a channel's bend, off64 / 64 semitones: the synths (48 a full
                                                   * bend, as theirs) and MPE OUT (its range) apart */
{
    int32_t in = 8192 + off64 * 8192 / (48 * 64), out = 8192 + off64 * 8192 / ((int32_t)bend_now() * 64);
    if (tune_c[ch] != 0.0f) {            /* (0.22) the note tuned (CHORDS): its offset under the glide */
        bend_split(ch, (float)off64 * (1.0f / 64.0f) + tune_c[ch] * 0.01f, hist);
        return;
    }
    in = clamp(in, 0, 16383), out = clamp(out, 0, 16383);
    bus(0xE0u | ch, (uint32_t)in & 0x7Fu, (uint32_t)in >> 7, TO_SYNTH | hist);
    if (set.mpe_out)                     /* (MPE OUT off: one channel out, so no note's own bend; the synth there glides
                                          * as it does) */
        bus(0xE0u | ch, (uint32_t)out & 0x7Fu, (uint32_t)out >> 7, TO_OUT);
}
static void glide_engines_to(uint32_t to)   /* the engines' own glide: none, the legato glide is the glide (CC5 0:
                                             * recorded, at the start) */
{
    synth_set(SP_GLIDE, 0u);
    bus(0xB0u, SYNTH_CC_GLIDE, 0u, to);
}
static void gl_start(uint32_t ch, int32_t semis, uint32_t dur, uint32_t to)   /* channel ch bent semis from its note
                                                                  * (its note to come), eased back to 0 over dur ms; 0:
                                                                  * not bent. to: the note's bus (recorded as it is) */
{
    uint32_t k, at = GL_N, had = 0, hist = to & TO_HIST;
    for (k = 0; k < GL_N; k++)           /* (a glide still on this channel: replaced) */
        if (gl[k].on && gl[k].ch == ch)
            gl[k].on = 0, had = gl[k].hist | 1u;
    for (k = 0; k < GL_N && at == GL_N; k++)
        if (!gl[k].on)
            at = k;
    if (!semis || !dur || at == GL_N || mvane_abs(semis) > glide_range()) {
        if (had)
            gl_bend(ch, 0, had & TO_HIST);
        return;
    }
    gl[at].ch = (uint8_t)ch, gl[at].on = 1, gl[at].hist = (uint8_t)hist, gl[at].off = (int16_t)(semis * 64);
    gl[at].t0 = gl[at].last = plat_ms(), gl[at].dur = dur;
    gl_bend(ch, semis * 64, hist);
}
static void glide_tick(void)             /* main loop: each gliding voice's bend, every 8 ms, eased back to 0 */
{
    uint32_t k, now = plat_ms();
    for (k = 0; k < GL_N; k++) {
        uint32_t t;
        float x;
        if (!gl[k].on)
            continue;
        t = now - gl[k].t0;
        if (t >= gl[k].dur) {
            gl[k].on = 0;
            gl_bend(gl[k].ch, 0, gl[k].hist);
            continue;
        }
        if (now - gl[k].last < 8u)
            continue;
        gl[k].last = now;
        x = (float)t / (float)gl[k].dur;
        x = 1.0f - x * x * (3.0f - 2.0f * x);   /* (smoothstep: leaves gently, arrives gently) */
        gl_bend(gl[k].ch, (int32_t)((float)gl[k].off * x), gl[k].hist);
    }
}

static void chord_release(void)
{
    uint32_t i;
    ch_rd_ms = plat_ms();                /* (TUNING: the silence counts from here) */
    for (i = 0; i < ui.chord_n; i++)
        bus(0x80u | ui.chord_ch[i], ui.chord_note[i], 0, LIVE);
    ui.chord_n = 0;
    ui.chord_key = -1;
    bus(0xD0u, 0, 0, LIVE);
    ui.redraw = 1;
}

/* a pitch class (or a note) to the nearest tone of the scale, down on a tie (Coral Flower's: C# to C in C major) */
static uint32_t scale_snap(uint32_t note)
{
    uint16_t mask = scale_mask();
    uint32_t d;
    for (d = 0; d < 12u; d++) {
        if (note >= d && mask >> ((note - d + 12u - set.tonic) % 12u) & 1u)
            return note - d;
        if (mask >> ((note + d + 12u - set.tonic) % 12u) & 1u)
            return note + d;
    }
    return note;
}

/* the black keys' qualities in effect: those of the press under way while keys are down, else the latched set */
static uint16_t qual_eff(void) { return ui.qheld ? ui.qgest : ui.qlatch; }
static uint32_t qual_order(uint16_t eff, uint8_t *q)   /* eff's keys, oldest pressed first */
{
    uint32_t n = 0, i, j;
    for (i = 0; i < CHORD_BANK; i++)
        if (eff >> i & 1u)
            q[n++] = (uint8_t)i;
    for (i = 1; i < n; i++)
        for (j = i; j > 0 && ui.qstamp[q[j - 1u]] > ui.qstamp[q[j]]; j--) {
            uint8_t t = q[j];
            q[j] = q[j - 1u], q[j - 1u] = t;
        }
    return n;
}
static void qual_label(char *t)          /* M7, M6+M9, m7+S4 ..., NOTE (none latched) */
{
    uint8_t q[CHORD_BANK];
    uint32_t i, n = qual_order(qual_eff(), q);
    t[0] = 0;
    if (!n || !set.bank) {
        text_cat(t, n ? CHORD_TYPE_NAMES[set.type] : "NOTE");
        return;
    }
    for (i = 0; i < n && i < 3u; i++) {
        if (i)
            text_cat(t, "+");
        text_cat(t, CHORD_TYPE_NAMES[CHORD_BANK + q[i]]);
    }
}
static uint32_t qual_leds(void)          /* the qualities in effect, lit on their black keys */
{
    static const uint8_t BK[11] = PLAT_BLACK_KEYS;
    uint32_t i, m = 0;
    uint16_t eff = qual_eff();
    for (i = 0; i < CHORD_BANK; i++)
        if (eff >> i & 1u)
            m |= 1u << BK[i];
    return m;
}
static void chord_sound(void);
static void qual_key(uint32_t i, int down)   /* a black key (quality i) down or up: Coral Flower's Lock */
{
    uint16_t bit = (uint16_t)(1u << i), was = qual_eff();
    char t[24];
    if (down) {
        if (!ui.qheld) {                 /* a new press: it replaces the latch when let go */
            ui.qtoggle = (uint8_t)(ui.qlatch == bit);
            ui.qgest = bit;
        } else {
            ui.qgest |= bit;
            ui.qtoggle = 0;
        }
        ui.qheld |= bit;
        ui.qstamp[i] = ++ui.qclock;
        set.type = (uint8_t)(set.bank * CHORD_BANK + i);   /* (the last pressed: the other bank's, and the settings') */
        set_dirty = 1;
    } else {
        ui.qheld &= (uint16_t)~bit;
        if (!ui.qheld) {
            ui.qlatch = ui.qtoggle ? 0 : ui.qgest;
            ui.qgest = 0;
            ui.qtoggle = 0;
        }
    }
    if (qual_eff() != was || down) {
        if (ui.chord_n)
            chord_sound();
        qual_label(t);
        app_say("TYPE", t);
    }
}

/* the chord on ui.chord_degree with the current type, scale and voicing, from what sounds now */
static void chord_sound(void)
{
    uint32_t i, j, nn = 0;
    uint8_t notes[CHORD_MAX + 1u], chs[CHORD_MAX + 1u];
    /* QUANT (as Coral Flower's): OFF, the roots chromatic from the tonic (a semitone a key); BASIC, the roots the
     * scale's degrees; FULL, the chord's tones too, each to the nearest tone of the scale (the qualities diatonic) */
    uint16_t mask = scale_mask(), eff = qual_eff();
    const int_options *tuned = tune_opts();
    uint8_t q[CHORD_BANK];
    uint32_t nq = qual_order(eff, q);
    chord_pcs c = set.bank && nq ? chord_build_qualities(set.quant ? mask : 0xFFFu, set.tonic, ui.chord_degree, q, nq,
                                                         set.voices)
                                 : chord_build(set.quant ? mask : 0xFFFu, set.tonic, ui.chord_degree, set.type, set.voices);
    chord_voicing v;
    if (set.quant == 2u)
        for (i = 0; i < c.n; i++)
            c.pc[i] = (uint8_t)scale_snap(c.pc[i]);
    if (!eff) {                          /* no quality latched: the degree's root alone, rising with the keys from the
                                          * tonic near middle C (Coral Flower's single notes); what sounded glides to it */
        int32_t tn = 60 + (int32_t)set.tonic - (set.tonic > 6u ? 12 : 0);
        notes[nn++] = (uint8_t)out_note(tn + (int32_t)((c.root + 12u - set.tonic) % 12u) + ui.chord_lift);
    } else {
        if (!chord_voice(c, set.style, ui.chord_lift, ui.have_prev ? &ui.prev : 0, &v))
            return;
        ui.prev = v;
        ui.have_prev = 1;
        if (set.bass)
            notes[nn++] = (uint8_t)out_note(v.bass);
        for (i = 0; i < v.n; i++)
            notes[nn++] = (uint8_t)out_note(v.upper[i]);
    }
    if (glide_on()) {                    /* what the new notes glide from: what sounds and is not kept (a chord let go:
                                          * nothing, the next one is detached) */
        uint32_t k;
        gl_nfrom = 0;
        if (ui.chord_n) {
            gl_nfrom = 0;
            for (i = 0; i < ui.chord_n; i++) {
                int keep = 0;
                for (j = 0; j < nn; j++)
                    keep |= notes[j] == ui.chord_note[i];
                if (!keep)
                    gl_from[gl_nfrom++] = ui.chord_note[i];
            }
        }
        for (k = 0; k < GL_N; k++)       /* (a voice still gliding: its channel let go below, at its new note) */
            if (gl[k].on) {
                gl[k].on = 0;
                gl_bend(gl[k].ch, 0, gl[k].hist);
            }
    }
    if (tuned) {                         /* (0.22) TUNING: the chord read from the last, around the notes kept (where
                                          * they sound: they are not bent again) */
        uint16_t m = 0;
        uint32_t now = plat_ms();
        int_prev pv;
        int fresh = !ch_rd_ok || (!ui.chord_n && now - ch_rd_ms > TUNE_FRESH_MS), kept = 0;
        for (j = 0; j < nn; j++)
            m |= (uint16_t)(1u << notes[j] % 12u);
        if (fresh)                       /* (nothing to read from: the notes kept, if any, alone; TUNING just set) */
            mvane_zero(&pv, sizeof pv), pv.root = (uint8_t)(c.root % 12u);
        else
            int_prev_of(&pv, &ch_rd);
        for (i = 0; i < ui.chord_n; i++)
            for (j = 0; j < nn; j++)
                if (notes[j] == ui.chord_note[i]) {
                    uint16_t b = (uint16_t)(1u << ui.chord_note[i] % 12u);
                    pv.off[ui.chord_note[i] % 12u] = tune_c[ui.chord_ch[i]], pv.mask |= b, pv.held |= b, kept = 1;
                }
        int_read(c.root % 12u, m, fresh && !kept ? 0 : &pv, tuned, &ch_rd);
        ch_rd_ok = 1, ch_rd_ms = now;
    }
    /* common tones hold; the voices that leave are released first, so the new ones glide from them */
    for (i = 0; i < ui.chord_n; i++) {
        int keep = 0;
        for (j = 0; j < nn; j++)
            keep |= notes[j] == ui.chord_note[i];
        if (!keep)
            bus(0x80u | ui.chord_ch[i], ui.chord_note[i], 0, LIVE);
    }
    {                                    /* MPE glide: which left note each new one comes from, the closest pairs
                                          * first across the whole chord (gl_src: its index in gl_from, or GL_N) */
        uint32_t k, a, b;
        uint8_t used[GL_N] = {0};
        for (j = 0; j < GL_N; j++)
            gl_src[j] = GL_N;
        for (k = 0; k < nn && glide_on(); k++) {
            int32_t bd = 999;
            uint32_t bj = GL_N, bk = GL_N;
            for (a = 0; a < nn; a++) {
                int held = 0;
                for (i = 0; i < ui.chord_n; i++)
                    held |= ui.chord_note[i] == notes[a];
                if (held || gl_src[a] < GL_N)
                    continue;
                for (b = 0; b < gl_nfrom; b++) {
                    int32_t x = mvane_abs((int32_t)gl_from[b] - (int32_t)notes[a]);
                    if (!used[b] && gl_from[b] && x < bd && x <= glide_range())
                        bd = x, bj = a, bk = b;
                }
            }
            if (bj == GL_N)
                break;
            gl_src[bj] = (uint8_t)bk, used[bk] = 1;
        }
    }
    for (j = 0; j < nn; j++) {
        int held = -1;
        for (i = 0; i < ui.chord_n; i++)
            if (ui.chord_note[i] == notes[j])
                held = (int)i;
        if (held >= 0)
            chs[j] = ui.chord_ch[held];
        else {
            chs[j] = (uint8_t)mpe_channel();
            if (tuned) {                 /* its pitch in the chord's series, before it sounds (and under its glide) */
                tune_c[chs[j]] = int_offset(&ch_rd, notes[j] % 12u, tuned);
                gl_bend(chs[j], 0, TO_HIST);
            }
            if (glide_on()) {            /* bent to the note it comes from (gl_src), before it sounds */
                uint32_t k, best = gl_src[j], rank = 0;
                int32_t d = best < GL_N ? (int32_t)gl_from[best] - (int32_t)notes[j] : 0;
                uint32_t span = nn > 1u ? nn - 1u : 1u;
                for (k = 0; k < nn; k++)  /* its place among the chord's notes, low to high: its time (SPREAD) */
                    rank += notes[k] < notes[j];
                gl_start(chs[j], d, glide_ms() + glide_ms() * 3u * set.spread * rank / (127u * span), LIVE);
            }
            bus(0x90u | chs[j], notes[j], ui.chord_vel, LIVE);
        }
    }
    for (j = 0; j < nn; j++)
        ui.chord_note[j] = notes[j], ui.chord_ch[j] = chs[j];
    ui.chord_n = (uint8_t)nn;
    if (eff)
        chord_name(c, ui.chord_name);
    else {
        static const char *const NN[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
        ui.chord_name[0] = 0;
        text_cat(ui.chord_name, NN[c.root % 12u]);
    }
    ui.redraw = 1;
}

static void chord_key_down(uint32_t k, uint32_t vel)
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS, BK[11] = PLAT_BLACK_KEYS;
    uint32_t i, n = chord_scale_size(scale_mask());
    if (k == HOLD_KEY) {                 /* HOLD: chords keep sounding after their key; again, they stop */
        ui.hold ^= 1u;
        if (!ui.hold && ui.chord_key >= 0 && !(ui.keys >> ui.chord_key & 1u))
            chord_release();
        app_say("HOLD", ui.hold ? "ON" : "OFF");
        return;
    }
    for (i = 0; i < CHORD_BANK; i++)     /* a black key: the chord's quality (qual_key); what sounds takes it at once */
        if (BK[i] == k) {
            qual_key(i, 1);
            return;
        }
    for (i = 0; i < 16u; i++)            /* a white key: a degree (QUANT OFF: a semitone), higher up the keyboard */
        if (WK[i] == k) {
            uint32_t lift;
            if (!set.quant) {            /* chromatic: the tonic on the fifth key (Coral Flower's layout) */
                int32_t st = (int32_t)i - 4;
                ui.chord_degree = (uint8_t)((st + 24) % 12);
                ui.chord_lift = (int8_t)(st < 0 ? -12 : st >= 12 ? 12 : 0);
            } else {
                lift = i / (n ? n : 7u);
                ui.chord_degree = (uint8_t)(i % (n ? n : 7u));
                ui.chord_lift = (int8_t)(12 * (lift > 2u ? 2u : lift));
            }
            ui.chord_vel = (uint8_t)vel;
            ui.chord_key = (int32_t)k;
            chord_sound();
        }
}

static void arp_handover(uint32_t on)    /* (arp_set) what sounds stops; what is held plays again on the other side */
{
    int32_t ck = ui.chord_key;
    int keep = set.mode && ck >= 0 && (ui.hold || (ui.keys >> (uint32_t)ck & 1u));
    uint32_t keys = set.mode ? 0u : ui.keys, k, ch;
    static uint8_t tvel[16][128];        /* (0.17.1) the recording's notes in the ARP: their velocity, to play again */
    mvane_zero(tvel, sizeof tvel);
    for (k = 0; k < arp.n; k++)
        if (arp.take[k])
            tvel[arp.ch[k] & 15u][arp.note[k] & 127u] = arp.vel[k];
    all_off();
    arp_clear();
    /* (0.17.1) the notes the recording holds now: off where they sound, then on again on the other side (into the ARP
     * if its SOURCE takes them, else to the synth), never recorded again; their velocity, the ARP's or 100 */
    arp.on = 0;
    for (ch = 0; ch < 16u; ch++)
        for (k = 0; k < 128u; k++)
            if (player.playing && player.held[ch][k >> 3] >> (k & 7u) & 1u)
                bus(0x80u | ch, pl_map[ch][k] ? pl_map[ch][k] - 1u : k, 0, TO_SYNTH | TO_OUT | FROM_TAKE);
    arp.on = (uint8_t)on;
    for (ch = 0; ch < 16u; ch++)
        for (k = 0; k < 128u; k++)
            if (player.playing && player.held[ch][k >> 3] >> (k & 7u) & 1u) {
                uint32_t m = pl_map[ch][k] ? pl_map[ch][k] - 1u : k;
                bus(0x90u | ch, m, tvel[ch][m] ? tvel[ch][m] : 100u, TO_SYNTH | TO_OUT | FROM_TAKE);
            }
    if (keep) {
        ui.chord_key = ck;
        chord_sound();
    }
    for (k = 0; k < NKEYS; k++)
        if (keys >> k & 1u)
            bus(0x90u | ui.key_ch[k], ui.key_note[k], ui.vel[k] ? ui.vel[k] : 100u, LIVE);
}
static void all_off(void)
{
    uint32_t k;
    arp_silence();
    for (k = 0; k < NKEYS; k++)
        if (ui.keys >> k & 1u && !set.mode)
            bus(0x80u | ui.key_ch[k], ui.key_note[k], 0, LIVE);
    chord_release();
}

/* a change of key, scale or voicing: a sounding chord follows it; otherwise nothing sounds across it */
static void harmony_changed(void)
{
    if (set.mode && ui.chord_n)
        chord_sound();
    else
        all_off();
    set_dirty = 1;
}

static void knob_set(uint32_t which, uint32_t cc, int32_t v, const char *name);
static void turn_knob(uint32_t which, uint32_t cc, int32_t e, const char *name)
{
    knob_set(which, cc, clamp((int32_t)synth_param(which) + e * 2, 0, 127), name);
}
static void knob_set(uint32_t which, uint32_t cc, int32_t v, const char *name)   /* a YARD value to v, recorded */
{
    char t[8];
    if (v == (int32_t)synth_param(which))
        return;
    synth_set(which, (uint32_t)v);       /* at once, for the screen; the event follows on the bus */
    knob[which] = (uint8_t)v;
    bus(0xB0u, cc, (uint32_t)v, LIVE);   /* the master channel: recorded, so a take replays it */
    set_dirty = 1;
    int_text(v, t);
    app_say(name, t);
}

static void capture(uint32_t gap)
{
    char t[16];
    if (player.playing)
        rec_play_stop(&player, play_emit, 0);
    ov.has_undo = 0, ov.layers = 0;
    if (!rec_capture(&hist, plat_ms(), gap, &take)) {
        app_say("HISTORY", "EMPTY");
        return;
    }
    take_changed();
    arr_forget();
    time_text(take.duration_ms, t);
    app_say(gap ? "PHRASE" : "ALL", t);
}

static void ov_off(void)                 /* overdub over: the history sleeps again */
{
    ov.armed = ov.on = ov.ending = 0;
    hist.sleep_ms = SLEEP_MS;
}
static void ov_lock(void)                /* the undo's words kept too, if they are in the history and older */
{
    if (ov.has_undo && ov.undo.ring && take.ring && ov.undo.start - (hist.head - rec_count(&hist)) <
        take.start - (hist.head - rec_count(&hist)))
        hist.lock = ov.undo.start, hist.locked = 1;
}
/* (0.17: "the overdub should start right away instead of waiting for the next loop") REC while it loops: the
 * overdub from now. What the pass has played so far is copied into the history after the mark (rec_mark_splice), so
 * the pass captured at its end is whole, from its top. Right at the end of a pass, or with no room: from the next */
static void ov_start_now(void)
{
    uint32_t now = plat_ms(), at = now - player.start_ms, m;
    if (!player.playing || at >= take.duration_ms) {
        ov.armed = 1;
        app_say("OVERDUB", "AT THE TOP");
        return;
    }
    m = rec_mark_splice(&hist, now, &take, player.pos, at);
    if (m == hist.head) {
        app_say("OVERDUB", "HISTORY FULL: SAVE");
        return;
    }
    ov.on = 1, ov.mark = m, hist.sleep_ms = 0;
    app_say("OVERDUB", "NOW");
}
static int arr_heard(void);
static void ov_rec_tap(void)             /* REC tapped while a take loops */
{
    if (!ov.on && !ov.armed && (arr_heard() || arrg.busy)) {   /* (0.21) its words are the take's, not the section's */
        app_say("OVERDUB", "SAVE THE SECTION FIRST");
        return;
    }
    if (ov.on) {
        ov.ending ^= 1u;
        app_say("OVERDUB", ov.ending ? "ENDS AT THE TOP" : "GOES ON");
    } else if (ov.armed) {               /* (waiting for the top: REC again, not at all) */
        ov.armed = 0;
        app_say("OVERDUB", "OFF");
    } else
        ov_start_now();
    ui.redraw = 1;
}
static void take_play(uint32_t at);
static void ov_undo(void)                /* REC held while a take loops: the take before the last layer */
{
    if (!ov.has_undo) {
        app_say("UNDO", "NOTHING");
        return;
    }
    rec_play_stop(&player, play_emit, 0);
    ov_off();
    take = ov.undo;
    arr_forget();
    ov.has_undo = 0;
    if (ov.layers)
        ov.layers--;
    if (take.ring)
        hist.lock = take.start, hist.locked = 1;
    take_changed();
    take_play(plat_ms());
    app_say("UNDO", "LAYER GONE");
}
/* a looping take at its end (the pass's, at b): the pass becomes the take if overdubbing; 1 if it did */
static int ov_pass_end(uint32_t b)
{
    int got = 0;
    if (ov.on) {
        rec_take nt;
        if (hist.full || !rec_capture_from(&hist, ov.mark, take.duration_ms, &nt)) {
            ov_off();
            app_say("OVERDUB", "HISTORY FULL: SAVE");
            if (take.ring)
                hist.lock = take.start, hist.locked = 1;
        } else {
            char t[8];
            ov.undo = take, ov.has_undo = 1;
            take = nt;
            arr_forget();
            ov_lock();
            take_changed(), got = 1;
            if (ov.layers < 99u)
                ov.layers++;
            int_text(ov.layers, t);
            app_say("LAYER", t);
        }
    }
    if (ov.ending)
        ov_off();
    if (ov.armed)
        ov.armed = 0, ov.on = 1, hist.sleep_ms = 0;   /* (the loop's time kept as it is: no sleep) */
    if (ov.on)
        ov.mark = rec_mark(&hist, b);
    return got;
}

static const char *sound_name(void)
{
    return cuser_on() ? cuser_name[(pl_now() & 0x0FFFu) % YB_N] : clp_on() ? clp_sound_name(clp_at()) : YARD_NOW.name;
}

/* a new sound: what sounds lets go first (the engine fades it out and the notes would be lost to it); a chord kept
 * by HOLD, or held under a finger, sounds again on the new sound once its switch is done (Clipper fades for 6 ms, and
 * only four notes wait meanwhile) */
static void sound_change_hold(void)
{
    rt_mark();
    /* (0.16: the ARP stopped on quick turns of PRESETS) a chord whose return is still due (a turn less than
     * 40 ms after the last) counts as held too; with the ARP on, what it holds stays (only what sounds stops) */
    int keep = set.mode && (ui.chord_n || ui.resound_at) && ui.chord_key >= 0
               && (ui.hold || (ui.keys >> ui.chord_key & 1u));
    int32_t ck = ui.chord_key;
    if (arp.on) {
        arp_silence();
        sound_apply();
        return;
    }
    all_off();
    sound_apply();
    if (keep) {
        ui.chord_key = ck;
        ui.resound_at = plat_ms() + 40u;
        if (!ui.resound_at)
            ui.resound_at = 1;
    }
}

/* PRESETS turned: a sound on or back; a fast turn, the next family's first sound (or this one's, then the one before):
 * YARD (mvane yard's own), CHORDS LIGHT, CHORDS, HITS LIGHT, HITS, LEADS, OTHER (clp_sound_family) */
static int32_t sound_fam(uint32_t s) { return s < plist_n ? (int32_t)pfam[s] : 0; }
static void sound_step(int32_t e)
{
    uint32_t ns = plist_n, s = set.sound;
    if (e > 4) {
        int32_t f = sound_fam(s);
        while (s + 1u < ns && sound_fam(s) == f)
            s++;
        if (sound_fam(s) == f)
            s = 0;                       /* (past the last family: back to the start) */
    } else if (e < -4) {
        int32_t f = sound_fam(s);
        if (s && sound_fam(s - 1u) == f) {   /* within a family: its first */
            while (s && sound_fam(s - 1u) == f)
                s--;
        } else {                         /* at a family's first: the one before's first */
            s = s ? s - 1u : ns - 1u;
            f = sound_fam(s);
            while (s && sound_fam(s - 1u) == f)
                s--;
        }
    } else
        s = (s + ns + (e > 0 ? 1u : ns - 1u)) % ns;
    set.sound = (uint16_t)s;
}
static void sound_taken(void)            /* the sound set.sound names, on: a YARD sound brings its parameters (GLIDE
                                          * stays the PLAY page's), said */
{
    uint32_t i;
    if (!clp_on())
        for (i = 0; i < SP_N; i++)
            if (i != SP_GLIDE) {
                uint32_t v = ycur()->p[i];
                if (i == SP_LEVEL && fac_level(fac_key()))   /* (0.17.1) a factory sound at the user's level */
                    v = (uint32_t)clamp((int32_t)(v ? v : 64u) + fac_level(fac_key()), (int32_t)SYNTH_LEVEL_LO,
                                        (int32_t)SYNTH_LEVEL_HI);
                synth_set(i, v), knob[i] = (uint8_t)v;
            }
    set_dirty = 1;
    sound_change_hold();
    app_say(fam_name(pfam[set.sound < plist_n ? set.sound : 0u]), sound_name());
}
static void sound_pick(int32_t e) { sound_step(e), sound_taken(); }   /* PRESETS (or SELECT, by family): the next */

/* (0.20) changes of sound in a take, a performance's gesture: a 0xC0 event whose two data bytes hold the sound's code
 * in 14 bits (data1 its top seven): PL_KIND's two bits over the index's twelve. The code, not the place in PRESETS'
 * list: a favourite added moves the places, never the codes. The history hears of every change, from whatever
 * cause (pc_log, the main loop: PRESETS, SELECT, a save, MIDI in, a take playing), so a capture's prefix starts on
 * the sound its notes were played with. The .mid files carry it as Bank Select and Program Change (web/take.js) */
static uint32_t pc_code14(uint16_t code) { return (uint32_t)(code >> 14) << 12 | (code & 0x0FFFu); }
static uint16_t pc_code16(uint32_t c14) { return (uint16_t)((c14 >> 12 & 3u) << 14 | (c14 & 0x0FFFu)); }
static void sound_by_code(uint16_t code) /* the sound of that code, if this FM-1 has it (a take from another may not) */
{
    uint32_t i;
    for (i = 0; i < plist_n && plist[i] != code; i++)
        ;
    if (i == plist_n || i == set.sound)
        return;
    set.sound = (uint16_t)i;
    sound_taken();
}
static void sound_by_place(uint32_t i)   /* MIDI in's Program Change without a bank: the place in PRESETS' list */
{
    if (i < plist_n && i != set.sound)
        set.sound = (uint16_t)i, sound_taken();
}
static uint16_t pc_logged = 0xFFFFu;     /* the sound the history last heard of (none yet: the first loop tells it) */
static void pc_log(void)                 /* main loop */
{
    uint16_t c = pl_now();
    if (c != pc_logged) {
        uint32_t x = pc_code14(c);
        pc_logged = c;
        rec_put(&hist, plat_ms(), 0xC0u, (uint8_t)(x >> 7), (uint8_t)(x & 0x7Fu));
    }
}

/* FX held, SAVE: the YARD sound as the knobs have it into the user's bank: over itself if it is a user sound, else
 * into the first free slot (USER n, mono as its source); the bank saved, the new one playing */
static void yard_bank_load(void);
static uint16_t sound_to_store(void);
static void rt_flash(void);
/* (0.18) SAVE on the RHYTHM layer: the rhythm playing, with its ROTATE ONSETS SHORT LONG ROT BY ONS TO, kept in your
 * list (in the settings record; the page names them). One of yours: kept again in its place; the same as one already
 * kept: that one chosen; fourteen kept: full */
static void rhy_store(void)
{
    uint32_t i = arp_rhy(), k, j, slot = RHY_USER_N, same;
    char t[24], nm[16];
    if (!i) {
        app_say("RHYTHM", "EVEN: NOTHING TO KEEP");
        return;
    }
    rhy_text(i, t);
    if (i <= RHY_STEPS) {
        for (k = 0; k < nrhy_user; k++) {   /* (the same text and values: already yours) */
            const uint8_t u = rhy_slot[k];
            same = set.rhy_user[u].rot == set.arp_rot && set.rhy_user[u].ons == set.arp_ons
                   && set.rhy_user[u].shrt == set.rhy_short && set.rhy_user[u].lng == set.rhy_long
                   && set.rhy_user[u].prot == set.rhy_prot && set.rhy_user[u].pons == set.rhy_pons;
            for (j = 0; same && j < 16u && t[j]; j++)
                same = set.rhy_user[u].text[j] == t[j];
            if (same && (j == 16u || !set.rhy_user[u].text[j])) {
                set.rhy = (uint8_t)(RHY_STEPS + 1u + k);
                rhy_name(set.rhy, nm);
                app_say("RHYTHM: LISTED", nm);
                return;
            }
        }
        for (k = 0; k < RHY_USER_N && slot == RHY_USER_N; k++)
            if (!set.rhy_user[k].text[0])
                slot = k;
        if (slot >= RHY_USER_N) {
            app_say("RHYTHMS", "14 KEPT: FULL");
            return;
        }
        for (k = 0; t[k]; k++)
            ;
        if (k > 16u) {
            app_say("RHYTHM", "TEXT TOO LONG");
            return;
        }
        mvane_zero(&set.rhy_user[slot], sizeof set.rhy_user[slot]);
        for (k = 0; k < 16u && t[k]; k++)
            set.rhy_user[slot].text[k] = t[k];
        if (i < RHY_STEPS)               /* (the firmware's: its name, to ten letters) */
            for (k = 0; k < 10u && ARP_RHYTHMS[i].name[k]; k++)
                set.rhy_user[slot].name[k] = ARP_RHYTHMS[i].name[k];
    } else
        slot = rhy_slot[(i - RHY_STEPS - 1u) % RHY_USER_N];
    set.rhy_user[slot].rot = set.arp_rot, set.rhy_user[slot].ons = set.arp_ons;
    set.rhy_user[slot].shrt = set.rhy_short, set.rhy_user[slot].lng = set.rhy_long;
    set.rhy_user[slot].prot = set.rhy_prot, set.rhy_user[slot].pons = set.rhy_pons;
    rhy_index();
    for (k = 0; k < nrhy_user; k++)
        if (rhy_slot[k] == slot)
            set.rhy = (uint8_t)(RHY_STEPS + 1u + k);
    rt_flash();
    {
        settings_t st = set;
        st.sound = sound_to_store();
        if (plat_store_save(OBJ_SETTINGS, &st, sizeof st)) {
            app_say("RHYTHM", "NOT SAVED");
            return;
        }
    }
    set_dirty = 0;
    arp.rhy_ok = 0;
    rhy_name(set.rhy, nm);
    app_say("RHYTHM SAVED", nm);
    ui.redraw = 1;
}
static void scale_store(void)            /* SAVE on SEL's SCALE layer: the number set kept in the list (once) */
{
    uint32_t i, slot = US_N;
    char t[16];
    if (scale_listed() >= 0) {
        scale_text(t);
        app_say("SCALE: LISTED", t);
        return;
    }
    for (i = 0; i < US_N && slot == US_N; i++)
        if (!(ybank.sc[i].pcs & 0x8000u))
            slot = i;
    if (slot >= US_N) {
        app_say("SCALES", "16 KEPT: FULL");
        return;
    }
    rt_flash();
    mvane_zero(&ybank.sc[slot], sizeof ybank.sc[slot]);
    ybank.sc[slot].pcs = (uint16_t)(0x8000u | scale_num());
    if (plat_store_save(OBJ_YARD, &ybank, sizeof ybank)) {
        ybank.sc[slot].pcs = 0;
        app_say("SCALE", "NOT SAVED");
        return;
    }
    yard_bank_load();
    for (i = 0; i < nus; i++)
        if (us_slot[i] == slot)
            set.scale = (uint8_t)(CHORD_NSCALES + i);
    int_text((int32_t)scale_num(), t);
    app_say("SCALE SAVED", t);
    ui.redraw = 1;
}

static void yard_store(int fav)          /* fav: 1 the sound a favourite as well, -1 no longer, 0 as it was */
{
    rt_flash();
    uint32_t i, slot = YB_N, k;
    char t[16];
    const synth_sound_t *src = ycur();
    if (user_on())
        slot = yuser_slot[(pl_now() & 0x0FFFu) % YB_N];
    else
        for (i = 0; i < YB_N && slot == YB_N; i++)
            if (!(ybank.s[i].flags & 1u))
                slot = i;
    if (slot >= YB_N) {
        app_say("YARD", "32 SOUNDS: FULL");
        return;
    }
    if (!(ybank.s[slot].flags & 1u)) {   /* a new one: its source's name and its slot (0.16: CLAV 3; USER n before) */
        uint32_t n;
        mvane_zero(&ybank.s[slot], sizeof ybank.s[slot]);
        t[0] = 0;
        for (n = 0; n < 9u && src->name[n]; n++)
            t[n] = src->name[n];
        t[n++] = ' ';
        int_text((int32_t)slot + 1, t + n);
        for (k = 0; k < 12u && t[k]; k++)
            ybank.s[slot].name[k] = t[k];
        ybank.s[slot].flags = (uint8_t)(1u | (src->mono ? 2u : 0u));
    }
    if (fav)
        ybank.s[slot].flags = (uint8_t)(fav > 0 ? ybank.s[slot].flags | YB_FAV : ybank.s[slot].flags & ~YB_FAV);
    for (k = 0; k < SP_N; k++)
        ybank.s[slot].p[k] = (uint8_t)synth_param(k);
    if (plat_store_save(OBJ_YARD, &ybank, sizeof ybank)) {
        app_say("YARD", "NOT SAVED");
        return;
    }
    yard_bank_index();
    plist_build();
    for (i = 0; i < nyuser && yuser_slot[i] != slot; i++)
        ;
    set.sound = (uint16_t)plist_find((uint16_t)(PL_USER | i));
    set_dirty = 1;
    for (k = 0; k < 12u && ybank.s[slot].name[k]; k++)
        t[k] = ybank.s[slot].name[k];
    t[k] = 0;
    app_say(fav > 0 ? "FAVOURITE" : fav < 0 ? "NOT A FAVOURITE" : "SAVED", t);
}

/* FX held, SAVE on a Clipper sound: what differs from its factory sound (the macros and sends, a file's changes; at
 * most CLP_OV_MAX) and the reverb's model into the user's bank: over itself if it is a user sound, else into the
 * first free slot, named after its sound and a +; the bank saved, the new one playing */
static void clp_user_store(int fav)      /* (fav: as yard_store's) */
{
    uint32_t i, slot = YB_N, k, n, key = clp_sound_key(clp_at());
    uint8_t id[CLP_OV_MAX];
    int16_t v[CLP_OV_MAX];
    char t[16];
    cb_sound_t *b;
    rt_flash();
    if (cuser_on())
        slot = cuser_slot[(pl_now() & 0x0FFFu) % YB_N];
    else
        for (i = 0; i < YB_N && slot == YB_N; i++)
            if (!(ybank.c[i].flags & 1u))
                slot = i;
    if (slot >= YB_N) {
        app_say("CLIPPER", "32 SOUNDS: FULL");
        return;
    }
    b = &ybank.c[slot];
    if (!(b->flags & 1u)) {              /* a new one: its sound's name and a + */
        const char *nm = clp_sound_name(clp_at());
        mvane_zero(b, sizeof *b);
        for (k = 0; k < 11u && nm[k]; k++)
            b->name[k] = nm[k];
        b->name[k] = '+';
    }
    b->flags = (uint8_t)(1u | (b->flags & YB_FAV));   /* (0.17: a favourite stays one) */
    if (fav)
        b->flags = (uint8_t)(fav > 0 ? b->flags | YB_FAV : b->flags & ~YB_FAV);
    b->engine = (uint8_t)(key >> 8), b->preset = (uint8_t)key;
    b->rtype = (int8_t)clp_reverb_type();
    n = clp_changes(id, v, CLP_OV_MAX);
    b->n = (uint8_t)n;
    for (k = 0; k < n; k++)
        b->ch[k].id = id[k], b->ch[k].lo = (uint8_t)v[k], b->ch[k].hi = (uint8_t)((uint16_t)v[k] >> 8);
    if (plat_store_save(OBJ_YARD, &ybank, sizeof ybank)) {
        app_say("CLIPPER", "NOT SAVED");
        return;
    }
    clp_bank_index();
    plist_build();
    for (i = 0; i < ncuser && cuser_slot[i] != slot; i++)
        ;
    set.sound = (uint16_t)plist_find((uint16_t)(PL_CUSER | i));
    set_dirty = 1;
    for (k = 0; k < 12u && b->name[k]; k++)
        t[k] = b->name[k];
    t[k] = 0;
    app_say(fav > 0 ? "FAVOURITE" : fav < 0 ? "NOT A FAVOURITE" : "SAVED", t);
}

/* (0.17.1: tuning a factory sound's level made a copy of it each time) SAVE on a factory sound whose only change
 * is its LEVEL: the level kept for that factory sound (the bank's levels, FL_N of them), no copy; at 0 dB, the one
 * kept goes. 1 if it was that (or the list is full: said); 0, a user sound to make as before */
static void level_text(int32_t h, char *val);
static int fac_level_save(void)
{
    uint32_t key = fac_key(), k;
    int32_t hd;
    char t[16];
    if (key == 0xFFFFu)
        return 0;
    if (clp_on()) {
        uint8_t id[CLP_OV_MAX];
        int16_t v[CLP_OV_MAX];
        uint32_t n = clp_changes(id, v, CLP_OV_MAX);
        if (n > 1u || (n == 1u && id[0] != CLP_ID_LEVEL))
            return 0;
        hd = n ? v[0] : 0;
    } else {
        const synth_sound_t *y = ycur();
        for (k = 0; k < SP_N; k++)
            if (k != SP_GLIDE && k != SP_LEVEL && synth_param(k) != y->p[k])
                return 0;
        hd = (int32_t)synth_param(SP_LEVEL) - (int32_t)(y->p[SP_LEVEL] ? y->p[SP_LEVEL] : 64u);
    }
    if (!hd && !fac_level(key))          /* (nothing changed and none kept: a copy, as before) */
        return 0;
    if (fac_level_put(key, hd)) {
        app_say("LEVELS", "112 KEPT: FULL");
        return 1;
    }
    t[0] = 0;
    if (hd)
        level_text(hd, t);
    else
        text_cat(t, "AS MEASURED");
    app_say("LEVEL KEPT", t);
    return 1;
}

static void slot_step(int32_t d)          /* SEQ / HOME: the next or previous slot's take */
{
    char t[20] = "RECORDING ", n[12];
    uint32_t now = plat_ms();
    if (take_dirty && now - ui.slot_warn > 3000u) {
        ui.slot_warn = now;
        app_say("NOT SAVED", "AGAIN: LEAVE IT");
        return;
    }
    ui.slot_warn = 0;
    if (player.playing)
        rec_play_stop(&player, play_emit, 0);
    set.slot = (uint8_t)((set.slot + TAKE_SLOTS + (uint32_t)d) % TAKE_SLOTS);
    set_dirty = 1;
    old_take = 0;
    take_load();
    int_text((int32_t)set.slot + 1, n);
    text_cat(t, n);
    if (take.count)
        time_text(take.duration_ms, n);
    else
        n[0] = 0, text_cat(n, "EMPTY");
    app_say(t, n);
}

/* ------------------------------------------------------------- the panel --- */
/* The knobs' meaning comes from the context: a layer held (EDIT, FX, GLO, SEQ), or one a tap left open, else the
 * page (HOME: PLAY, SOUND). knob_info names them for the screen; knob_turn and select_turn act. docs/PANEL.md */
static const char *const QUANT_N[3] = {"OFF", "BASIC", "FULL"};
static const char *const PLAY_N[4] = {"POLY", "MONO", "POLY+BR", "MONO+BR"};
static int32_t layer_now(void) { return ui.held >= 0 ? ui.held : ui.latched; }
static int tune_shown(void) { return layer_now() == B_SEQ && set.page; }
static int clp_on(void);
/* EDIT follows the knobs' page (2026-11-22): on PLAY the chords' layer, on SOUND the sound's own editing. The
 * sound's layers (0.17: "the distinction between layers of FX is a bit confusing ... some envelope controls
 * appear in FX"), the same three for every sound, whatever its engine:
 *   EDIT (on SOUND)  the engine's own values: YARD's oscillators, filter and onset; a Clipper engine's eight
 *   ENV              the envelope: ATTACK DECAY SUSTAIN RELEASE (YARD: PLUCK for SUSTAIN, its one-knob pluck)
 *   FX               the effects: DRIVE CHORUS DELAY REVERB, then SPACE (Clipper's macro: more reverb, delay and
 *                    width) and ROOM (the reverb's model) together; YARD has none yet
 * SAVE in any of them keeps the sound. The layer the knobs answer to */
static int sound_edit(void) { return layer_now() == B_EDIT && set.page; }
/* (0.22) TUNING (SEQ on the SOUND page, K1 or SELECT): EQUAL, or just by chord context with the minor seventh 7/4 in
 * every chord with a third, in dominant chords alone, or in none. What sounds keeps its pitch; the next chord (or part
 * struck) is read afresh. Set to EQUAL, the arranger's parts left bent go straight at once */
static const char *const TUNE_N[4] = {"EQUAL", "JUST, 7/4 ALL", "JUST, 7/4 DOM", "JUST, NO 7/4"};
static void tune_step(int32_t d)
{
    int32_t t = clamp((int32_t)set.tune + d, 0, 3);
    uint32_t c;
    if (t != (int32_t)set.tune) {
        set.tune = (uint8_t)t, set_dirty = 1;
        ch_rd_ok = 0;
        if (arr_pl.a)
            art_play_tune(&arr_pl, tune_opts(), arr_bend);
        for (c = 0; c < 16u && !t; c++)   /* (EQUAL: the arranger strikes nothing bent again, so straight now) */
            if (tune_bent >> c & 1u)
                tune_bent &= (uint16_t)~(1u << c), bend_split(c, 0.0f, ov.on ? TO_HIST : 0u);
    }
    app_say("TUNING", TUNE_N[set.tune % 4u]);
    ui.redraw = 1;
}
#define L_CEDIT 100                      /* (the knobs on a Clipper sound's editing: clp_edit_*) */
#define L_OUT 101                        /* (GLO on the SOUND page: the output, PHONES MAX) */
#define L_YEDIT 102                      /* (a YARD sound's editing: its three pages) */
#define L_TUNE 103                       /* (0.22: SEQ on the SOUND page: TUNING) */
#define CLP_ENG_PAGES 2u                 /* (EDIT's: clp_edit's pages 0, 1; its page 2, the envelope, is ENV's) */
#define CEDIT_PAGES 3u                   /* (0.17.1) EDIT on a Clipper sound: its engine's 1-4, 5-8, and LEVEL (K3, as
                                          * YARD's third page has it) */
static void level_text(int32_t h, char *val)   /* a LEVEL in half dB, as the screen says it: +1.5 DB */
{
    char t[8];
    if (h > 0)
        text_cat(val, "+");
    else if (h < 0)
        text_cat(val, "-"), h = -h;
    int_text(h / 2, t);
    text_cat(val, t);
    if (h & 1)
        text_cat(val, ".5");
    text_cat(val, " DB");
}
#define CLP_ENV_PAGE 2u
static int sound_layer(void) { return sound_edit() || layer_now() == B_FX || layer_now() == B_ENV; }
static int32_t layer_knobs(void)
{
    if (sound_edit())
        return clp_on() ? L_CEDIT : L_YEDIT;
    if (layer_now() == B_SEQ && set.page)
        return L_TUNE;
    return layer_now() == B_GLO && set.page ? L_OUT : layer_now();
}
static const char *layer_name(int32_t l)
{
    return l == B_EDIT ? (sound_edit() ? "SOUND" : "CHORD") : l == B_FX ? "FX" : l == B_ENV ? "ENVELOPE"
           : l == B_GLO ? (set.page ? "MORE" : "SETTINGS")
           : l == B_SEQ ? (set.page ? "TUNING" : "RECORDINGS") : l == B_SEL ? "SCALE" : l == B_ARP ? "ARP" : l == B_LFO ? "RHYTHM" : 0;
}
/* YARD's values as the layers show and turn them (EDIT's four pages, ENV); (0.19) the fourth: Vane's wavetables */
#define YED_PAGES 4u
static const uint8_t YED_P[YED_PAGES][4] = {{SP_DETUNE, SP_SUB, SP_RES, SP_PLUCK}, {SP_WAVE, SP_PW, SP_NOISE, SP_FMODE},
                                            {SP_ONSET, SP_ONSET_LVL, SP_LEVEL, SP_N}, {SP_TABLE, SP_MORPH, SP_MMOD, SP_N}};
static const uint8_t YED_CC[YED_PAGES][4] = {{SYNTH_CC_DETUNE, SYNTH_CC_SUB, SYNTH_CC_RES, SYNTH_CC_PLUCK},
                                             {SYNTH_CC_WAVE, SYNTH_CC_PW, SYNTH_CC_NOISE, SYNTH_CC_FMODE},
                                             {SYNTH_CC_ONSET, SYNTH_CC_ONSET_LVL, SYNTH_CC_LEVEL, 0},
                                             {SYNTH_CC_TABLE, SYNTH_CC_MORPH, SYNTH_CC_MMOD, 0}};
static const char *const YED_N[YED_PAGES][4] = {{"DETUNE", "SUB", "RES", "PLUCK"}, {"WAVE", "PW", "NOISE", "FILTER"},
                                                {"ONSET", "ONSET LVL", "LEVEL", "-"}, {"TABLE", "MORPH", "MORPH BY", "-"}};
/* (0.19) WINDCORE's own four pages: the player, the horn, the hands and the life, then ONSET and LEVEL as YARD's */
static const uint8_t WED_P[YED_PAGES][4] = {{SP_MORPH, SP_MMOD, SP_PW, SP_NOISE}, {SP_FMODE, SP_RES, SP_TONE, SP_PLUCK},
                                            {SP_SUB, SP_DECAY, SP_DETUNE, SP_WAVE}, {SP_ONSET, SP_ONSET_LVL, SP_LEVEL, SP_N}};
static const uint8_t WED_CC[YED_PAGES][4] = {{SYNTH_CC_MORPH, SYNTH_CC_MMOD, SYNTH_CC_PW, SYNTH_CC_NOISE},
                                             {SYNTH_CC_FMODE, SYNTH_CC_RES, SYNTH_CC_TONE, SYNTH_CC_PLUCK},
                                             {SYNTH_CC_SUB, SYNTH_CC_DECAY, SYNTH_CC_DETUNE, SYNTH_CC_WAVE},
                                             {SYNTH_CC_ONSET, SYNTH_CC_ONSET_LVL, SYNTH_CC_LEVEL, 0}};
static const char *const WED_N[YED_PAGES][4] = {{"MOUTH", "MOUTH STR", "EMBOUCHURE", "AIR"},
                                                {"REED", "BODY", "BELL", "RESPONSE"},
                                                {"CHIFF", "BLOOM", "VIBRATO", "HORNS"}, {"ONSET", "ONSET LVL", "LEVEL", "-"}};
/* (0.22) CLAIR's own pages: the tone, the strike and the room, the touch, then ONSET and LEVEL (ENV: SUSTAIN DECAY
 * RING RELEASE) */
static const uint8_t CED_P[YED_PAGES][4] = {{SP_RES, SP_TONE, SP_WAVE, SP_DETUNE}, {SP_SUB, SP_PLUCK, SP_PW, SP_NOISE},
                                            {SP_FMODE, SP_MORPH, SP_MMOD, SP_ATTACK}, {SP_ONSET, SP_ONSET_LVL, SP_LEVEL, SP_N}};
static const uint8_t CED_CC[YED_PAGES][4] = {{SYNTH_CC_RES, SYNTH_CC_TONE, SYNTH_CC_WAVE, SYNTH_CC_DETUNE},
                                             {SYNTH_CC_SUB, SYNTH_CC_PLUCK, SYNTH_CC_PW, SYNTH_CC_NOISE},
                                             {SYNTH_CC_FMODE, SYNTH_CC_MORPH, SYNTH_CC_MMOD, SYNTH_CC_ATTACK},
                                             {SYNTH_CC_ONSET, SYNTH_CC_ONSET_LVL, SYNTH_CC_LEVEL, 0}};
static const char *const CED_N[YED_PAGES][4] = {{"BODY", "BELL", "RATIO", "STRETCH"}, {"STRIKE", "RING", "SHIMMER", "SPACE"},
                                                {"TREMOLO", "PRESSURE", "BREATH", "SUSTAIN"},
                                                {"ONSET", "ONSET LVL", "LEVEL", "-"}};
static const uint8_t YENV_P[4] = {SP_ATTACK, SP_DECAY, SP_PLUCK, SP_REL};
static const uint8_t YENV_CC[4] = {SYNTH_CC_ATTACK, SYNTH_CC_DECAY, SYNTH_CC_PLUCK, SYNTH_CC_REL};
static const char *const YENV_N[4] = {"ATTACK", "DECAY", "PLUCK", "RELEASE"};
static const char *const FX_N[2][4] = {{"DRIVE", "CHORUS", "DELAY", "REVERB"}, {"SPACE", "ROOM", "HOUSE", "-"}};
static uint8_t fx_pg;                    /* FX's page: 0 the sends, 1 SPACE and ROOM */

/* (0.17: house effects for all the factory sounds) FX's second page, K3 HOUSE: turned right, this sound's
 * CHORUS, REVERB, SPACE and ROOM go under every Clipper sound as it loads (DRIVE and DELAY as the bank has them: as
 * each sound has them, unless the page set them); left, off. Kept in the bank at once (yard.ysb: the page edits them
 * all); a user sound's own changes go over them */
static void house_set(int on)
{
    uint8_t v[5];
    int32_t rt = clp_reverb_type();
    uint32_t k;
    int same;
    for (k = 0; k < 5u; k++)
        v[k] = ybank.hv[k];
    v[1] = (uint8_t)clp_fx(1), v[3] = (uint8_t)clp_fx(3), v[4] = (uint8_t)clp_macro(3);
    same = on ? ybank.hon && ybank.hrtype == rt && v[1] == ybank.hv[1] && v[3] == ybank.hv[3] && v[4] == ybank.hv[4]
              : !ybank.hon;
    if (same) {
        app_say("HOUSE", on ? "ON, AS IT IS" : "OFF");
        return;
    }
    rt_flash();
    if (on) {
        for (k = 0; k < 5u; k++)
            ybank.hv[k] = v[k];
        ybank.hrtype = (int8_t)rt;
    }
    ybank.hon = (uint8_t)on;
    if (plat_store_save(OBJ_YARD, &ybank, sizeof ybank)) {
        app_say("HOUSE", "NOT SAVED");
        return;
    }
    clp_house(ybank.hon, ybank.hv, ybank.hrtype);
    app_say("HOUSE", on ? "ON: EVERY SOUND" : "OFF");
    ui.redraw = 1;
}

/* (0.20: "a more convoluted way to add FX than I expected") FX on a YARD or WINDCORE sound sets the house effects
 * themselves, a stopgap until YARD's sounds have effects of their own (the bank's next format): K1 CHORUS, K2
 * REVERB, K3 SPACE, K4 ROOM; SELECT, HOUSE on or off. A turn with HOUSE off turns it on from YARD's starting point
 * (HOUSE_START: a light chorus, a medium hall) for what the house has not set. The house is everyone's: Clipper's
 * sounds take it as they load. Kept 2 s after the last turn (a write per detent would be many) */
static const uint8_t HOUSE_K[3] = {1, 3, 4};         /* (ybank.hv: CHORUS, REVERB, SPACE) */
static const char *const HOUSE_N[4] = {"CHORUS", "REVERB", "SPACE", "ROOM"};
static const uint8_t HOUSE_START[3] = {24, 36, 0};
#define HOUSE_ROOM_START 2                         /* HALL (clp core.h RT_HALL) */
static uint8_t house_dirty;
static uint32_t house_at;
static void house_save(void)
{
    house_dirty = 0;
    if (plat_store_save(OBJ_YARD, &ybank, sizeof ybank))
        app_say("HOUSE", "NOT SAVED");
}
static void house_yard_on(int on)
{
    uint32_t k;
    if (on && !ybank.hon) {
        for (k = 0; k < 3u; k++)
            if (ybank.hv[HOUSE_K[k]] > 127u)
                ybank.hv[HOUSE_K[k]] = HOUSE_START[k];
        if (ybank.hrtype < 0)
            ybank.hrtype = HOUSE_ROOM_START;
    }
    ybank.hon = (uint8_t)(on != 0);
    clp_house(ybank.hon, ybank.hv, ybank.hrtype);
    ui.redraw = 1;
}
static void house_yard_turn(uint32_t i, int32_t e)
{
    char t[8];
    if (!ybank.hon) {
        house_yard_on(1);
        app_say("HOUSE", "ON: EVERY SOUND");
    } else if (i < 3u) {
        uint32_t k = HOUSE_K[i];
        int32_t v = clamp((ybank.hv[k] > 127u ? 0 : (int32_t)ybank.hv[k]) + e * 2, 0, 127);
        ybank.hv[k] = (uint8_t)v;
        int_text(v, t);
        app_say(HOUSE_N[i], t);
    } else {
        int32_t n = clp_reverb_models(), rt = ybank.hrtype < 0 ? HOUSE_ROOM_START : ybank.hrtype;
        ybank.hrtype = (int8_t)((rt + (e > 0 ? 1 : n - 1)) % n);
        app_say("ROOM", clp_reverb_name(ybank.hrtype));
    }
    clp_house(ybank.hon, ybank.hv, ybank.hrtype);
    house_dirty = 1, house_at = plat_ms();
    ui.redraw = 1;
}

/* (0.19) WINDCORE: YARD's values are its character's controls (synth.h); the names as the screen says them, those
 * it leaves alone "-" */
static int clair_on(void) { return !clp_on() && synth_param(SP_TABLE) == SYNTH_CLAIR_V; }   /* (0.22) CLAIR plays */
static int wind_on(void)                 /* WINDCORE plays */
{
    return !clp_on() && SYNTH_TABLE(synth_param(SP_TABLE)) == SYNTH_TABLE_WIND && !clair_on();
}
static const char *yard_engine(void) { return wind_on() ? "WINDCORE" : clair_on() ? "CLAIR" : "YARD"; }
static const uint8_t (*ed_p(void))[4] { return wind_on() ? WED_P : clair_on() ? CED_P : YED_P; }   /* EDIT's pages */
static const uint8_t (*ed_cc(void))[4] { return wind_on() ? WED_CC : clair_on() ? CED_CC : YED_CC; }
static const char *const (*ed_n(void))[4] { return wind_on() ? WED_N : clair_on() ? CED_N : YED_N; }
static const char *yard_label(uint32_t w, const char *name)
{
    if (clair_on())                      /* (0.22) CLAIR: its numbers' names (synth.h); MORPH BY its BREATH, on ENV's
                                          * page as SUSTAIN DECAY RING RELEASE */
        switch (w) {
        case SP_RES: return "BODY";
        case SP_TONE: return "BELL";
        case SP_WAVE: return "RATIO";
        case SP_DETUNE: return "STRETCH";
        case SP_SUB: return "STRIKE";
        case SP_PLUCK: return "RING";
        case SP_ATTACK: return "SUSTAIN";
        case SP_PW: return "SHIMMER";
        case SP_NOISE: return "SPACE";
        case SP_FMODE: return "TREMOLO";
        case SP_MORPH: return "PRESSURE";
        case SP_MMOD: return "BREATH";
        case SP_TABLE: return "-";
        default: return name;
        }
    if (!wind_on())
        return name;
    switch (w) {
    case SP_NOISE: return "AIR";
    case SP_PW: return "EMBOUCHURE";
    case SP_PLUCK: return "RESPONSE";
    case SP_RES: return "BODY";
    case SP_TONE: return "BELL";
    case SP_DETUNE: return "VIBRATO";
    case SP_SUB: return "CHIFF";
    case SP_MORPH: return "MOUTH";
    case SP_MMOD: return "MOUTH STR";
    case SP_DECAY: return "BLOOM";
    case SP_FMODE: return "REED";
    case SP_WAVE: return "HORNS";
    case SP_TABLE: return "-";
    default: return name;
    }
}
static void yard_text(uint32_t w, char *val)   /* a YARD value as the screen says it */
{
    static const char *const WAVE_N[3] = {"SAW", "PULSE", "TRI"}, *const FMODE_N[3] = {"LOW", "BAND", "HIGH"};
    uint32_t v = w < SP_N ? synth_param(w) : 0u;
    if (w >= SP_N)
        ;
    else if (yard_label(w, "")[0] == '-')   /* (WINDCORE: a knob it doesn't use) */
        text_cat(val, "-");
    else if (w == SP_ONSET)
        text_cat(val, SYNTH_ONSET_NAMES[SYNTH_ONSET(v) % SYNTH_ONSETS]);
    else if (w == SP_LEVEL)              /* in dB, half steps */
        level_text(v ? (int32_t)v - 64 : 0, val);
    else if (w == SP_WAVE && wind_on())  /* (WINDCORE) HORNS */
        int_text((int32_t)SYNTH_HORNS(v), val);
    else if (w == SP_WAVE && clair_on()) {   /* (CLAIR) RATIO: 1 to 18, in quarters */
        uint32_t q = (v * 68u + 63u) / 127u;
        static const char *const QN[4] = {"", ".25", ".5", ".75"};
        int_text((int32_t)(1u + q / 4u), val);
        text_cat(val, QN[q % 4u]);
    } else if ((w == SP_FMODE || w == SP_WAVE) && clair_on())
        int_text((int32_t)v, val);
    else if (w == SP_FMODE && wind_on()) /* (WINDCORE) REED */
        int_text((int32_t)v, val);
    else if (w == SP_WAVE)
        text_cat(val, WAVE_N[SYNTH_WAVE(v)]);
    else if (w == SP_FMODE)
        text_cat(val, FMODE_N[SYNTH_FMODE(v)]);
    else if (w == SP_TABLE)
        text_cat(val, SYNTH_TABLE_NAMES[SYNTH_TABLE(v) % SYNTH_TABLES]);
    else
        int_text((int32_t)v, val);
}
static void yard_turn(uint32_t w, uint32_t cc, const char *name, int32_t e)   /* a YARD value turned, recorded */
{
    const char *label;
    char val[16];
    if (w >= SP_N || yard_label(w, "")[0] == '-')
        return;
    if (w == SP_WAVE && wind_on()) {     /* (WINDCORE) HORNS: 1 to 4, a turn a step */
        int32_t h = clamp((int32_t)SYNTH_HORNS(synth_param(w)) + (e > 0 ? 1 : -1), 1, (int32_t)SYNTH_HORNS_MAX);
        knob_set(w, cc, SYNTH_HORNS_V((uint32_t)h), name);
    } else if (w == SP_FMODE && (wind_on() || clair_on())) {   /* (WINDCORE) REED, (CLAIR) TREMOLO: a value as any */
        turn_knob(w, cc, e, name);
        return;
    } else if (w == SP_WAVE && clair_on()) {   /* (CLAIR) RATIO: a quarter a turn */
        int32_t q = clamp((int32_t)((synth_param(w) * 68u + 63u) / 127u) + (e > 0 ? 1 : -1), 0, 68);
        knob_set(w, cc, ((uint32_t)q * 127u + 34u) / 68u, name);
    } else if (w == SP_ONSET) {                 /* ONSET: OFF and the ten, a turn a step (each one's middle value) */
        int32_t t = clamp((int32_t)SYNTH_ONSET(synth_param(w)) + (e > 0 ? 1 : -1), 0, (int32_t)SYNTH_ONSETS - 1);
        knob_set(w, cc, ((uint32_t)t * 128u + 64u) / SYNTH_ONSETS, name);
    } else if (w == SP_LEVEL) {          /* LEVEL: half a dB a turn, -12 to +12 dB (0, from before it: 0 dB) */
        uint32_t v = synth_param(w);
        knob_set(w, cc, clamp((int32_t)(v ? v : 64u) + (e > 0 ? 1 : -1), (int32_t)SYNTH_LEVEL_LO, (int32_t)SYNTH_LEVEL_HI),
                 name);
    } else if (w == SP_TABLE) {          /* TABLE: WAVE and the six, a turn a step (each one's middle value; WINDCORE
                                          * is an engine, not a table: its own sounds) */
        int32_t t = clamp((int32_t)SYNTH_TABLE(synth_param(w)) + (e > 0 ? 1 : -1), 0, (int32_t)SYNTH_TABLE_WIND - 1);
        knob_set(w, cc, ((uint32_t)t * 128u + 64u) / SYNTH_TABLES, name);
    } else if (w == SP_WAVE || w == SP_FMODE) {   /* a choice of three: a turn a step (0, 64, 127) */
        int32_t nz = clamp((int32_t)SYNTH_WAVE(synth_param(w)) + (e > 0 ? 1 : -1), 0, 2);
        knob_set(w, cc, nz == 0 ? 0 : nz == 1 ? 64 : 127, name);
    } else {
        turn_knob(w, cc, e, name);
        return;
    }
    label = name, val[0] = 0;
    yard_text(w, val);
    app_say(label, val);
}

static void knob_info(uint32_t i, const char **label, char *val)
{
    static const char *const SAW_N[4] = {"TONE", "ATTACK", "DECAY", "RELEASE"};
    static const uint8_t SAW_P[4] = {SP_TONE, SP_ATTACK, SP_DECAY, SP_REL};
    static const char *const MAC_N[4] = {"BRITE", "TIMBR", "MOTN", "SPACE"};
    int32_t l = layer_knobs();
    val[0] = 0;
    *label = "";
    if (l == L_CEDIT) {                  /* a Clipper sound's editing: its engine's eight values */
        if (ui.cedit % CEDIT_PAGES == 2u) {   /* (0.17.1) LEVEL, on K3 */
            *label = i == 2u ? "LEVEL" : "-";
            if (i == 2u)
                level_text(clp_level(), val);
        } else {
            *label = clp_edit_label(ui.cedit % CEDIT_PAGES, i);
            clp_edit_text(ui.cedit % CEDIT_PAGES, i, val);
        }
    } else if (l == B_ENV && clp_on()) { /* ENV: a Clipper sound's envelope */
        *label = clp_edit_label(CLP_ENV_PAGE, i);
        clp_edit_text(CLP_ENV_PAGE, i, val);
    } else if (l == B_ENV) {             /* ENV: YARD's */
        *label = yard_label(YENV_P[i], YENV_N[i]);
        yard_text(YENV_P[i], val);
    } else if (l == L_YEDIT) {           /* YARD's editing: its three pages, SELECT between */
        uint32_t pg = ui.yfx % YED_PAGES;
        int w = wind_on() || clair_on();
        *label = ed_n()[pg][i];
        yard_text(ed_p()[pg][i], val);
        if (i == 3u && pg == (w ? 3u : 2u)) {   /* (0.19) CORES: what the voices take on each core, % of the time */
            char x[8];
            *label = "CORES";
            val[0] = 0;
            int_text((int32_t)synth_core_pct(0), val);
            text_cat(val, "/");
            int_text((int32_t)synth_core_pct(1), x);
            text_cat(val, x);
        }
    } else if (l == B_FX && clp_on()) {  /* the effects: the sends; then SPACE and ROOM */
        *label = FX_N[fx_pg & 1u][i];
        if (!(fx_pg & 1u))
            int_text((int32_t)clp_fx(i), val);
        else if (i == 0)
            int_text((int32_t)clp_macro(3), val);
        else if (i == 1)
            text_cat(val, clp_reverb_step(0));
        else if (i == 2)
            text_cat(val, ybank.hon ? "ON" : "OFF");
    } else if (l == B_FX) {              /* YARD: (0.20) the house effects, set here (house_yard_turn) */
        *label = HOUSE_N[i & 3u];
        if (ybank.hon && i < 3u && ybank.hv[HOUSE_K[i]] <= 127u)
            int_text((int32_t)ybank.hv[HOUSE_K[i]], val);
        else if (ybank.hon && i < 3u)
            text_cat(val, "0");
        else if (!ybank.hon)
            text_cat(val, "OFF");
        else if (ybank.hon)
            text_cat(val, clp_reverb_name(ybank.hrtype < 0 ? HOUSE_ROOM_START : ybank.hrtype));
    } else if (l == L_OUT) {             /* GLO on SOUND: the output */
        if (i == 0) {
            static const char *const DB[21] = {"", "", "-20 DB", "-16", "-14", "-12", "-10", "-9", "-8", "-7", "-6",
                                               "-5", "-4.4", "-3.7", "-3.1", "-2.5", "-1.9", "-1.4", "-0.9", "-0.4",
                                               "0 DB"};
            *label = "PHONES MAX";
            int_text((int32_t)set.phones * 5, val);
            text_cat(val, "% ");
            text_cat(val, DB[set.phones % 21u]);
        } else if (i == 1) {             /* MPE glide: how much longer the highest voice's glide than the lowest's */
            *label = "SPREAD";
            if (!set.spread)
                text_cat(val, "OFF");
            else if (!set.mpe_out)
                text_cat(val, "MPE OUT OFF");
            else {
                int_text(100 + 300 * (int32_t)set.spread / 127, val);
                text_cat(val, "%");
            }
        } else if (i == 2) {             /* LOUD: the output's compressor (app/loud.h) */
            *label = "LOUD";
            text_cat(val, LOUD_NAMES[(set.loud & 3u) % LOUD_STEPS]);
        } else {                         /* (0.17.2) POLY COMP: chords eased down by their number of notes */
            *label = "POLY COMP";
            text_cat(val, VCOMP_NAMES[(set.loud >> 2) % VCOMP_STEPS]);
        }
    } else if (l == B_EDIT) {
        static const char *const N[4] = {"VOICING", "VOICES", "BASS", "BANK"};
        *label = N[i];
        if (i == 0)
            text_cat(val, CHORD_STYLE_NAMES[set.style]);
        else if (i == 1)
            int_text(set.voices, val);
        else if (i == 2)
            text_cat(val, set.bass ? "ON" : "OFF");
        else
            text_cat(val, set.bank ? "QUALITY" : "SCALE");
    } else if (l == B_GLO) {
        static const char *const N[4] = {"PLAY", "USB AUDIO", "MPE OUT", "BEND"};
        *label = N[i];
        if (i == 0)
            text_cat(val, PLAY_N[set.play & 3u]);
        else if (i == 1)
            text_cat(val, set.usb_full ? "FULL" : "MASTER");
        else if (i == 2)
            text_cat(val, set.mpe_out ? "ON" : "OFF");
        else
            int_text(bend_now(), val);
    } else if (l == B_LFO && rhy_pg == 0u) {   /* (0.18) RHYTHM: STEPS, a hex digit a knob, a beat of four sixteenths */
        static const char *const N[4] = {"STEPS 1-4", "STEPS 5-8", "STEPS 9-12", "STEPS 13-16"};
        uint32_t v = set.rhy_steps >> (4u * i) & 15u, b;
        *label = N[i];
        val[0] = HEXD[v], val[1] = ' ';
        for (b = 0; b < 4u; b++)
            val[2u + b] = v >> b & 1u ? 'X' : '.';
        val[6] = 0;
    } else if (l == B_LFO && rhy_pg < RHY_SHAPE) {   /* (0.18) EUCLID, BARLOW, MORSE, AKSAK: their knobs */
        static const char *const N[4][4] = {{"ONSETS", "STEPS", "ROTATE", "-"}, {"ONSETS", "STEPS", "WOLRAB", "-"},
                                            {"WORD", "SHORT", "LONG", "-"}, {"PART 1", "PART 2", "PART 3", "PART 4"}};
        const uint8_t *q = set.rhy_par[rhy_pg - 1u];
        *label = N[rhy_pg - 1u][i];
        if (**label == '-')
            ;
        else if (rhy_pg == 4u)
            text_cat(val, RHY_PART_N[q[i] % 7u]);
        else if (rhy_pg == 3u && i == 0u)
            text_cat(val, RHY_WORDS[q[0] % RHY_NWORDS]);
        else if (rhy_pg == 2u && i == 2u)
            text_cat(val, q[2] ? "ON" : "OFF");
        else {
            int_text(q[i], val);
            if (rhy_pg == 3u)
                text_cat(val, " STEPS");
        }
    } else if (l == B_LFO) {             /* (0.18) RHYTHM: SHORT LONG, then progressive ROT BY, ONS TO */
        static const char *const N[4] = {"SHORT", "LONG", "ROT BY", "ONS TO"};
        int32_t v = i == 0 ? set.rhy_short : i == 1 ? set.rhy_long : i == 2 ? set.rhy_prot : set.rhy_pons;
        *label = N[i];
        if (!v)
            text_cat(val, i < 2u ? "AS WRITTEN" : "OFF");
        else {
            int_text(v, val);
            text_cat(val, i == 2u ? " A LOOP" : i == 3u ? " ONSETS" : " STEPS");
        }
    } else if (l == B_ARP && arp_pg == 2u) {   /* ARP's third page (0.17.1): SOURCE; (0.18) RHYTHM */
        static const char *const N[4] = {"SOURCE", "RHYTHM", "ROTATE", "ONSETS"};
        *label = N[i];
        arp_rhythm();
        if (i == 0)
            text_cat(val, ARP_SOURCES[arp_source()]);
        else if (i == 1) {
            char nm[16];
            rhy_name(arp_rhy(), nm);
            text_cat(val, nm);
        } else if (!arp.rbase.n)         /* (EVEN: nothing to turn) */
            text_cat(val, "-");
        else if (i == 2)                 /* (0.18) ROTATE: steps */
            int_text((int32_t)set.arp_rot, val);
        else {                           /* ONSETS: how many of the steps */
            int_text((int32_t)upi_onsets(&arp.rbase), val);
            text_cat(val, " OF ");
            {
                char n[6];
                int_text((int32_t)arp.rbase.n, n);
                text_cat(val, n);
            }
        }
    } else if (l == B_ARP && arp_pg) {   /* ARP's second page: TEMPO LATCH */
        static const char *const N[4] = {"TEMPO", "LATCH", "VELO", "FEEL"};
        *label = N[i];
        if (i == 0) {
            int_text(set.arp_bpm, val);
            text_cat(val, " BPM");
        } else if (i == 1)
            text_cat(val, arp_latch_on() ? "ON" : "OFF");
        else if (i == 2 && arp_velo() == 100u)
            text_cat(val, "AS PLAYED");
        else if (i == 2 && !arp_velo())
            text_cat(val, "EVEN");
        else if (i == 3 && !arp_feel())
            text_cat(val, "OFF");
        else {
            int_text((int32_t)(i == 2 ? arp_velo() : arp_feel()), val);
            text_cat(val, "%");
        }
    } else if (l == B_ARP) {             /* ARP: MODE RATE GATE OCTAVES */
        static const char *const N[4] = {"MODE", "RATE", "GATE", "OCTAVES"};
        *label = N[i];
        if (i == 0)
            text_cat(val, ARP_MODES[set.arp_mode % ARP_NMODES]);
        else if (i == 1)
            text_cat(val, ARP_RATES[set.arp_rate % 6u]);
        else if (i == 2) {
            int_text(set.arp_gate, val);
            text_cat(val, "%");
        } else
            int_text(set.arp_oct, val);
    } else if (l == B_SEL) {             /* SCALE: the set's number, a digit a knob (K1 thousands .. K4 units) */
        static const char *const N[4] = {"x1000", "x100", "x10", "x1"};
        static const uint16_t P[4] = {1000, 100, 10, 1};
        *label = N[i];
        int_text((int32_t)(scale_num() / P[i] % 10u), val);
    } else if (l == L_TUNE) {            /* (0.22) TUNING: K1 (and SELECT) */
        *label = i ? "-" : "TUNING";
        if (!i)
            text_cat(val, TUNE_N[set.tune % 4u]);
    } else if (l == B_SEQ) {
        if (i == 0) {
            *label = "SLOT";
            int_text((int32_t)set.slot + 1, val);
        } else if (i == 1) {
            *label = "LOOP";
            text_cat(val, set.loop ? "ON" : "OFF");
        } else if (i == 2) {             /* (0.21) the arranger */
            *label = "SECTION";
            text_cat(val, arrg.busy ? "..." : ARR_SEC_N[arrg.sec % 4u]);
        } else {
            *label = "VERSION";
            if (arr_heard())
                int_text((int32_t)arrg.ver + 1, val);
            else
                text_cat(val, "-");
        }
    } else if (!set.page) {              /* PLAY: as Coral Flower's */
        static const char *const N[4] = {"QUANT", "KEY", "SCALE", "GLIDE"};
        *label = N[i];
        if (i == 0)
            text_cat(val, QUANT_N[set.quant % 3u]);
        else if (i == 1)
            text_cat(val, NOTE_N[set.tonic]);
        else if (i == 2)
            scale_text(val);
        else
            int_text(knob[SP_GLIDE], val);
    } else if (clp_on()) {               /* SOUND: Clipper's four macros */
        *label = MAC_N[i];
        int_text((int32_t)clp_macro(i), val);
    } else {                             /* SOUND: YARD's */
        *label = yard_label(SAW_P[i], SAW_N[i]);
        int_text((int32_t)synth_param(SAW_P[i]), val);
    }
}

static void cc_turn(uint32_t cc, uint32_t now_v, int32_t e, const char *name)   /* a CC by e steps, recorded */
{
    char t[8];
    int32_t v = clamp((int32_t)now_v + e * 2, 0, 127);
    bus(0xB0u, cc, (uint32_t)v, LIVE);
    int_text(v, t);
    app_say(name, t);
}

static void play_set(uint32_t p)         /* POLY / MONO / +BREATH, both engines */
{
    set.play = (uint8_t)(p & 3u);
    set_dirty = 1;
    all_off();
    yard_mode();
    clp_mode(set.play & 1u, set.play >> 1);
    app_say("PLAY", PLAY_N[set.play]);
}

static void knob_turn(uint32_t i, int32_t e)
{
    int32_t l = layer_knobs(), d = e > 0 ? 1 : -1;
    const char *label;
    char val[16];
    if (l == L_TUNE) {
        if (!i)
            tune_step(d);
        return;
    }
    if (l == L_OUT) {
        if (i == 0) {
            set.phones = (uint8_t)clamp(set.phones + d, 2, 20);
            phones_apply();
            set_dirty = 1;
        } else if (i == 1) {
            set.spread = (uint8_t)clamp((int32_t)set.spread + e * 4, 0, 127);
            set_dirty = 1;
            glide_engines();
        } else if (i == 2) {
            set.loud = (uint8_t)((set.loud & ~3u) | (uint32_t)clamp((int32_t)(set.loud & 3u) + d, 0, (int32_t)LOUD_STEPS - 1));
            set_dirty = 1;
        } else {
            set.loud = (uint8_t)((set.loud & 3u) | (uint32_t)clamp((int32_t)(set.loud >> 2) + d, 0, (int32_t)VCOMP_STEPS - 1) << 2);
            set_dirty = 1;
        }
        knob_info(i, &label, val);
        app_say(label, val);
        return;
    }
    if (l == L_CEDIT) {
        if (ui.cedit % CEDIT_PAGES == 2u) {   /* LEVEL: half a dB a turn, CC 29 (recorded, as YARD's) */
            int32_t h = clamp(clp_level() + d, CLP_LEVEL_LO, CLP_LEVEL_HI);
            if (i != 2u)
                return;
            bus(0xB0u, 29u, (uint32_t)(64 + h), LIVE);
            val[0] = 0;
            level_text(h, val);
            app_say("LEVEL", val);
            return;
        }
        clp_edit_turn(ui.cedit % CEDIT_PAGES, i, e);
        set_dirty = 1;
        knob_info(i, &label, val);
        app_say(label, val);
        return;
    }
    if (l == B_EDIT) {
        if (i == 0)
            set.style = (uint8_t)((set.style + CHORD_STYLES + (uint32_t)d) % CHORD_STYLES);
        else if (i == 1)
            set.voices = (uint8_t)clamp(set.voices + d, 3, (int32_t)CHORD_MAX);
        else if (i == 2)
            set.bass = (uint8_t)(e > 0);
        else {
            set.bank = (uint8_t)(e > 0);
            set.type = (uint8_t)(set.bank * CHORD_BANK + set.type % CHORD_BANK);
        }
        harmony_changed();
    } else if (l == L_YEDIT) {           /* YARD's editing: its three pages */
        uint32_t pg = ui.yfx % YED_PAGES;
        yard_turn(ed_p()[pg][i], ed_cc()[pg][i], ed_n()[pg][i], e);
        return;
    } else if (l == B_ENV) {             /* the envelope: Clipper's, or YARD's (recorded, its CCs) */
        if (clp_on()) {
            clp_edit_turn(CLP_ENV_PAGE, i, e);
            set_dirty = 1;
            knob_info(i, &label, val);
            app_say(label, val);
        } else
            yard_turn(YENV_P[i], YENV_CC[i], yard_label(YENV_P[i], YENV_N[i]), e);
        return;
    } else if (l == B_FX) {
        static const uint8_t CC[4] = {12, 93, 94, 91};   /* DRIVE (mvane yard's CC 12), CHORUS, DELAY, REVERB */
        if (!clp_on()) {                 /* YARD: (0.20) the house effects themselves */
            house_yard_turn(i, e);
            return;
        }
        if (!(fx_pg & 1u))
            cc_turn(CC[i], clp_fx(i), e, FX_N[0][i]);
        else if (i == 0)
            cc_turn(19u, clp_macro(3), e, "SPACE");   /* (the SOUND page's K4 too: CC 19, recorded) */
        else if (i == 1) {
            app_say("ROOM", clp_reverb_step(d));
            set_dirty = 1;
        } else if (i == 2)
            house_set(e > 0);
        return;
    } else if (l == B_GLO) {
        if (i == 0) {
            play_set((uint32_t)clamp((int32_t)set.play + d, 0, 3));   /* (0.16: stops at its ends, as the others) */
            return;
        } else if (i == 1) {
            set.usb_full = (uint8_t)(e > 0);
            plat_usb_audio_full(set.usb_full);
        } else if (i == 2) {
            all_off();
            set.mpe_out = (uint8_t)(e > 0);
            mpe_config();
            glide_engines();             /* (MPE glide needs MPE OUT: the engines' own glide back without) */
        } else {
            int32_t at = 0;
            while (at < (int32_t)BEND_N - 1 && BEND_ORDER[at] != set.bend)
                at++;
            set.bend = BEND_ORDER[clamp(at + d, 0, (int32_t)BEND_N - 1)];
            mpe_config();
        }
        set_dirty = 1;
    } else if (l == B_LFO && rhy_pg < RHY_SHAPE) {   /* (0.18) a way to make the layer's own rhythm: RHYTHM becomes it */
        uint8_t *q = rhy_pg ? set.rhy_par[rhy_pg - 1u] : 0;
        if (arp_rhy() != RHY_STEPS && rhy_pg == 0u) {   /* (STEPS: from the rhythm playing when it fits 16 steps,
                                                         * repeated to fill) */
            uint32_t k, n;
            uint16_t v = 0;
            arp_rhythm();
            n = arp.rbase.n;
            if (n && n <= 16u) {
                for (k = 0; k < (16u % n ? n : 16u); k++)
                    v |= (uint16_t)((uint32_t)upi_onset(&arp.rbase, k) << k);
                set.rhy_steps = v;
            }
        }
        rhy_select(RHY_STEPS);
        if (set.rhy_mode != rhy_pg) {    /* (another way: as it makes it, no shaping) */
            set.rhy_mode = rhy_pg;
            set.arp_rot = set.arp_ons = set.rhy_short = set.rhy_long = set.rhy_pons = 0, set.rhy_prot = 0;
        }
        if (rhy_pg == 0u)                /* STEPS: the digit up or down */
            set.rhy_steps = (uint16_t)((set.rhy_steps & ~(15u << (4u * i)))
                                       | (((set.rhy_steps >> (4u * i)) + (uint32_t)d) & 15u) << (4u * i));
        else if (rhy_pg <= 2u) {         /* EUCLID, BARLOW: ONSETS 0 to STEPS, STEPS 1 to 64; ROTATE; WOLRAB */
            if (i == 0)
                q[0] = (uint8_t)clamp((int32_t)q[0] + d, 0, q[1]);
            else if (i == 1) {
                q[1] = (uint8_t)clamp((int32_t)q[1] + d, 1, (int32_t)UPI_MAX);
                if (q[0] > q[1])
                    q[0] = q[1];
                if (q[2] >= q[1] && rhy_pg == 1u)
                    q[2] = 0;
            } else if (i == 2)
                q[2] = rhy_pg == 1u ? (uint8_t)((q[2] + q[1] + (uint32_t)d) % q[1]) : (uint8_t)(d > 0);
        } else if (rhy_pg == 3u) {       /* MORSE: the word; SHORT and LONG, 1 to 8 steps */
            if (i == 0)
                q[0] = (uint8_t)((q[0] + RHY_NWORDS + (uint32_t)d) % RHY_NWORDS);
            else if (i < 3u)
                q[i] = (uint8_t)clamp((int32_t)q[i] + d, 1, 8);
        } else                           /* AKSAK: a part, empty to long-long */
            q[i] = (uint8_t)clamp((int32_t)q[i] + d, 0, 6);
        set_dirty = 1;
    } else if (l == B_LFO) {             /* (0.18) SHORT, LONG (0 as written, to 16), ROT BY (-15 to 15), ONS TO (0 to 64) */
        if (i == 0)
            set.rhy_short = (uint8_t)clamp((int32_t)set.rhy_short + d, 0, 16);
        else if (i == 1)
            set.rhy_long = (uint8_t)clamp((int32_t)set.rhy_long + d, 0, 16);
        else if (i == 2)
            set.rhy_prot = (int8_t)clamp((int32_t)set.rhy_prot + d, -15, 15);
        else
            set.rhy_pons = (uint8_t)clamp((int32_t)set.rhy_pons + d, 0, (int32_t)UPI_MAX);
        set_dirty = 1;
    } else if (l == B_ARP && arp_pg == 2u) {   /* SOURCE: LIVE, TAKE, BOTH; what sounds moves to its side at once */
        if (i == 0) {
            uint32_t src = (uint32_t)clamp((int32_t)arp_source() + d, 0, 2);
            if (src != arp_source()) {
                set.arp_latch = (uint8_t)((set.arp_latch & ~6u) | src << 1);   /* (its two bits only: RHYTHM above) */
                if (arp.on)
                    arp_handover(arp.on);
            }
        } else if (i == 1)               /* (0.18) RHYTHM: the list, not wrapping */
            rhy_select((uint32_t)clamp((int32_t)arp_rhy() + d, 0, (int32_t)arp_nrhy() - 1));
        else {                           /* (0.18) ROTATE, ONSETS: on whatever the rhythm is written in */
            arp_rhythm();
            if (arp.rbase.n && i == 2)   /* ROTATE: round the pattern */
                set.arp_rot = (uint8_t)((set.arp_rot + arp.rbase.n + (uint32_t)d) % arp.rbase.n);
            else if (arp.rbase.n) {      /* ONSETS: 1 to its steps; as written again: 0 */
                int32_t k = clamp((int32_t)upi_onsets(&arp.rbase) + d, 1, (int32_t)arp.rbase.n);
                set.arp_ons = (uint8_t)((uint32_t)k == arp_rhy_written ? 0u : (uint32_t)k);
            }
        }
        set_dirty = 1;
    } else if (l == B_ARP && arp_pg) {
        if (i == 0)
            set.arp_bpm = (uint8_t)clamp((int32_t)set.arp_bpm + e, 40, 240);
        else if (i == 1) {
            set.arp_latch = (uint8_t)((set.arp_latch & ~1u) | (e > 0 ? 1u : 0u));
            if (arp.on)
                arp_set(arp_latch_on() ? 2u : 1u);
        } else {                         /* VELO, FEEL: 0..100% in 10% steps (the nibble 1..11) */
            uint32_t sh = i == 2 ? 4u : 0u;
            int32_t c = (int32_t)((i == 2 ? arp_velo() : arp_feel()) / 10u) + 1 + e;
            c = clamp(c, 1, 11);
            set.arp_vel = (uint8_t)((set.arp_vel & ~(15u << sh)) | (uint32_t)c << sh);
        }
        set_dirty = 1;
    } else if (l == B_ARP) {
        if (i == 0)
            set.arp_mode = (uint8_t)((set.arp_mode + ARP_NMODES + (uint32_t)d) % ARP_NMODES), arp.pos = -1;
        else if (i == 1)
            set.arp_rate = (uint8_t)clamp(set.arp_rate + d, 0, 5);
        else if (i == 2)
            set.arp_gate = (uint8_t)clamp((int32_t)set.arp_gate + e * 5, 5, 100);
        else
            set.arp_oct = (uint8_t)clamp(set.arp_oct + d, 1, 4);
        set_dirty = 1;
    } else if (l == B_SEL) {             /* SCALE: a digit up or down (K1: 0 .. 4), the number at most 4095 */
        static const uint16_t P[4] = {1000, 100, 10, 1};
        uint32_t num = scale_num(), dg = num / P[i] % 10u;
        int32_t nd = clamp((int32_t)dg + e, 0, i == 0 ? 4 : 9);
        char t[20];
        scale_set(num - dg * P[i] + (uint32_t)nd * P[i]);
        set_dirty = 1;
        harmony_changed();
        int_text((int32_t)scale_num(), t);
        if (scale_name_of()) {
            text_cat(t, " ");
            text_cat(t, scale_name_of());
        }
        app_say("SCALE", t);
        return;
    } else if (l == B_SEQ) {
        if (i == 0)
            slot_step(d);
        else if (i == 1) {
            set.loop = (uint8_t)(e > 0);
            set_dirty = 1;
            app_say("LOOP", set.loop ? "ON" : "OFF");
        } else if (i == 2)
            arr_section_step(d);
        else
            arr_version_step(d);
        return;
    } else if (!set.page) {
        if (i == 0)
            set.quant = (uint8_t)clamp(set.quant + d, 0, 2);
        else if (i == 1) {
            set.tonic = (uint8_t)((set.tonic + 12u + (uint32_t)d) % 12u);
            harmony_changed();
        } else if (i == 2) {
            scale_step(d);
            harmony_changed();
            {
                char t[16];
                scale_text(t);
                app_say("SCALE", t);
            }
            set_dirty = 1;
            return;
        } else {
            char t[8];                   /* GLIDE: the engines' own, or MPE glide's time (glide_engines) */
            knob[SP_GLIDE] = (uint8_t)clamp((int32_t)knob[SP_GLIDE] + e * 2, 0, 127);
            set_dirty = 1;
            glide_engines();
            int_text(knob[SP_GLIDE], t);
            app_say("GLIDE", t);
            return;
        }
        set_dirty = 1;
    } else if (clp_on()) {
        static const char *const MAC_N[4] = {"BRITE", "TIMBR", "MOTN", "SPACE"};
        cc_turn(16u + i, clp_macro(i), e, MAC_N[i]);   /* Clipper's macros, CC 16..19: recorded */
        return;
    } else {
        static const uint8_t P[4] = {SP_TONE, SP_ATTACK, SP_DECAY, SP_REL};
        static const uint8_t CC[4] = {SYNTH_CC_TONE, SYNTH_CC_ATTACK, SYNTH_CC_DECAY, SYNTH_CC_REL};
        static const char *const N[4] = {"TONE", "ATTACK", "DECAY", "RELEASE"};
        turn_knob(P[i], CC[i], e, yard_label(P[i], N[i]));
        return;
    }
    knob_info(i, &label, val);
    app_say(label, val);
}

static void select_turn(int32_t e)       /* SELECT: what the context lists */
{
    int32_t l = layer_knobs(), d = e > 0 ? 1 : -1;
    if (l == L_CEDIT) {                  /* a Clipper sound's editing: its other page (the envelope: ENV) */
        static const char *const PG[CEDIT_PAGES] = {"ENGINE 1-4", "ENGINE 5-8", "LEVEL"};
        ui.cedit = (uint8_t)((ui.cedit + CEDIT_PAGES + (uint32_t)d) % CEDIT_PAGES);
        app_say("EDIT", PG[ui.cedit]);
        ui.redraw = 1;
        return;
    }
    if (l == B_EDIT) {                   /* the chord type, in its bank */
        set.type = (uint8_t)(set.bank * CHORD_BANK + (set.type % CHORD_BANK + CHORD_BANK + (uint32_t)d) % CHORD_BANK);
        ui.qlatch = (uint16_t)(1u << (set.type % CHORD_BANK));   /* (one quality: SELECT steps through them alone) */
        set_dirty = 1;
        if (ui.chord_n)
            chord_sound();
        app_say("TYPE", CHORD_TYPE_NAMES[set.type]);
    } else if (l == L_YEDIT) {           /* YARD's editing: the next page */
        static const char *const PG[YED_PAGES] = {"DETUNE SUB RES PLUCK", "WAVE PW NOISE FILTER", "ONSET ONSET LVL LEVEL",
                                                  "TABLE MORPH MORPH BY"};
        static const char *const WPG[YED_PAGES] = {"PLAYER", "HORN", "HANDS, LIFE", "ONSET ONSET LVL LEVEL"};
        ui.yfx = (uint8_t)((ui.yfx + YED_PAGES + (uint32_t)d) % YED_PAGES);
        app_say(yard_engine(), wind_on() ? WPG[ui.yfx] : PG[ui.yfx]);
        ui.redraw = 1;
    } else if (l == B_FX) {              /* the effects' other page (as EDIT's and ARP's: SELECT, the next page) */
        if (clp_on()) {
            fx_pg ^= 1u;
            app_say("FX", fx_pg ? "SPACE ROOM HOUSE" : "DRIVE CHORUS DELAY REVERB");
        } else {                         /* YARD: (0.20) HOUSE on or off */
            house_yard_on(!ybank.hon);
            house_save();
            app_say("HOUSE", ybank.hon ? "ON: EVERY SOUND" : "OFF");
        }
        ui.redraw = 1;
    } else if (l == B_GLO) {             /* USB: a computer, or host to a MIDI device (the Diosynth) */
        plat_usb_host(e > 0);
        app_say("USB", e > 0 ? "HOST: A DEVICE" : "TO A COMPUTER");
    } else if (l == L_TUNE)
        tune_step(d);
    else if (l == B_SEQ)
        slot_step(d);
    else if (l == B_LFO) {               /* (0.18) RHYTHM: its pages, SELECT's way round */
        static const char *const PG[RHY_PAGES] = {"STEPS (HEX)", "EUCLID", "BARLOW", "MORSE", "AKSAK",
                                                  "SHORT LONG ROT BY ONS TO"};
        rhy_pg = (uint8_t)((rhy_pg + RHY_PAGES + (uint32_t)d) % RHY_PAGES);
        app_say("RHYTHM", PG[rhy_pg]);
        ui.redraw = 1;
    } else if (l == B_ARP) {             /* ARP: its other page */
        static const char *const PG[3] = {"MODE RATE GATE OCTAVES", "TEMPO LATCH VELO FEEL", "SOURCE RHYTHM"};
        arp_pg = (uint8_t)((arp_pg + 3u + (uint32_t)d) % 3u);
        app_say("ARP", PG[arp_pg]);
        ui.redraw = 1;
    } else if (l == B_SEL) {             /* SCALE: the named scales */
        char t[16];
        scale_step(d);
        set_dirty = 1;
        harmony_changed();
        scale_text(t);
        app_say("SCALE", t);
    } else {                             /* the play pages: the next / previous family's first sound */
        sound_pick(d > 0 ? 5 : -5);
    }
}

/* MIDI in's notes: on QUANT FULL each to the nearest tone of the scale (scale_snap); a note's off and its
 * pressure follow its on, wherever the scale or QUANT has gone since */
static uint8_t in_map[16][128];          /* 1 + the note sounding for this channel's note; 0: none */
static uint8_t in_last;                  /* (the last note on, as played: the host's checks) */
static uint32_t midi_in_note(uint32_t st, uint32_t note, uint32_t vel)
{
    uint32_t ch = st & 15u, kind = st & 0xF0u, m;
    if (kind == 0x90u && vel) {
        m = set.quant == 2u ? scale_snap(note) : note;
        m = m > 127u ? 127u : m;
        in_map[ch][note] = (uint8_t)(m + 1u);
        in_last = (uint8_t)m;
        return m;
    }
    if (kind != 0x80u && kind != 0x90u && kind != 0xA0u)
        return note;                     /* (not a note: its first data byte as it came) */
    m = in_map[ch][note] ? in_map[ch][note] - 1u : note;
    if (kind != 0xA0u)
        in_map[ch][note] = 0;
    return m;
}

/* MIDI in while a recording plays (2026-11-22: the Diosynth overdubbing on its one channel): what comes in on
 * a channel the recording uses, or on channel 1 (MPE's master, whose breath, pressure and bend reach every voice),
 * goes to a member channel it does not use, highest first; so each overdub is on a channel of its own, and the
 * recording and the live part do not take each other's notes, breath or bend. None free: the first layer's channel.
 * A channel moves only while none of its notes is held */
static uint8_t in_remap[16], in_last_ch;
static uint32_t in_plan_key[3];
static int in_held(uint32_t c)           /* MIDI in's notes held on channel c */
{
    uint32_t k;
    for (k = 0; k < 128u; k++)
        if (in_map[c & 15u][k])
            return 1;
    return 0;
}
static void in_remap_plan(void)
{
    uint32_t i, used = 0, first = 16u, c, taken;
    if (in_plan_key[0] == take.count && in_plan_key[1] == take.start && in_plan_key[2] == (uint32_t)(uintptr_t)take.flat)
        return;                          /* (the same recording: as planned) */
    in_plan_key[0] = take.count, in_plan_key[1] = take.start, in_plan_key[2] = (uint32_t)(uintptr_t)take.flat;
    for (i = 0; i < take.count; i++) {
        uint32_t w = rec_word(&take, i), st = (w >> 16) & 0xFFu;
        if ((st & 0xF0u) == 0x90u && (w & 0x7Fu)) {
            used |= 1u << (st & 15u);
            if (first == 16u)
                first = st & 15u;
        }
    }
    taken = used | 1u;                   /* (never the master channel) */
    for (c = 0; c < 16u; c++) {
        uint32_t t;
        if (in_held(c))
            continue;                    /* (its notes are held where they went) */
        if (c && !(used >> c & 1u)) {
            in_remap[c] = (uint8_t)c;
            continue;
        }
        for (t = 15u; t > 0u && taken >> t & 1u; t--)
            ;
        if (t)
            taken |= 1u << t;
        in_remap[c] = (uint8_t)(t ? t : first < 16u ? first : c);
    }
}
/* (0.20) a key pressed while others are held: its note glides from one of theirs, mono (PLAY's MONO, or the sound's)
 * the latest pressed (the voice is there), poly the nearest not yet taken by another key in this scan and held at
 * least KEY_LEGATO_MS (a chord struck at once lands over a few ms: not legato); not while the ARP takes the keys (its
 * steps glide) */
#define KEY_LEGATO_MS 40u
static uint32_t key_seq;
static void key_glide(uint32_t k, uint32_t held, uint32_t *used, uint32_t now)
{
    uint32_t j, best = NKEYS;
    int32_t bd = 999, d;
    int mono = (set.play & 1u) || sound_mono();
    if (!glide_on() || arp.on)
        return;
    for (j = 0; j < NKEYS; j++) {
        if (!(held >> j & 1u) || (!mono && ((*used >> j & 1u) || now - ui.key_at[j] < KEY_LEGATO_MS)))
            continue;
        d = mvane_abs((int32_t)ui.key_note[j] - (int32_t)ui.key_note[k]);
        if (mono ? best == NKEYS || ui.key_seq[j] > ui.key_seq[best] : d < bd)
            best = j, bd = d;
    }
    if (best == NKEYS)
        return;
    *used |= 1u << best;
    gl_start(ui.key_ch[k], (int32_t)ui.key_note[best] - (int32_t)ui.key_note[k], glide_ms(), LIVE);
}

static uint32_t midi_in_ch(uint32_t st)  /* the channel it plays on: its own, or its overdub's */
{
    uint32_t c = st & 15u;
    if (player.playing) {
        in_remap_plan();
        c = in_remap[c];
    } else if (in_held(c))               /* (stopped with its notes held: they end where they went) */
        c = in_remap[c];
    else
        in_remap[c] = (uint8_t)c;
    in_last_ch = (uint8_t)c;
    return (st & 0xF0u) | c;
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, pass, now = plat_ms(), pkt, held0, glused;
    int port;
    int32_t e;
    sq_recover();                        /* a lost event: the engine set right, once the render has caught up */
    if (house_dirty && now - house_at > 2000u)   /* (0.20) the house set on a YARD sound's FX page, kept */
        house_save();
    arp_tick(now);
    xr_watch();
    pc_log();
    glide_tick();
    if (plat_midi_out_link() != ui.link) {   /* a new USB connection: tell it this is MPE */
        ui.link = plat_midi_out_link();
        mpe_config();
    }
    {                                    /* USB host (GLO + SELECT): what happened, once */
        static const char *const M[7] = {"", "LOOKING", "OFF", "DEVICE", "NOT MIDI", "NO POWER", "LOST"};
        int m = plat_usb_host_msg();
        if (m > USBH_MSG_NONE && m <= USBH_MSG_LOST)
            app_say("USB HOST", m == USBH_MSG_MIDI && plat_usb_host_name()[0] ? plat_usb_host_name() : M[m]);
        if (plat_usb_lost())
            all_off();
    }
    while (plat_midi_in(&pkt, &port)) {  /* MIDI in plays the synth and goes into the history (not echoed) */
        static uint8_t bank[2];          /* (0.20) Bank Select's CC0 and CC32, for the next Program Change */
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24 & 0x7Fu;
        if ((st & 0xF0u) == 0xB0u && (d1 == 0u || d1 == 32u)) {
            bank[d1 ? 1 : 0] = (uint8_t)d2;
            continue;
        }
        if ((st & 0xF0u) == 0xC0u) {     /* CC0 0: the place in PRESETS' list (CC32 x 128 + the program); CC0 1 to 4:
                                          * a sound by its code, as the .mid files write it (pc_code14) */
            if (!bank[0])
                sound_by_place(bank[1] * 128u + d1);
            else if (bank[0] <= 4u)
                sound_by_code(pc_code16((uint32_t)(bank[0] - 1u) << 12 | (((uint32_t)bank[1] << 7 | d1) & 0x0FFFu)));
            continue;
        }
        if (st >= 0x80u && st < 0xF0u) {
            uint32_t out = midi_in_ch(st);   /* (first: its channel, while its note is still held) */
            if ((st & 0xF0u) == 0xE0u && !(st & 15u) && (out & 15u)) {   /* (0.20) channel 1's bend moved to a
                                          * member: the synths read channel 1's at 2 semitones, a member's at 48 */
                int32_t v = (int32_t)((pkt >> 16 & 0x7Fu) | (pkt >> 24 & 0x7Fu) << 7) - 8192;
                v = 8192 + v * 2 / 48;
                pkt = (pkt & 0xFFFFu) | (uint32_t)(v & 0x7F) << 16 | (uint32_t)(v >> 7) << 24;
            }
            bus(out, midi_in_note(st, (pkt >> 16) & 0x7Fu, pkt >> 24), pkt >> 24, TO_SYNTH | TO_HIST);
        }
    }
    touch_poll();
    keys = touch_keys();
    held0 = ui.keys, glused = 0;
    for (pass = 0; pass < 2u * NKEYS; pass++) {   /* presses first, then releases: a chord change in one scan
                                                   * holds its common tones */
        uint32_t bit, v, releasing;
        k = pass % NKEYS;
        bit = 1u << k;
        releasing = !(keys & bit) && (ui.keys & bit);
        if (releasing != (pass >= NKEYS))
            continue;
        if ((keys & bit) && !(ui.keys & bit)) {
            v = touch_vel(k);
            ui.vel[k] = (uint8_t)(v ? v : 100u);
            ui.prs[k] = ui.prs_sent[k] = 0;
            if (set.mode)
                chord_key_down(k, ui.vel[k]);
            else {
                ui.key_ch[k] = (uint8_t)mpe_channel();
                ui.key_note[k] = (uint8_t)out_note((int32_t)(set.quant ? scale_snap(53u + k) : 53u + k));
                ui.key_seq[k] = ++key_seq, ui.key_at[k] = now;
                key_glide(k, held0 & keys & ~bit, &glused, now);
                bus(0x90u | ui.key_ch[k], ui.key_note[k], ui.vel[k], LIVE);
            }
        } else if (releasing) {
            if (set.mode) {
                static const uint8_t BKQ[11] = PLAT_BLACK_KEYS;
                uint32_t q;
                for (q = 0; q < CHORD_BANK; q++)
                    if (BKQ[q] == k)
                        qual_key(q, 0);
                if (ui.chord_key == (int32_t)k && !ui.hold)
                    chord_release();
            } else
                bus(0x80u | ui.key_ch[k], ui.key_note[k], 0, LIVE);
        } else if (keys & bit) {         /* pressure: at most 50 a second a key, and only real changes */
            uint32_t p = touch_pressure(k), d = p > ui.prs_sent[k] ? p - ui.prs_sent[k] : ui.prs_sent[k] - p;
            ui.prs[k] = (uint8_t)p;
            if (d >= 2u && now - ui.prs_at[k] >= 20u) {
                ui.prs_sent[k] = (uint8_t)p;
                ui.prs_at[k] = now;
                if (!set.mode)
                    bus(0xD0u | ui.key_ch[k], p, 0, LIVE);
                else if (ui.chord_key == (int32_t)k)
                    bus(0xD0u, p, 0, LIVE);   /* a chord's pressure on the master channel: every voice */
            }
        }
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        if (k == B_OCTDN || k == B_OCTUP) {
            uint32_t other = k == B_OCTDN ? B_OCTUP : B_OCTDN;
            if (btn >> other & 1u) {     /* both: panic, everything off */
                all_off();
                arp_clear();
                bus(0xB0u, 123u, 0u, TO_SYNTH | TO_OUT);
                app_say("PANIC", "ALL OFF");
            } else {
                int32_t o = clamp(set.octave + (k == B_OCTUP ? 1 : -1), -2, 2);
                char t[4];
                if (o != set.octave) {
                    all_off();
                    set.octave = (int8_t)o;
                    set_dirty = 1;
                    t[0] = o < 0 ? '-' : '+', t[1] = (char)('0' + (o < 0 ? -o : o)), t[2] = 0;
                    app_say("OCTAVE", t);
                }
            }
        } else if (k == B_EDIT || k == B_FX || k == B_ENV || k == B_GLO || k == B_SEQ || k == B_SEL || k == B_ARP
                   || k == B_LFO) {      /* a layer: held, or a tap opens it (0.18: LFO is RHYTHM's) */
            ui.held = (int8_t)k;
            ui.held_used = 0;
        } else if (k == B_HOME) {        /* the knobs' page: PLAY / SOUND (GLO and EDIT, which follow it, stay open) */
            if (ui.latched != B_GLO && ui.latched != B_EDIT)
                ui.latched = -1;
            if (ui.held >= 0)
                ui.held_used = 1;
            set.page ^= 1u;
            set_dirty = 1;
            app_say("KNOBS", set.page ? "SOUND" : "PLAY");
        } else if (k == B_REC)
            ui.rec_t = now ? now : 1u;
        else if (k == B_PLAY && (ui.held == B_ARP || ui.latched == B_ARP || arp.on)) {
            /* (0.16) PLAY while the ARP is engaged (its layer open or held, or running: ARP lit): the ARP on,
             * off; with SEQ's layer open or held too, the recording with it (both stop if either runs, else both
             * start) */
            int seq = ui.held == B_SEQ || ui.latched == B_SEQ, on = seq ? !(arp.on || player.playing) : !arp.on;
            if (ui.held >= 0)
                ui.held_used = 1;
            if ((arp.on != 0) != on)
                arp_set(on ? (arp_latch_on() ? 2u : 1u) : 0u);
            if (seq && on && !player.playing && take.count)
                take_play(now);
            else if (seq && !on && player.playing)
                rec_play_stop(&player, play_emit, 0);
            app_say("ARP", !on ? "OFF" : arp_latch_on() ? "ON, LATCH" : "ON");
        } else if (k == B_PLAY) {
            if (player.playing) {
                rec_play_stop(&player, play_emit, 0);
                app_say("RECORDING", "STOPPED");
            } else if (take.count) {
                take_play(now);
                app_say("RECORDING", "PLAYING");
            } else
                app_say("RECORDING", "EMPTY");
        } else if (k == B_SAVE && layer_now() == B_LFO) {   /* (0.18) RHYTHM and SAVE: the rhythm kept in your list */
            if (ui.held >= 0)
                ui.held_used = 1;
            rhy_store();
        } else if (k == B_SAVE && layer_now() == B_SEL) {   /* SEL (SCALE) and SAVE: the scale kept in the list */
            if (ui.held >= 0)
                ui.held_used = 1;
            scale_store();
        } else if (k == B_SAVE && sound_layer()) {   /* EDIT on SOUND, ENV or FX and SAVE: this sound kept,
                                                      * YARD's or Clipper's: tapped, kept; held, a favourite too
                                                      * (again on a favourite: no longer), below */
            if (ui.held >= 0)
                ui.held_used = 1;
            ui.save_t = now ? now : 1u;
        } else if (k == B_SAVE) {
            int bad;
            rt_flash();
            uint32_t i;
            (void)i;
            set_p_put(knob);             /* the knobs as set, not as a take left them */
            {                            /* (0.18) what it kept, said: the settings, and the recording when it changed */
                char t[48];                  /* ("SETTINGS + RECORDING 8", "SETTINGS, REC 8 AT END": 22) */
                int took = take_dirty && !player.playing;
                bad = 0;
                if (took)                /* (0.21: the recording first: an arrangement kept teaches the taste, which
                                          * the settings then keep) */
                    bad |= take_save() != 0;
                else if (take_dirty)     /* playing: kept as soon as it stops (take_autosave) */
                    take_pending = 1;
                {
                    settings_t st = set;
                    int sbad;
                    st.sound = sound_to_store();
                    sbad = plat_store_save(OBJ_SETTINGS, &st, sizeof st) != 0;
                    if (!sbad)
                        set_dirty = 0;
                    bad |= sbad;
                }
                t[0] = 0;
                text_cat(t, "SETTINGS");
                if (took || take_pending) {
                    char n[4] = {(char)('1' + set.slot), 0, 0, 0};
                    text_cat(t, took ? " + RECORDING " : ", REC ");   /* (23 a line at most) */
                    text_cat(t, n);
                    if (!took)
                        text_cat(t, " AT END");
                }
                app_say(bad ? "SAVE" : "SAVED", bad ? "FAILED" : t);
            }
        }
    }
    if (ui.held >= 0 && !(btn >> ui.held & 1u)) {   /* a layer button let go: a tap opens or closes its page */
        if (!ui.held_used)               /* (0.16: ARP as the other layers; PLAY starts and stops it) */
            ui.latched = ui.latched == ui.held ? -1 : ui.held;
        ui.held = -1;
        for (k = EN_K1; k < NE; k++)     /* (0.16) the knobs' labels unlit: they are another layer's now */
            ui.knob_at[k] = 0;
        ui.redraw = 1;
    }
    if (ui.save_t && (!(btn >> B_SAVE & 1u) || now - ui.save_t >= 700u)) {   /* SAVE on a sound's layer */
        int fav = 0;
        if (btn >> B_SAVE & 1u)          /* (held: the favourite flips) */
            fav = (cuser_on() ? cuser_fav[(pl_now() & 0x0FFFu) % YB_N] : user_on() ? yuser_fav[(pl_now() & 0x0FFFu) % YB_N]
                               : 0) ? -1 : 1;
        ui.save_t = 0;
        if (!fav && fac_level_save())    /* (0.17.1) a factory sound, only its LEVEL changed: kept for it */
            ;
        else if (clp_on())
            clp_user_store(fav);
        else
            yard_store(fav);
    }
    if (ui.rec_t) {                      /* REC: held, the whole history; a tap, the last phrase */
        if (btn >> B_REC & 1u) {
            if (now - ui.rec_t >= 700u) {
                ui.rec_t = 0;
                if (player.playing && set.loop)
                    ov_undo();
                else
                    capture(0);
            }
        } else {
            ui.rec_t = 0;
            if (player.playing && set.loop)
                ov_rec_tap();
            else
                capture(PHRASE_GAP_MS);
        }
    }
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        ui.knob_at[k] = now ? now : 1u;
        if (ui.held >= 0)
            ui.held_used = 1;
        if (k == EN_ALGO) {
            all_off();
            set.mode = (uint8_t)(e > 0);
            set_dirty = 1;
            glide_engines();             /* (MPE glide: in CHORDS only) */
            app_say("MODE", set.mode ? "CHORDS" : "NOTES");
        } else if (k == EN_PRESET) {     /* PRESETS: the sound (0 mvane yard's saw, then Clipper's by family) */
            sound_pick(e);
        } else if (k == EN_SELECT)
            select_turn(e);
        else
            knob_turn(k - EN_K1, e);
        ui.redraw = 1;
    }
    if (ui.resound_at && (int32_t)(now - ui.resound_at) >= 0) {   /* the held chord, on the new sound */
        ui.resound_at = 0;
        if (ui.chord_key >= 0 && !ui.chord_n)
            chord_sound();
    }
    if (player.playing && !rec_play_poll(&player, now, play_emit, 0)) {
        if (set.loop && take.duration_ms) {   /* LOOP: again, on the beat it ended (the scale it plays in kept;
                                               * a new layer: it is in the scale now set) */
            uint16_t m = pl_mask;
            uint8_t t = pl_tonic;
            uint32_t b = player.start_ms + take.duration_ms;
            int layer = ov_pass_end(b);
            take_play(b);
            if (!layer)
                pl_mask = m, pl_tonic = t;
            rec_play_poll(&player, now, play_emit, 0);
        }
        ui.redraw = 1;
    }
    if (!player.playing && (ov.on || ov.armed))   /* stopped (PLAY, another slot, a capture): no overdub */
        ov_off(), ui.redraw = 1;
    if (!player.playing && arp_has_take())   /* (0.17.1) stopped: the recording's notes leave the ARP (LATCH too) */
        arp_drop_take();
    if (keys != ui.keys || btn != ui.btn)
        ui.redraw = 1;
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn | (set_dirty || take_dirty ? 1u << B_SAVE : 0u)
                  | (player.playing || arp.on ? 1u << B_PLAY : 0u)   /* (the recording's or the ARP's) */
                  | (layer_now() >= 0 ? 1u << layer_now() : 0u) | (set.page ? 1u << B_HOME : 0u)
                  | (arp.on ? 1u << B_ARP : 0u),
              keys | (ui.hold && set.mode ? 1u << HOLD_KEY : 0u) | (set.mode ? qual_leds() : 0u));
    plat_play_red(0);
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------------ screen --- */
static void label_value(int32_t x, int32_t y, const char *label, const char *value)
{
    cv_text(x, y, &FONT_XS, label, C_GRAY);
    cv_text(x, y + 14, &FONT_S, value, C_HI);
}

/* (0.17, discoverability) the sound's layers' line: its engine, and where the rest of the sound is */
static void sound_layers_line(const char *engine)
{
    int32_t x = cv_text(10, 26, &FONT_XS, engine ? engine : "", C_HI);
    cv_text(x + 8, 26, &FONT_XS, "EDIT  ENV  FX", C_DIM);
}

static void draw(void)
{
    char t[96];                          /* (the chord line: tonic, scale, quality, style, voices, bass, number: 24 overran) */
    uint32_t now = plat_ms(), i;
    int32_t lay = layer_now();
    cv_begin(240, 32, C_BLACK);
    if (now < ui.msg_until) {
        int32_t x = cv_text(10, 6, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 6, &FONT_B, ui.msg[1], C_HI);
    } else {
        const char *sn = sound_name();
        if (lay >= 0)                    /* a layer open: its name, lit */
            cv_text(10, 6, &FONT_B, layer_name(lay), C_WHITE);
        else if (plat_usb_host_state())  /* USB hosting a device: no computer meanwhile (GLO + SELECT left: back) */
            cv_text(10, 6, &FONT_B, "USB HOST", C_HI);
        else {
            int32_t x = cv_text(10, 6, &FONT_B, set.mode ? "CHORDS" : "NOTES", C_HI);
            if (arp.on)                  /* the ARP on: said beside it */
                cv_text(x + 6, 10, &FONT_XS, arp.on == 2u ? "ARP LATCH" : "ARP", C_WHITE);
        }
        cv_text(230 - text_w(&FONT_B, sn), 6, &FONT_B, sn, C_WHITE);
    }
    cv_blit(0, 0);

    cv_begin(240, 64, C_BLACK);          /* what sounds: the chord's name, or the notes held; a layer's own page */
    if (lay == B_SEQ && set.page) {      /* (0.22) TUNING: the setting, and the last chord read: over which fundamental,
                                          * each of its notes' offset from equal temperament (cents) and harmonic */
        static const char *const NN[12] = {"C", "C#", "D", "EB", "E", "F", "F#", "G", "AB", "A", "BB", "B"};
        const int_reading *r = player.playing && arr_heard() && arr_pl.rd_ok ? &arr_pl.rd : ch_rd_ok ? &ch_rd : 0;
        cv_text(10, 2, &FONT_S, TUNE_N[set.tune % 4u], set.tune ? C_WHITE : C_GRAY);
        if (!set.tune)
            cv_text(10, 24, &FONT_XS, "EVERY NOTE AS THE KEYS HAVE IT", C_GRAY);
        else if (!r)
            cv_text(10, 24, &FONT_XS, "NO CHORD READ YET: PLAY ONE", C_GRAY);
        else {
            char l1[48], l2[48], n[12];
            uint32_t pc, k = 0;
            l1[0] = l2[0] = 0;
            for (pc = 0; pc < 12u; pc++) {
                uint32_t p = (r->root + pc) % 12u;   /* (from the root up) */
                int32_t c;
                char *l;
                if (!(r->mask >> p & 1u))
                    continue;
                l = k++ < 4u ? l1 : l2;
                c = (int32_t)(r->off[p] + (r->off[p] < 0.0f ? -0.5f : 0.5f));
                text_cat(l, NN[p]);
                text_cat(l, c < 0 ? "-" : "+");
                int_text(c < 0 ? -c : c, n);
                text_cat(l, n);
                text_cat(l, "(");
                int_text(r->h[p], n);
                text_cat(l, n);
                text_cat(l, ") ");
            }
            n[0] = 0;
            text_cat(n, NN[r->fund % 12u]);
            cv_text(cv_text(150, 6, &FONT_XS, "OVER ", C_GRAY), 6, &FONT_XS, n, C_HI);
            cv_text(10, 22, &FONT_XS, l1, C_WHITE);
            cv_text(10, 32, &FONT_XS, l2, C_WHITE);
        }
        cv_text(10, 44, &FONT_XS, "SELECT / K1: TUNING   (HARMONIC)", C_GRAY);
    } else if (lay == B_SEQ) {           /* TAKES: the eight slots, the current one lit, the full ones filled */
        for (i = 0; i < TAKE_SLOTS; i++) {
            int32_t x = 10 + (int32_t)i * 28, full = i == set.slot ? take.count != 0 : takes_size(i) > 16;
            char d[3] = {(char)('1' + i), 0, 0};
            cv_rect(x, 6, 24, 30, i == set.slot ? C_HI : full ? C_WHITE : C_LINE);   /* (0.16: a full one plainly filled) */
            if (!full)
                cv_rect(x + 2, 8, 20, 26, C_BLACK);
            cv_text(x + 8, 13, &FONT_S, d, full ? C_BLACK : i == set.slot ? C_HI : C_GRAY);
        }
        cv_text(10, 44, &FONT_XS, arr_heard() ? "K3: SECTION   K4: VERSION   SAVE: KEEP IT"
                                  : "FILLED: A RECORDING   SELECT: SLOT   K2: LOOP", C_GRAY);
    } else if (lay == B_LFO) {           /* (0.18) RHYTHM: its name and UPI, its steps as it plays now, the pages */
        char nm[16], tx[24], pat[UPI_MAX + 1u];
        uint32_t k, c = 0, ons = 0;
        arp_rhythm();
        rhy_name(arp_rhy(), nm), rhy_text(arp_rhy(), tx);
        cv_text(10, 2, &FONT_S, nm, C_WHITE);
        if (tx[0] && (arp_rhy() != RHY_STEPS || set.rhy_mode))
            cv_text(130, 4, &FONT_XS, tx, C_GRAY);
        for (k = 0; k < arp.rbase.n && k < 40u; k++) {   /* (as set: heard from the pattern's next start) */
            int o = upi_onset(&arp.rbase, k);
            pat[c++] = !o ? '.' : upi_accent(&arp.rbase, ons) ? '>' : 'X';
            ons += (uint32_t)o;
        }
        pat[c] = 0;
        cv_text(10, 24, &FONT_XS, arp.rbase.n ? pat : "EVERY STEP (EVEN)", C_GRAY);
        {
            static const char *const H[RHY_PAGES] = {"HEX: A DIGIT A BEAT", "EUCLID: ONSETS OVER STEPS",
                                                     "BARLOW: ONSETS BY WEIGHT", "MORSE: WORD, SHORT, LONG",
                                                     "AKSAK: FOUR PARTS", "SHAPE: ANY RHYTHM"};   /* (40 a line) */
            char h[48];
            h[0] = 0;
            text_cat(h, H[rhy_pg % RHY_PAGES]);
            text_cat(h, "   SAVE: KEEP");
            cv_text(10, 44, &FONT_XS, h, C_GRAY);
        }
    } else if (lay == B_ARP) {           /* ARP: its modes, the one set lit; the tempo; on / latch */
        int32_t x = 10;
        char bp[32];
        if (arp_pg == 2u) {              /* (0.18) RHYTHM: its name and UPI, then its steps (X onset, > accented, . rest) */
            char pat[UPI_MAX + 1u];
            uint32_t k, c = 0, ons = 0;
            arp_rhythm();
            {
                char nm[16], tx[24];
                rhy_name(arp_rhy(), nm), rhy_text(arp_rhy(), tx);
                cv_text(10, 2, &FONT_XS, nm, C_WHITE);
                if (tx[0])
                    cv_text(120, 2, &FONT_XS, tx, C_GRAY);
            }
            for (k = 0; k < arp.rbase.n && k < 40u; k++) {
                int o = upi_onset(&arp.rbase, k);
                pat[c++] = !o ? '.' : upi_accent(&arp.rbase, ons) ? '>' : 'X';
                ons += (uint32_t)o;
            }
            pat[c] = 0;
            cv_text(10, 18, &FONT_XS, arp.rbase.n ? pat : "EVERY STEP", C_GRAY);
        } else
        {   /* the modes in the knob's order, a second row when the next would not fit */
            int32_t y = 2;
            for (i = 0; i < ARP_NMODES; i++) {
                if (x + text_w(&FONT_XS, ARP_MODES[i]) > 236)
                    x = 10, y = 18;
                x = cv_text(x, y, &FONT_XS, ARP_MODES[i], i == set.arp_mode ? C_WHITE : C_GRAY) + 8;
            }
        }
        bp[0] = 0;
        text_cat(bp, arp.on ? "ARP ON" : "ARP OFF");
        text_cat(bp, arp_latch_on() ? ", LATCH" : "");
        if (arp_source()) {
            text_cat(bp, ", ");
            text_cat(bp, ARP_SOURCES[arp_source()]);
        }
        text_cat(bp, "   ");
        {
            char n[8];
            int_text(set.arp_bpm, n);
            text_cat(bp, n);
        }
        text_cat(bp, " BPM");
        cv_text(10, 32, &FONT_S, bp, arp.on ? C_HI : C_GRAY);
        cv_text(10, 50, &FONT_XS, arp_pg == 2u ? "SELECT: MODE, RATE ...   PLAY: ON, OFF"
                                  : arp_pg ? "SELECT: SOURCE, RHYTHM   PLAY: ON, OFF" : "SELECT: TEMPO, LATCH, VELO   PLAY: ON, OFF",
                C_GRAY);
    } else if (lay == B_GLO) {           /* SETTINGS / MORE: where the other half is, and the USB port */
        int h = plat_usb_host_state();
        cv_text(10, 4, &FONT_S, set.page ? "MORE: THE OUTPUT" : "SETTINGS: PLAYING, USB", C_WHITE);
        cv_text(10, 22, &FONT_S, set.page ? "HOME: PLAY, USB, MPE, BEND" : "HOME: PHONES MAX, SPREAD, LOUD", C_GRAY);
        cv_text(10, 44, &FONT_XS, h ? "USB: HOSTING A DEVICE   SELECT LEFT: COMPUTER" : "USB: TO A COMPUTER   SELECT RIGHT: HOST",
                h ? C_HI : C_GRAY);
    } else if (lay == B_SEL) {           /* SCALE: the number, its name, its twelve pitch classes from the key */
        uint32_t m = scale_mask();
        char nb[16];
        int_text((int32_t)scale_num(), nb);
        cv_text(10, 2, &FONT_L, nb, C_WHITE);
        if (scale_name_of())
            cv_text(120, 4, &FONT_S, scale_name_of(), C_HI);
        else if (scale_listed() >= 0)
            cv_text(120, 4, &FONT_S, "SAVED", C_GRAY);
        for (i = 0; i < 12u; i++) {
            int32_t x = 120 + (int32_t)i * 9, on = m >> i & 1u;
            cv_rect(x, 24, 7, 7, on ? (i ? C_WHITE : C_HI) : C_LINE);
            if (!on)
                cv_rect(x + 1, 25, 5, 5, C_BLACK);
        }
        cv_text(10, 44, &FONT_XS, "K1-K4: DIGITS  SELECT: THE LIST  SAVE: KEEP IT", C_GRAY);
    } else if (lay == B_EDIT && sound_edit() && clp_on()) {   /* SOUND: a Clipper sound's two pages */
        static const char *const PG[CEDIT_PAGES] = {"ENGINE 1-4", "5-8", "LEVEL"};
        int32_t x = 10;
        for (i = 0; i < CEDIT_PAGES; i++)
            x = cv_text(x, 4, &FONT_S, PG[i], i == ui.cedit % CEDIT_PAGES ? C_WHITE : C_GRAY) + 12;
        sound_layers_line(clp_sound_engine(clp_at()));
        cv_text(10, 44, &FONT_XS, "SELECT: NEXT PAGE   SAVE: KEEP THE SOUND", C_GRAY);
    } else if (lay == B_ENV) {           /* ENV: the envelope, every sound */
        cv_text(10, 4, &FONT_S, clp_on() ? "ATTACK DECAY SUSTAIN RELEASE" : clair_on() ? "SUSTAIN DECAY RING RELEASE"
                                                                     : "ATTACK DECAY PLUCK RELEASE", C_WHITE);
        sound_layers_line(clp_on() ? clp_sound_engine(clp_at()) : yard_engine());
        cv_text(10, 44, &FONT_XS, "SAVE: KEEP THE SOUND", C_GRAY);
    } else if (lay == B_FX && clp_on()) {   /* FX: the sends, then SPACE and ROOM */
        cv_text(10, 4, &FONT_S, "1/2 SENDS", fx_pg ? C_GRAY : C_WHITE);
        cv_text(84, 4, &FONT_S, ybank.hon ? "2/2 SPACE ROOM HOUSE" : "2/2 SPACE ROOM", fx_pg ? C_WHITE : C_GRAY);
        sound_layers_line(clp_sound_engine(clp_at()));
        cv_text(10, 44, &FONT_XS, "SELECT: NEXT PAGE   SAVE: KEEP THE SOUND", C_GRAY);
    } else if (lay == B_FX) {            /* FX: YARD's are the house effects (0.20) */
        cv_text(10, 4, &FONT_S, ybank.hon ? "HOUSE EFFECTS (EVERY SOUND)" : "HOUSE EFFECTS: OFF", C_WHITE);
        sound_layers_line(yard_engine());
        cv_text(10, 44, &FONT_XS, ybank.hon ? "SELECT: HOUSE OFF   A TURN: KEPT IN 2 S" : "A TURN OR SELECT: HOUSE ON", C_GRAY);
    } else if (lay == B_EDIT && sound_edit()) {   /* SOUND: YARD's three pages */
        /* (0.16, the first user test: three pages' names did not fit) this page's, then the next one's */
        static const char *const YPG[YED_PAGES] = {"1/4 DETUNE SUB RES PLUCK", "2/4 WAVE PW NOISE FILTER",
                                                   "3/4 ONSET, LEVEL", "4/4 TABLE MORPH"};
        static const char *const WPG[YED_PAGES] = {"1/4 PLAYER: MOUTH, AIR", "2/4 HORN: REED, BELL", "3/4 HANDS, LIFE, HORNS",
                                                   "4/4 ONSET, LEVEL"};
        static const char *const CPG[YED_PAGES] = {"1/4 TONE: BODY, BELL", "2/4 STRIKE, RING, ROOM", "3/4 TOUCH, SUSTAIN",
                                                   "4/4 ONSET, LEVEL"};   /* (0.22) CLAIR's */
        const char *const *PG = wind_on() ? WPG : clair_on() ? CPG : YPG;
        char nx[32] = "NEXT: ";
        text_cat(nx, PG[(ui.yfx + 1u) % YED_PAGES] + 4);
        cv_text(10, 4, &FONT_S, PG[ui.yfx % YED_PAGES], C_WHITE);
        cv_text(10, 22, &FONT_S, nx, C_GRAY);
        cv_text(10, 44, &FONT_XS, "SELECT: NEXT PAGE   SAVE: KEEP THE SOUND", C_GRAY);
    } else if (lay == B_EDIT) {          /* CHORD: the black keys' types in this bank */
        int32_t x = 10;
        for (i = 0; i < CHORD_BANK; i++) {
            uint32_t ty = set.bank * CHORD_BANK + i;
            x = cv_text(x, i < 5u ? 4 : 22, &FONT_S, CHORD_TYPE_NAMES[ty], qual_eff() >> i & 1u ? C_WHITE : C_GRAY) + 10;
            if (i == 4u)
                x = 10;
        }
        cv_text(10, 44, &FONT_XS, set.bank ? "BLACK KEYS: QUALITIES   SELECT: TYPE" : "BLACK KEYS: FROM THE SCALE   SELECT: TYPE",
                C_GRAY);
    } else if (set.mode) {
        if (ui.chord_name[0])
            cv_text((240 - text_w(&FONT_L, ui.chord_name)) / 2, 2, &FONT_L, ui.chord_name,
                    ui.chord_n ? C_WHITE : C_DIM);
        t[0] = 0;
        text_cat(t, NOTE_N[set.tonic]);
        text_cat(t, " ");
        if (scale_name_of())
            text_cat(t, scale_name_of());
        text_cat(t, "  ");
        {
            char ql[24];
            qual_label(ql);
            text_cat(t, ql);
            if (set.quant == 2u && set.bank && qual_eff())
                text_cat(t, " IN SCALE");   /* (0.16: QUANT FULL bends the quality to the scale: Cm7, not "M7") */
        }
        text_cat(t, " ");
        text_cat(t, CHORD_STYLE_NAMES[set.style]);
        {
            char nv[4] = {' ', ' ', (char)('0' + set.voices), 0};
            text_cat(t, nv);
        }
        text_cat(t, set.bass ? "+BASS" : "");
        {
            char pcs[8] = "  ";
            int_text((int32_t)scale_num(), pcs + 2);   /* the set's number (music-suite: C major 2741) */
            text_cat(t, pcs);
        }
        cv_text(10, 44, &FONT_XS, t, C_GRAY);
        if (ui.hold)
            cv_text(200, 44, &FONT_XS, "HOLD", C_HI);
    } else {
        int32_t x = 10;
        for (i = 0; i < NKEYS && x < 220; i++)
            if (ui.keys >> i & 1u)
                x = cv_text(x, 14, &FONT_M, NOTE_N[ui.key_note[i] % 12u], C_WHITE) + 8;
    }
    cv_blit(0, 34);

    cv_begin(240, 36, C_BLACK);          /* the knobs: what they are here, the one turning lit */
    for (i = 0; i < 4u; i++) {
        const char *lb;
        int lit = ui.knob_at[EN_K1 + i] && now - ui.knob_at[EN_K1 + i] < 1200u;
        knob_info(i, &lb, t);
        /* (0.16, the first user test: "PHONES MAXSPREAD") each in its 56 px column: a smaller font when it is wider */
        cv_text(8 + (int32_t)i * 58, 0, text_w(&FONT_XS, lb) > 55 ? &FONT_T : &FONT_XS, lb, lit ? C_WHITE : C_GRAY);
        cv_text(8 + (int32_t)i * 58, 14, text_w(&FONT_S, t) > 55 ? &FONT_XS : &FONT_S, t, lit ? C_WHITE : C_HI);
    }
    cv_blit(0, 100);

    cv_begin(240, 100, C_BLACK);         /* the history and the take */
    cv_rect(10, 0, 220, 1, C_LINE);
    time_text(ui.hist_ms, t);
    label_value(10, 6, "HISTORY", t);
    int_text((int32_t)(rec_count(&hist) * 100u / HIST_WORDS), t);
    text_cat(t, "% FULL");
    cv_text(80, 20, &FONT_XS, t, C_DIM);
    if (hist.full)                       /* the history reached a capture not yet saved */
        cv_text(150, 20, &FONT_XS, "FULL: SAVE", C_HI);
    else if (rec_sleeping(&hist, now) && rec_count(&hist))
        cv_text(150, 20, &FONT_XS, "ASLEEP", C_DIM);
    t[0] = 0;
    if (take.count)
        time_text(take.duration_ms, t);
    else
        text_cat(t, "EMPTY");
    {
        char l[16] = "RECORDING ";
        l[10] = (char)('1' + set.slot), l[11] = 0;
        text_cat(l, "/8");
        label_value(10, 42, l, t);
    }
    if (player.playing) {
        time_text(now - player.start_ms, t);
        cv_text(80, 56, &FONT_S, t, C_WHITE);
        if (ov.on || ov.armed) {
            char o[20] = "OVERDUB ";
            if (ov.armed)
                text_cat(o, "AT TOP");
            else {
                int_text(ov.layers + 1, o + 8);
                if (ov.ending)
                    text_cat(o, " END");
            }
            cv_text(130, 58, &FONT_XS, o, C_HI);
        } else
            cv_text(130, 58, &FONT_XS, set.loop ? "LOOPING" : "PLAYING", C_HI);
    } else if (old_take)
        cv_text(80, 58, &FONT_XS, "0.4'S RECORDING: SAVE KEEPS IT", C_HI);
    else if (take_dirty)
        cv_text(80, 58, &FONT_XS, "NOT SAVED", C_DIM);
    {                                    /* the bottom line: the render's load, missed deadlines and lost events on
                                          * the left, larger; the play mode, the sound's cost and the USB host on the
                                          * right, each only where it fits (none overlaps) */
        static const char *const COST_N[2] = {"EZ", "HRD"};
        static const char *const PLAY_S[4] = {"POLY", "MONO", "POLY+BR", "MONO+BR"};
        const char *ps = sound_mono() && !(set.play & 1u) ? "MONO SOUND" : PLAY_S[set.play];
        char x[12];
        int32_t l, r = 230, w;
        uint32_t c = clp_on() ? clp_sound_cost(clp_at()) : wind_on() ? 1u : 0u;   /* (WINDCORE: HRD) */
        t[0] = 0;
        text_cat(t, "CPU ");
        int_text((int32_t)plat_cpu_pct(), x);
        text_cat(t, x);
        text_cat(t, "%");
        l = cv_text(10, 81, &FONT_S, t, C_WHITE) + 4;
        /* x2 while the second core takes half the voices (Clipper's and YARD's), x1 when it does not run (not
         * started, or given up: plat_cpu2_gave_up) */
        l = cv_text(l, 82, &FONT_XS, plat_cpu2_on() ? "x2" : "x1", plat_cpu2_on() ? C_GRAY : C_HI) + 10;
        t[0] = 0;
        text_cat(t, "XR ");
        int_text((int32_t)plat_xruns(), x);
        text_cat(t, x);
        l = cv_text(l, 81, &FONT_S, t, plat_xruns() ? C_HI : C_GRAY) + 4;
        if (xr_sw || xr_fl) {            /* of them, within a second of a change of sound (SW), of a flash write (FL) */
            t[0] = 0;
            if (xr_sw) {
                int_text((int32_t)xr_sw, t);
                text_cat(t, " SW");
            }
            if (xr_fl) {
                char y[12];
                int_text((int32_t)xr_fl, y);
                text_cat(t, xr_sw ? " " : "");
                text_cat(t, y);
                text_cat(t, " FL");
            }
            l = cv_text(l, 82, &FONT_XS, t, C_HI) + 4;
        }
        l += 6;
        if (sq_lost) {                   /* events the render's queue lost (each recovered) */
            t[0] = 0;
            text_cat(t, "Q ");
            int_text((int32_t)sq_lost, x);
            text_cat(t, x);
            l = cv_text(l, 81, &FONT_S, t, C_HI) + 10;
        }
        {                                /* the worst block since the latest change of sound past its first second, and
                                          * in that second (% of the block's time: 100 misses it) */
            t[0] = 0;
            text_cat(t, "PK ");
            int_text((int32_t)rt_pk, x);
            text_cat(t, x);
            text_cat(t, " SW ");
            int_text((int32_t)rt_sw, x);
            text_cat(t, x);
            l = cv_text(l, 82, &FONT_XS, t, rt_pk >= 90u || rt_sw >= 90u ? C_HI : C_GRAY) + 8;
        }
        w = text_w(&FONT_XS, ps);
        if (r - w >= l) {
            cv_text(r - w, 82, &FONT_XS, ps, set.play || sound_mono() ? C_HI : C_GRAY);
            r -= w + 8;
        }
        {                                /* the sound's measured cost (tools/clp_cost.c); the saw: LIGHT (about 12%
                                          * on the FM-1 with a chord, under any of Clipper's: the maintainer 2026-11-22) */
            w = text_w(&FONT_XS, COST_N[c & 1u]);
            if (r - w >= l) {
                cv_text(r - w, 82, &FONT_XS, COST_N[c & 1u], C_GRAY);
                r -= w + 8;
            }
        }
        if (plat_usb_host_state()) {
            const char *h = plat_usb_host_state() == USBH_CONNECTED ? "HOST" : "HOST..";
            w = text_w(&FONT_XS, h);
            if (r - w >= l)
                cv_text(r - w, 82, &FONT_XS, h, C_HI);
        }
    }
    cv_blit(0, 140);
}

static void speak(void)
{
    char t[64];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        text_cat(t, set.mode ? "CHORDS. " : "NOTES. ");
        text_cat(t, NOTE_N[set.tonic]);
        text_cat(t, " ");
        {
            char sc[16];
            scale_text(sc);
            text_cat(t, sc);
        }
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.chord_key = -1;
    ui.held = ui.latched = -1;
    ui.qlatch = (uint16_t)(1u << (set.type % CHORD_BANK));   /* the last quality, latched (a combination is the
                                                             * moment's: not kept across a power cycle) */
    ui.link = ~plat_midi_out_link();     /* the first frame sends the MPE configuration */
    ui.redraw = 1;
}

/* (0.18, the maintainer: "still not clear what saves a take") A recording captured (REC), overdubbed or sent from the
 * computer, and not saved yet, is kept in its slot by itself once the playing rests: nothing playing, no overdub,
 * the history asleep (SLEEP_MS without a note). A flash write silences the sound while it erases (fm1-base), so it
 * waits for silence; SAVE while the recording plays asks for the same, at its end. A write that fails is not
 * retried by itself (each try silences the sound), but a change to the recording (take_changed) or a SAVE does
 * retry it. Until 2026-12 nothing cleared the failure but a SAVE while stopped, so autosave stayed off for the
 * slot, and a SAVE while playing was ignored */
static void take_autosave(uint32_t now)
{
    if (!take_dirty) {
        take_save_failed = 0, take_pending = 0;
        return;
    }
    if (player.playing || ov.on || ov.armed || (take_save_failed && !take_pending) || !MVY_TAKE_FLASH)
        return;
    if (take_pending || (rec_sleeping(&hist, now) && !arr_heard())) {   /* (0.21: an arrangement only by SAVE) */
        char n[4] = {(char)('1' + set.slot), 0, 0, 0};
        uint16_t picks = set.arr_picks;
        rt_flash();
        take_pending = 0;
        if (take_save() != 0) {
            take_save_failed = 1;
            app_say("RECORDING", "NOT SAVED");
            return;
        }
        if (set.arr_picks != picks) {    /* (0.21) an arrangement kept (SAVE as it played): the taste it taught too */
            settings_t st = set;
            set_p_put(knob);
            st = set, st.sound = sound_to_store();
            if (plat_store_save(OBJ_SETTINGS, &st, sizeof st) == 0)
                set_dirty = 0;
        }
        app_say("RECORDING SAVED", n);
        ui.redraw = 1;
    }
}
void app_frame(void)
{
    uint32_t now = plat_ms();
    input();
    speak();
    if (now - ui.hist_at >= 500u) {      /* the history's reach and the load on screen, twice a second */
        ui.hist_at = now;
        ui.hist_ms = rec_span_ms(&hist, now);
        ui.redraw = 1;
    }
    take_autosave(now);
    arr_tick();                          /* (0.21) arranging: a chunk a frame */
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (ui.redraw) {
        ui.redraw = 0;
        draw();
    }
}

/* --------------------------------------------------------------- companion --- */
/* files after the settings object: the slots' takes, take1.mvt .. take8.mvt (tools/yard.py, web/) */
static char take_names[TAKE_SLOTS][12];
static int write_slot = -1;
int app_file(uint32_t i, plat_file_info_t *f)
{
    int n;
    if (i >= TAKE_SLOTS)
        return -1;
    n = takes_size(i);
    if (!take_names[i][0]) {
        text_cat(take_names[i], "take");
        take_names[i][4] = (char)('1' + i), take_names[i][5] = 0;
        text_cat(take_names[i], ".mvt");
    }
    f->name = take_names[i];
    f->kind = PLAT_FK_PATTERN;
    f->flags = PLAT_FF_READ | PLAT_FF_WRITE | PLAT_FF_DELETE;
    f->size = n > 0 ? (uint32_t)n : 0u;
    f->room = 4u * (REC_HEAD_WORDS + TAKE_MAX);
    return 0;
}
int app_file_read(uint32_t i, uint32_t off, uint8_t *dst, uint32_t n)
{
    int size = takes_size(i);
    const uint8_t *p = takes_data(i);
    uint32_t k;
    if (size < 0 || !p || off > (uint32_t)size || n > (uint32_t)size - off)
        return -1;
    for (k = 0; k < n; k++)
        dst[k] = p[off + k];
    return 0;
}
int app_file_begin(uint32_t i, uint32_t size)
{
    rt_flash();
    if (size > 4u * (REC_HEAD_WORDS + TAKE_MAX))
        return -1;
    write_slot = (int)i;
    return takes_begin(i, size);
}
int app_file_write(uint32_t i, uint32_t off, const uint8_t *src, uint32_t n)
{
    return (int)i == write_slot ? takes_write(off, src, n) : -1;
}
int app_file_commit(uint32_t i, uint32_t size, uint32_t crc)
{
    int rc = (int)i == write_slot ? takes_commit(crc) : -1;
    (void)size;
    write_slot = -1;
    if (!rc && i != set.slot && i < TAKE_SLOTS && !player.playing) {
        char t[16] = "RECORDING ";
        t[10] = (char)('1' + i), t[11] = 0;
        if (take_dirty)                  /* (an unsaved take here: kept; the new one waits in its slot) */
            app_say(t, "IN: SEQ TO PLAY");
        else {                           /* a take from the computer: its slot is the current one, PLAY plays it (the maintainer,
                                          * 2026-11-22: no more SEQ and SELECT after each transfer) */
            set.slot = (uint8_t)i;
            set_dirty = 1;
            old_take = 0;
            take_load();
            app_say(t, "FROM THE COMPUTER");
        }
        ui.redraw = 1;
    } else if (!rc && i == set.slot) {   /* the current slot from the computer: the take PLAY plays */
        take_load();
        ui.redraw = 1;
    }
    return rc;
}
int app_file_delete(uint32_t i)
{
    int rc = takes_delete(i);
    if (!rc && i == set.slot)
        take.count = 0, take_dirty = 0, ui.redraw = 1, arr_forget();
    return rc;
}
int app_file_busy(void) { return player.playing; }
void app_file_changed(uint32_t obj)
{
    rt_flash();
    uint32_t i;
    if (obj == OBJ_YARD) {               /* the user's YARD sounds from the computer: the sound playing stays the same
                                          * one (a user sound gone: SAW) */
        set.sound = sound_to_store();
        yard_bank_load();
        plist_build();
        sound_from_store();
        sound_change_hold();
        ui.redraw = 1;
        return;
    }
    if (obj != OBJ_SETTINGS)
        return;
    settings_load();
    phones_apply();
    sound_from_store();
    set_p_get(knob);
    for (i = 0; i < SP_N; i++)
        synth_set(i, knob[i]);
    set_dirty = 0;
    ui.redraw = 1;
}

#ifdef PLAT_HOST
#include <stdio.h>
#include <stdlib.h>
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    uint32_t i, n;
    (void)c, (void)d;
    if (!strcmp(cmd, "sound")) {         /* sound NAME (one word: _ for a space): the first of that name on PRESETS,
                                          * picked as PRESETS picks */
        uint32_t k, j;
        char want[24];
        for (j = 0; j < 23u && a[j]; j++)
            want[j] = a[j] == '_' ? ' ' : a[j];
        want[j] = 0;
        for (k = 0; k < plist_n; k++) {
            uint16_t c = plist[k];
            const char *nm = (c & PL_KIND) == PL_CLP ? clp_sound_name(c & 0x0FFFu)
                             : (c & PL_KIND) == PL_CUSER ? cuser_name[(c & 0x0FFFu) % YB_N]
                             : (c & PL_KIND) == PL_USER ? yuser[(c & 0x0FFFu) % YB_N].name
                                                        : SYNTH_SOUNDS[(c & 0x0FFFu) % SYNTH_NSOUNDS].name;
            if (!strcmp(nm, want))
                break;
        }
        if (k == plist_n) {
            printf("fail no sound %s\n", want);
            return 1;
        }
        set.sound = (uint16_t)(k ? k - 1u : plist_n - 1u);
        sound_pick(1);
        printf("ok\n");
        return 1;
    }
    if (!strcmp(cmd, "cbank_glassy")) {  /* as a file from the computer would: a Clipper sound GLASSY in slot 2,
                                          * GLASS PAD with BRITE (its M1) 84 and CHORUS 6, the reverb HALL */
        cb_sound_t *b = &ybank.c[1];
        uint32_t at, key;
        const char *nm = "GLASSY";
        for (at = 0; at < clp_sounds() && strcmp(clp_sound_name(at), "GLASS PAD"); at++)
            ;
        key = clp_sound_key(at);
        mvane_zero(b, sizeof *b);
        for (n = 0; nm[n]; n++)
            b->name[n] = nm[n];
        b->flags = 1, b->engine = (uint8_t)(key >> 8), b->preset = (uint8_t)key, b->rtype = 2, b->n = 2;
        b->ch[0].id = 122, b->ch[0].lo = 84, b->ch[1].id = 34, b->ch[1].lo = 6;   /* (HYBRID's BRITE: M1, 0..127) */
        printf(plat_store_save(OBJ_YARD, &ybank, sizeof ybank) ? "fail\n" : "ok\n");
        app_file_changed(OBJ_YARD);
        return 1;
    }
    if (!strcmp(cmd, "stored_sound")) {  /* the sound as a settings record holds it (before 0.10: a place in the old
                                          * order; 0x8000 | key since), read as at the start */
        set.sound = (uint16_t)strtoul(a, 0, 0);
        sound_from_store();
        printf("ok\n");
        return 1;
    }
    if (!strcmp(cmd, "settings_10")) {   /* a 0.10 settings record (MVA7), YARD's nine: then reboot */
        settings_10_t o;
        uint32_t i;
        mvane_zero(&o, sizeof o);
        o.magic = SET_MAGIC_10, o.mode = 1, o.tonic = 3, o.scale = 0, o.octave = 0;
        for (i = 0; i < SP_N_10; i++)
            o.p[i] = (uint8_t)(10u + 10u * i);   /* ... pluck (the ninth) 90 */
        o.type = CHORD_BANK + 1u, o.style = CHORD_OPEN, o.bass = 1, o.usb_full = 1, o.voices = 5, o.bank = 1;
        o.play = 0, o.slot = 1, o.sound = 0x4000u, o.quant = 1, o.mpe_out = 1, o.bend = 2, o.page = 0;
        printf(plat_store_save(OBJ_SETTINGS, &o, sizeof o) ? "fail\n" : "ok\n");
        return 1;
    }
    if (!strcmp(cmd, "settings_18")) {   /* (0.19) 0.18's record (MVA=, 532 bytes): these settings, ROTATE 3; then reboot:
                                          * all kept, TABLE MORPH MORPH BY 0 */
        settings_t o = set;
        o.magic = SET_MAGIC_18, o.arp_rot = 3, o.table = 99, o.morph = 99, o.mmod = 99;   /* (past 532: not written) */
        printf(plat_store_save(OBJ_SETTINGS, &o, SETTINGS_18_SIZE) ? "fail\n" : "ok\n");
        return 1;
    }
    if (!strcmp(cmd, "settings_18a")) {  /* (0.18) an 0.18 build's record (MVA;, 56 bytes): RHYTHM TRESILLO in arp_latch,
                                          * ROTATE 2; then reboot: both kept, no rhythms of yours */
        settings_t o = set;
        o.magic = SET_MAGIC_18A, o.arp_latch = (uint8_t)((o.arp_latch & 7u) | 1u << 3), o.arp_rot = 2, o.arp_ons = 0;
        printf(plat_store_save(OBJ_SETTINGS, &o, SETTINGS_18A_SIZE) ? "fail\n" : "ok\n");
        return 1;
    }
    if (!strcmp(cmd, "settings_17")) {   /* (0.18) a 0.17 record (MVA:, 52 bytes): these settings, RHYTHM TRESILLO, then
                                          * reboot: RHYTHM kept, ROTATE and ONSETS 0 */
        settings_t o = set;
        o.magic = SET_MAGIC_17, o.arp_latch = (uint8_t)((o.arp_latch & 7u) | 1u << 3);
        printf(plat_store_save(OBJ_SETTINGS, &o, SETTINGS_17_SIZE) ? "fail\n" : "ok\n");
        return 1;
    }
    if (!strcmp(cmd, "settings_09")) {   /* a 0.9 settings record (MVA6) stored, as 0.9 saved it: then reboot */
        settings_09_t o;
        uint32_t i;
        o.magic = SET_MAGIC_09, o.mode = 1, o.tonic = 5, o.scale = 0, o.octave = 0;
        for (i = 0; i < SP_N_09; i++)
            o.p[i] = (uint8_t)(10u + 10u * i);   /* tone 10, release 20, glide 30, attack 40 */
        o.type = CHORD_BANK + 1u, o.style = CHORD_OPEN, o.bass = 1, o.usb_full = 1, o.voices = 5, o.bank = 1;
        o.play = 0, o.slot = 2, o.sound = 1, o.quant = 1, o.mpe_out = 1, o.bend = 2, o.page = 0;
        printf(plat_store_save(OBJ_SETTINGS, &o, sizeof o) ? "fail\n" : "ok\n");
        return 1;
    }
    if (!strcmp(cmd, "clickreset")) {    /* (0.22) the click meter from here (expect click) */
        ck_max = 0;
        return 1;
    }
    if (strcmp(cmd, "flood"))
        return 0;
    n = (uint32_t)atoi(a);
    for (i = 0; i < n; i++)              /* channel pressure on channel 2, straight to the render's queue */
        bus(0xD1u, i & 0x7Fu, 0, TO_SYNTH);
    if (!strcmp(b, "off"))               /* then, before the render runs: the chord let go, or the first degree's */
        all_off();
    else if (!strcmp(b, "chord")) {
        ui.chord_key = 0;
        chord_sound();
    }
    printf("ok\n");
    return 1;
}

int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "mode"))
        *got = set.mode;
    else if (!strcmp(what, "tonic"))
        *got = set.tonic;
    else if (!strcmp(what, "scale"))
        *got = set.scale;
    else if (!strcmp(what, "pl_last"))   /* a take playing: its last note on, as it sounds */
        *got = pl_last;
    else if (!strcmp(what, "playing"))
        *got = player.playing;
    else if (!strcmp(what, "loop"))
        *got = set.loop;
    else if (!strcmp(what, "overdub"))   /* 0 off, 1 at the top, 2 on, 3 ending */
        *got = ov.on ? 2 + ov.ending : ov.armed;
    else if (!strcmp(what, "layers"))
        *got = ov.layers;
    else if (!strcmp(what, "arp"))       /* 0 off, 1 on, 2 latch */
        *got = arp.on;
    else if (!strcmp(what, "arp_n"))     /* its notes */
        *got = arp.n;
    else if (!strcmp(what, "arp_snd"))   /* its notes sounding now */
        *got = arp.snd_n;
    else if (!strcmp(what, "arp_sum")) { /* (0.17.1) its notes' sum (which notes it holds) */
        uint32_t k;
        *got = 0;
        for (k = 0; k < arp.n; k++)
            *got += arp.note[k];
    } else if (!strcmp(what, "arp_vel"))   /* (0.17) the last step's velocity */
        *got = arp_last_vel;
    else if (!strcmp(what, "arp_rhy"))   /* (0.18) RHYTHM: its place in the list (0 EVEN) */
        *got = (int)arp_rhy();   /* (MVA<: set.rhy) */
    else if (!strcmp(what, "arp_mask"))  /* (0.18) the pattern as it plays now: its steps' bits (step 0 bit 0; 31 at most) */
        *got = (int)(arp_rhythm(), (uint32_t)(arp.rhy.on & 0x7FFFFFFFu));
    else if (!strcmp(what, "arp_len"))   /* its steps */
        *got = (int)(arp_rhythm(), arp.rhy.n);
    else if (!strcmp(what, "rhy_steps")) /* STEPS as a number: bit i step i (0xDADA, K1 to K4 D A D A: 0xADAD, 44461) */
        *got = set.rhy_steps;
    else if (!strcmp(what, "tune"))      /* (0.22) TUNING: 0 EQUAL, 1 JUST 7/4 ALL, 2 DOM, 3 NO 7/4 */
        *got = set.tune;
    else if (!strncmp(what, "tune_pc", 7) || !strncmp(what, "tune_ch", 7) || !strncmp(what, "arr_cents", 9)) {
        /* CHORDS' last reading: pitch class N's offset (tenths of a cent; -9999 not in the chord); a channel's tuning
         * (tune_chN, 0-15); the arranger's part N's (arr_centsN) */
        int k = atoi(what + (what[0] == 'a' ? 9 : 7));
        float c = what[0] == 'a' ? (k >= 0 && k < (int)ARR_MAX_PARTS ? arr_pl.cents[k] : 0.0f)
                : what[5] == 'c' ? (k >= 0 && k < 16 ? tune_c[k] : 0.0f)
                : ch_rd_ok && k >= 0 && k < 12 && (ch_rd.mask >> k & 1u) ? ch_rd.off[k] : -999.9f;
        *got = (int)(c * 10.0f + (c < 0.0f ? -0.5f : 0.5f));
    } else if (!strncmp(what, "tune_note", 9)) {   /* the chord sounding (CHORDS): MIDI note N's tuning, its channel's
                                                  * (tenths of a cent; -9999 not sounding) */
        int k = atoi(what + 9);
        uint32_t i;
        float c = -999.9f;
        for (i = 0; i < ui.chord_n; i++)
            if (ui.chord_note[i] == k)
                c = tune_c[ui.chord_ch[i]];
        *got = (int)(c * 10.0f + (c < 0.0f ? -0.5f : 0.5f));
    } else if (!strcmp(what, "tune_fund"))   /* CHORDS' last reading: its fundamental's pitch class (-1: none) */
        *got = ch_rd_ok ? ch_rd.fund : -1;
    else if (!strcmp(what, "arr_sec"))   /* (0.21) the arranger: the section heard (0 none), 1 SOLI .. 3 CHOIR */
        *got = arr_heard() ? arrg.sec : 0;
    else if (!strcmp(what, "arr_busy"))  /* arranging */
        *got = arrg.busy;
    else if (!strcmp(what, "arr_ver"))   /* the version heard, 1..3 */
        *got = arrg.ver + 1;
    else if (!strcmp(what, "arr_nver"))  /* versions found */
        *got = arr_tk.nver;
    else if (!strcmp(what, "arr_line"))  /* the line's notes */
        *got = arr_tk.nline;
    else if (!strcmp(what, "arr_frames"))   /* the chords found under it */
        *got = arr_tk.nframes;
    else if (!strcmp(what, "arr_picks")) /* versions kept (and learned from) */
        *got = set.arr_picks;
    else if (!strcmp(what, "arr_taste")) {   /* how far the taste moved: the sum of |difference| (thousandths) */
        uint32_t f;
        *got = 0;
        for (f = 0; f < SET_TASTE_N; f++)
            *got += set.arr_taste[f] < 0 ? -set.arr_taste[f] : set.arr_taste[f];
    }
    else if (!strcmp(what, "take_dirty"))   /* (0.18) the recording not saved yet */
        *got = take_dirty;
    else if (!strcmp(what, "take_pending"))   /* SAVE while it played: kept at its end */
        *got = take_pending;
    else if (!strcmp(what, "rhy_pons"))
        *got = set.rhy_pons;
    else if (!strcmp(what, "rhy_prot"))
        *got = set.rhy_prot;
    else if (!strcmp(what, "rhy_user"))  /* your rhythms kept */
        *got = nrhy_user;
    else if (!strcmp(what, "rhy_short"))
        *got = set.rhy_short;
    else if (!strcmp(what, "rhy_long"))
        *got = set.rhy_long;
    else if (!strcmp(what, "arp_rot"))   /* (0.18) RHYTHM's ROTATE */
        *got = set.arp_rot;
    else if (!strcmp(what, "arp_ons"))   /* (0.18) RHYTHM's ONSETS (0: as written) */
        *got = set.arp_ons;
    else if (!strcmp(what, "arp_steps")) {   /* (0.18) the pattern the ARP plays, transformed, as steps in binary
                                              * read left to right as a number: step 0 the highest digit (9 steps at most) */
        uint32_t k, v = 0;
        arp_rhythm();
        for (k = 0; k < arp.rhy.n && k < 9u; k++)
            v = v * 10u + (uint32_t)upi_onset(&arp.rhy, k);
        *got = (int)v;
    } else if (!strcmp(what, "arp_onsets"))   /* (0.18) its onsets */
        *got = (int)(arp_rhythm(), upi_onsets(&arp.rhy));
    else if (!strcmp(what, "arp_src"))   /* (0.17.1) SOURCE: 0 LIVE, 1 TAKE, 2 BOTH */
        *got = (int)arp_source();
    else if (!strcmp(what, "arp_note"))  /* the last it played */
        *got = arp.snd_n ? arp.snd_note[0] : -1;
    else if (!strcmp(what, "pcs_named")) /* the scale has a name (the list's, the user's, or a known one) */
        *got = scale_name_of() != 0;
    else if (!strcmp(what, "in_ch"))     /* MIDI in: the channel its last message played on (0: MIDI's 1) */
        *got = in_last_ch;
    else if (!strcmp(what, "us_n"))      /* the user's scales */
        *got = nus;
    else if (!strcmp(what, "pcs"))       /* the scale's number */
        *got = (int)scale_num();
    else if (!strcmp(what, "in_last"))   /* MIDI in: the last note on, as it plays */
        *got = in_last;
    else if (!strcmp(what, "in_held")) { /* MIDI in: the notes on, not yet off */
        int c = 0, a, b;
        for (a = 0; a < 16; a++)
            for (b = 0; b < 128; b++)
                c += in_map[a][b] != 0;
        *got = c;
    }
    else if (!strcmp(what, "type"))
        *got = set.type;
    else if (!strcmp(what, "style"))
        *got = set.style;
    else if (!strcmp(what, "old_take"))
        *got = old_take;
    else if (!strcmp(what, "sound"))
        *got = set.sound;
    else if (!strcmp(what, "scale_n"))
        *got = (int)clp_sounds();
    else if (!strcmp(what, "slot"))
        *got = set.slot;
    else if (!strcmp(what, "note_last"))   /* the last key's note (NOTES) */
        *got = ui.key_note[1];
    else if (!strcmp(what, "chord_key"))
        *got = ui.chord_key;
    else if (!strcmp(what, "layer"))
        *got = layer_now();
    else if (!strcmp(what, "page"))
        *got = set.page;
    else if (!strcmp(what, "mpe_out"))
        *got = set.mpe_out;
    else if (!strcmp(what, "bend"))      /* (0.20) BEND, MPE OUT's members' range in semitones */
        *got = (int)bend_now();
    else if (!strcmp(what, "quant"))
        *got = set.quant;
    else if (!strcmp(what, "bass"))
        *got = set.bass;
    else if (!strcmp(what, "bank"))
        *got = set.bank;
    else if (!strcmp(what, "nvoices2"))
        *got = set.voices;
    else if (!strcmp(what, "play"))
        *got = set.play;
    else if (!strcmp(what, "nvoices"))
        *got = set.voices;
    else if (!strcmp(what, "hold"))
        *got = ui.hold;
    else if (!strcmp(what, "cores"))   /* the second core takes jobs: 2, else 1 */
        *got = plat_cpu2_on() ? 2 : 1;
    else if (!strcmp(what, "sound_key"))   /* engine << 8 | preset of the sound (-1: the saw); stored: as saved */
        *got = clp_on() ? (int)clp_sound_key(clp_at()) : -1;
    else if (!strcmp(what, "sound_stored"))
        *got = sound_to_store();
    else if (!strcmp(what, "mono"))     /* the sound is a mono one */
        *got = sound_mono();
    else if (!strcmp(what, "family"))   /* its family: 0 CHORDS EZ .. 6 OTHER */
        *got = sound_fam(set.sound);
    else if (!strcmp(what, "yard_i"))   /* YARD's own sound playing (its place in SYNTH_SOUNDS), -1 another */
        *got = (pl_now() & PL_KIND) == PL_YARD ? (int)(pl_now() & 0x0FFFu) : -1;
    else if (!strcmp(what, "user"))     /* a user's YARD sound plays */
        *got = user_on();
    else if (!strcmp(what, "chord_sum")) {   /* the notes sounding, summed (a voicing's fingerprint) */
        uint32_t i;
        *got = 0;
        for (i = 0; i < ui.chord_n; i++)
            *got += ui.chord_note[i];
    } else if (!strcmp(what, "nyuser"))   /* the user's YARD sounds */
        *got = nyuser;
    else if (!strcmp(what, "brite"))    /* Clipper's sound's BRITE macro now (CC 16) */
        *got = (int)clp_macro(0);
    else if (!strcmp(what, "chorus"))   /* .. its CHORUS send (CC 93) */
        *got = (int)clp_fx(1);
    else if (!strcmp(what, "space"))    /* .. its SPACE macro (CC 19; 0.17: FX's second page too) */
        *got = (int)clp_macro(3);
    else if (!strcmp(what, "fac_level"))   /* (0.17.1) the user's level of the factory sound playing, half dB */
        *got = fac_level(fac_key());
    else if (!strcmp(what, "nuser_all"))   /* the user's sounds, YARD's and Clipper's */
        *got = nyuser + ncuser;
    else if (!strcmp(what, "clp_level"))   /* (0.17.1) a Clipper sound's LEVEL, half dB */
        *got = clp_level();
    else if (!strcmp(what, "house"))    /* (0.17) the house effects on */
        *got = ybank.hon;
    else if (!strcmp(what, "reverb"))   /* the reverb's model now */
        *got = (int)clp_reverb_type();
    else if (!strcmp(what, "fav"))      /* (0.17) the sound playing is a favourite */
        *got = cuser_on() ? cuser_fav[(pl_now() & 0x0FFFu) % YB_N] : user_on() ? yuser_fav[(pl_now() & 0x0FFFu) % YB_N] : 0;
    else if (!strcmp(what, "ncuser"))   /* the user's Clipper sounds */
        *got = ncuser;
    else if (!strcmp(what, "cuser"))    /* a user's Clipper sound plays */
        *got = cuser_on();
    else if (!strcmp(what, "qlatch"))   /* the latched qualities (bit i: the i-th black key), 0: single notes */
        *got = ui.qlatch;
    else if (!strcmp(what, "sq_lost"))  /* the render queue's lost events, and its recoveries */
        *got = (int)sq_lost;
    else if (!strcmp(what, "sq_recoveries"))
        *got = (int)sq_recoveries;
    else if (!strcmp(what, "chord_n"))
        *got = ui.chord_n;
    else if (!strcmp(what, "voices"))   /* the engine's that plays */
        *got = (int)(eng_now ? clp_voices() : synth_voices());
    else if (!strcmp(what, "hist"))
        *got = (int)rec_count(&hist);
    else if (!strcmp(what, "hist_ms"))
        *got = (int)rec_span_ms(&hist, plat_ms());
    else if (!strcmp(what, "take"))
        *got = (int)take.count;
    else if (!strcmp(what, "take_ms"))
        *got = (int)take.duration_ms;
    else if (!strcmp(what, "playing"))
        *got = player.playing;
    else if (!strcmp(what, "decay"))     /* YARD's parameters now */
        *got = (int)synth_param(SP_DECAY);
    else if (!strcmp(what, "res"))
        *got = (int)synth_param(SP_RES);
    else if (!strcmp(what, "detune"))
        *got = (int)synth_param(SP_DETUNE);
    else if (!strcmp(what, "sub"))
        *got = (int)synth_param(SP_SUB);
    else if (!strcmp(what, "pluck"))
        *got = (int)synth_param(SP_PLUCK);
    else if (!strcmp(what, "wave"))      /* YARD's WAVE, PW, NOISE, FILTER now */
        *got = (int)synth_param(SP_WAVE);
    else if (!strcmp(what, "pw"))
        *got = (int)synth_param(SP_PW);
    else if (!strcmp(what, "noise"))
        *got = (int)synth_param(SP_NOISE);
    else if (!strcmp(what, "fmode"))
        *got = (int)synth_param(SP_FMODE);
    else if (!strcmp(what, "clp_e1"))    /* Clipper's sound: its first EDIT value, its attack */
        *got = (int)clp_param_get(118);
    else if (!strcmp(what, "clp_atk"))
        *got = (int)clp_param_get(1);
    else if (!strcmp(what, "spread"))    /* MPE glide's SPREAD; how many voices glide now */
        *got = set.spread;
    else if (!strcmp(what, "gliding")) {
        uint32_t k;
        *got = 0;
        for (k = 0; k < GL_N; k++)
            *got += gl[k].on;
    } else if (!strcmp(what, "engine_glide"))   /* the engines' own glide now */
        *got = (int)synth_param(SP_GLIDE);
    else if (!strcmp(what, "loud"))      /* LOUD: 0 OFF, 1 +3 DB, 2 +6 DB */
        *got = set.loud & 3u;
    else if (!strcmp(what, "vcomp"))    /* (0.17.2) POLY COMP: 0 OFF, 1 HALF, 2 FULL */
        *got = set.loud >> 2;
    else if (!strcmp(what, "phones"))    /* PHONES MAX, 2..20 (5% each) */
        *got = set.phones;
    else if (!strcmp(what, "gain"))      /* the render's gain at MASTER's top (4096 MASTER all the way) */
        *got = (int)app_gain(4096u);
    else if (!strcmp(what, "cedit"))     /* a Clipper sound's editing page */
        *got = ui.cedit;
    else if (!strcmp(what, "onset"))     /* YARD's ONSET: its type, 0 OFF .. 10 */
        *got = (int)SYNTH_ONSET(synth_param(SP_ONSET));
    else if (!strcmp(what, "onset_lvl"))
        *got = (int)synth_param(SP_ONSET_LVL);
    else if (!strcmp(what, "level"))     /* YARD's LEVEL, 64 0 dB */
        *got = (int)synth_param(SP_LEVEL);
    else if (!strcmp(what, "table"))     /* (0.19) YARD's TABLE: 0 WAVE, 1..6 Vane's */
        *got = (int)SYNTH_TABLE(synth_param(SP_TABLE));
    else if (!strcmp(what, "wind"))      /* (0.19) a WINDCORE sound plays */
        *got = wind_on();
    else if (!strcmp(what, "clair"))     /* (0.22) a CLAIR sound plays */
        *got = clair_on();
    else if (!strcmp(what, "horns"))     /* its HORNS, and the horns sounding */
        *got = (int)SYNTH_HORNS(synth_param(SP_WAVE));
    else if (!strcmp(what, "core1"))     /* (0.19) the voices' share of each core, % */
        *got = (int)synth_core_pct(0);
    else if (!strcmp(what, "core2"))
        *got = (int)synth_core_pct(1);
    else if (!strcmp(what, "horns_on"))
        *got = (int)synth_wind_sounding();
#ifdef PLAT_HOST
    else if (!strcmp(what, "click"))     /* (0.22) the sharpest corner since clickreset (click_meter) */
        *got = (int)ck_max;
#endif
    else if (!strcmp(what, "morph"))
        *got = (int)synth_param(SP_MORPH);
    else if (!strcmp(what, "mmod"))
        *got = (int)synth_param(SP_MMOD);
    else if (!strcmp(what, "yfx"))       /* YARD's FX page */
        *got = ui.yfx;
    else if (!strcmp(what, "yard_split"))   /* YARD's blocks the second core took part in */
        *got = (int)synth_split_blocks();
    else if (!strcmp(what, "clp_glide"))   /* Clipper's sound's GLIDE (the PLAY page's, given at each load) */
        *got = (int)clp_glide();
    else if (!strcmp(what, "glide"))     /* GLIDE (the PLAY page's: the legato glide's time) */
        *got = (int)knob[SP_GLIDE];
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else
        return 0;
    return 1;
}
#endif
