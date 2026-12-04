/* SPDX-License-Identifier: GPL-3.0-only */
/* mvane yard's settings record (OBJ_SETTINGS, the file "settings"): the FM-1's (app.c) and the VIBE FM port's
 * (vibe/mvane-yard), the same 52 bytes, so a settings file moves between the two */
#ifndef MVANE_SETTINGS_H
#define MVANE_SETTINGS_H
#include <stdint.h>
#include "synth.h"

#define SET_MAGIC 0x4D56413Fu            /* "MVA?" (0.21: the arranger's taste, 732 bytes); "MVA>" (0.19 and 0.20: YARD's
                                          * TABLE, MORPH, MORPH BY, 536 bytes); "MVA=" (0.18,
                                          * 532: the RHYTHM layer's modes); "MVA<" (512) and "MVA;" (56): 0.18 builds';
                                          * "MVA:" (0.11 to 0.17, 52 bytes), MVA9 (PHONES MAX, 0.11-beta), MVA8 (YARD's
                                          * thirteen, a 0.11 build), 0.10's MVA7 and 0.9's MVA6 are read and moved on */
#define SET_MAGIC_19 0x4D56413Eu         /* "MVA>": 0.19 and 0.20's, this record's first 536 bytes */
#define SET_MAGIC_18 0x4D56413Du         /* "MVA=": 0.18's, this record's first 532 bytes */
#define SET_MAGIC_18A 0x4D56413Bu        /* "MVA;": an 0.18 build's, this record's first 56 bytes */
#define SET_MAGIC_18B 0x4D56413Cu        /* "MVA<": an 0.18 build's, this record's first 512 bytes */
#define SET_MAGIC_17 0x4D56413Au         /* "MVA:": 0.11 to 0.17's record, the first 52 bytes of this one */
#define SET_MAGIC_11B 0x4D564139u
#define SET_MAGIC_11 0x4D564138u
#define SET_MAGIC_10 0x4D564137u
#define SET_MAGIC_09 0x4D564136u
#define SET_TASTE_N 96u                  /* the arranger's features (core/arrange.h ARR_NFEAT) */
typedef struct {
    uint32_t magic;
    uint8_t mode;                        /* 0 notes, 1 chords */
    uint8_t tonic;                       /* 0 C .. 11 B */
    uint8_t scale;                       /* CHORD_SCALES */
    int8_t octave;                       /* -2 .. +2 */
    uint8_t p[SP_N_SET];                 /* YARD's: tone, release, glide, attack, decay, res, detune, sub, pluck, wave,
                                          * pw, noise, filter: 0..127 */
    uint8_t type, style, bass, usb_full;
    uint8_t voices;                      /* upper voices, 3..6 */
    uint8_t bank;                        /* black keys: 0 types from the scale, 1 fixed qualities */
    uint8_t play;                        /* 0 POLY, 1 MONO, 2 POLY+BREATH, 3 MONO+BREATH (synth_mode) */
    uint8_t slot;                        /* the take's slot (multiple takes) */
    uint16_t sound;                      /* 0 mvane yard's saw; 1.. Clipper's factory sounds (clp.h), their place in the
                                          * list here; stored as 0x8000 | its key (engine << 8 | preset: the list's
                                          * order may change), before 0.10 as its place in the order as made */
    uint8_t quant;                       /* QUANT: 0 off, 1 basic, 2 full (the PLAY page; not acting yet) */
    uint8_t mpe_out;                     /* 1: a channel a note (MPE); 0: everything on channel 1 */
    uint8_t bend;                        /* the MPE members' bend range sent: BEND_RANGES[bend] */
    uint8_t page;                        /* the knobs' page: 0 PLAY, 1 SOUND */
    uint8_t phones;                      /* PHONES MAX: MASTER's top, 2..20 in 5% (20: 100%, as MASTER was) */
    uint8_t spread;                      /* MPE glide's SPREAD, 0..127 (0: the engines' own glide, as before) */
    uint16_t pcs;                        /* the scale: 0x8000 | its pitch-class set's number (0..4095, bit 0 the tonic,
                                          * always counted in: C major 2741); 0, a record from before 0.12: the named
                                          * scale's (set.scale) */
    uint8_t loop;                        /* 1: the take plays again from its start at its end (SEQ's LOOP) */
    uint8_t arp_mode, arp_rate, arp_gate, arp_oct;   /* the ARP's (ARP held): ARP_MODES, ARP_RATES, 5..100 %, 1..4 */
    uint8_t arp_bpm;                     /* its tempo, 40..240 (below 40: a record from before it, the defaults) */
    uint8_t arp_latch;                   /* bit 0: ARP on keeps the notes let go (its LATCH, the layer's second page);
                                          * bits 1-2 (0.17.1): its SOURCE; bits 3-7 (0.18): its RHYTHM (app.c ARP_RHYTHMS) */
    uint8_t onset, onset_lvl;            /* (0.15) YARD's ONSET and ONSET LVL (its p[]'s fourteenth and fifteenth) */
    uint8_t level;                       /* (0.16) YARD's LEVEL (its p[]'s sixteenth; 0: from before it, 0 dB) */
    uint8_t loud;                        /* (0.16) LOUD, the output's compressor: 0 OFF, 1 +3 DB, 2 +6 DB (app/loud.h), in
                                          * bits 0-1; (0.17.2) POLY COMP in bits 2-3: 0 OFF, 1 HALF, 2 FULL (app/vcomp.h) */
    uint8_t arp_vel;                     /* (0.17) the ARP's velocity: VELO (the contrast kept) in the high nibble, FEEL
                                          * (accents, a little randomness) in the low; each 0 its default, 1..11 0..100% in
                                          * 10% steps (the last of the room: a record from before reads as the defaults) */
    uint8_t arp_rot, arp_ons;            /* (0.18, MVA;) RHYTHM's ROTATE (steps) and ONSETS (0: as written), the ARP's
                                          * third page (docs/RHYTHMS.md): kept with SAVE, as the rhythm itself is */
    uint8_t spare[2];                    /* (0.18) zeros, for what comes next */
    /* (0.18, MVA<) the rhythms (docs/RHYTHMS.md): which, how it is shaped, and yours */
    uint8_t rhy;                         /* RHYTHM: the firmware's (app.c ARP_RHYTHMS), then STEPS, then yours; before
                                          * MVA<, arp_latch's bits 3-7 */
    uint8_t rhy_short, rhy_long;         /* SHORT and LONG, steps (0: as written) */
    int8_t rhy_prot;                     /* progressive: ROT BY, steps a loop (0: off) */
    uint8_t rhy_pons;                    /* progressive: ONS TO, one onset a loop toward it (0: off) */
    uint8_t rhy_pad;
    uint16_t rhy_steps;                  /* STEPS: bit i step i, so its four hex digits are K1 to K4 (0xDADA) */
    struct {
        char name[10];                   /* "": shown as its text */
        char text[16];                   /* its UPI ("": the slot free), NUL-padded, not NUL-ended at 16 */
        uint8_t rot, ons, shrt, lng;     /* ROTATE, ONSETS, SHORT, LONG as kept */
        int8_t prot;
        uint8_t pons;                    /* ROT BY, ONS TO */
    } rhy_user[14];                      /* your rhythms: RHYTHM's list after STEPS */
    /* (0.18, MVA=) the RHYTHM layer makes a rhythm of its own a way at a time (its pages): STEPS (rhy_steps), then */
    uint8_t rhy_mode;                    /* the way it was made last: 0 STEPS, 1 EUCLID, 2 BARLOW, 3 MORSE, 4 AKSAK */
    uint8_t rhy_mpad[3];
    uint8_t rhy_par[4][4];               /* each way's knobs: EUCLID onsets steps rotate; BARLOW onsets steps wolrab;
                                          * MORSE word short long; AKSAK four parts (app.c RHY_PARTS) */
    /* (0.19, MVA>) YARD's TABLE, MORPH, MORPH BY (its p[]'s eighteenth to twentieth: docs/VANE_PORT.md) */
    uint8_t table, morph, mmod, tpad;
    /* (0.21, MVA?) the arranger (docs/ARRANGE.md): the section RECORDINGS' SECTION offers first, and the taste the
     * versions picked have taught it, for every section (as the suite keeps one) */
    uint8_t arr_sec;                     /* the section last chosen: 1 SOLI, 2 QUARTET, 3 CHOIR (0: SOLI) */
    uint8_t tune;                        /* (0.22) TUNING (core/intone.h, docs/INTONATION.md): 0 EQUAL; just, by chord
                                          * context, its seventh 7/4 1 in every chord with a third, 2 in dominant
                                          * chords alone, 3 in none (the record kept its size: arr_pad was 0) */
    uint16_t arr_picks;                  /* versions picked so far (each one learned from) */
    int16_t arr_taste[SET_TASTE_N];      /* each weight's difference from its default, in thousandths (0: the default),
                                          * in core/arrange.h's order of features */
} settings_t;
typedef char settings_same_size[sizeof(settings_t) == 732u ? 1 : -1];   /* (MVA?: 0.21; MVA>: 536; MVA=: 532; MVA<: 512;
                                                                          * MVA;: 56; MVA:: 52) */
#define SETTINGS_19_SIZE 536u            /* (MVA>'s record: before the arranger) */
#define SETTINGS_18_SIZE 532u            /* (MVA='s record: before TABLE) */
#define SETTINGS_18B_SIZE 512u           /* (MVA<'s record: before the layer's ways) */
#define SETTINGS_18A_SIZE 56u            /* (MVA;'s record: an 0.18 build's, before the rhythms) */
#define SETTINGS_17_SIZE 52u             /* (MVA:'s record: this one without arp_rot, arp_ons, spare) */

#endif
