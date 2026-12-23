/* SPDX-License-Identifier: CC0-1.0 */
/* Written by mtilt-suite packages/menagerie/cpp/build-c-tables.mjs from packages/menagerie/src/engines; do not edit
 * by hand. The engines this port plays: their settings in the page's order, ranges, curves and presets (with each
 * preset's loudness trim, dB). */
#ifndef MG_TABLES_H
#define MG_TABLES_H

enum { MG_LIN, MG_EXP, MG_INT };
typedef struct { const char *id, *label; float min, max, def; unsigned char curve, glides; const char *group; } mg_param_t;
typedef struct { const char *name; const float *values; float level; } mg_preset_t;
typedef struct { const char *id, *name, *family; const mg_param_t *params; unsigned count; const mg_preset_t *presets;
                 unsigned npresets; } mg_engine_t;

/* Subtractive */
enum { MG_SUBTRACTIVE_SHAPE, MG_SUBTRACTIVE_WIDTH, MG_SUBTRACTIVE_DETUNE, MG_SUBTRACTIVE_OSC2, MG_SUBTRACTIVE_SUB, MG_SUBTRACTIVE_NOISE, MG_SUBTRACTIVE_CUTOFF, MG_SUBTRACTIVE_RESONANCE, MG_SUBTRACTIVE_ENVAMOUNT, MG_SUBTRACTIVE_FDECAY, MG_SUBTRACTIVE_KEYTRACK, MG_SUBTRACTIVE_DRIVE, MG_SUBTRACTIVE_ATTACK, MG_SUBTRACTIVE_DECAY, MG_SUBTRACTIVE_SUSTAIN, MG_SUBTRACTIVE_RELEASE, MG_SUBTRACTIVE_VELOCITY, MG_SUBTRACTIVE_N };
static const mg_param_t MG_SUBTRACTIVE_PARAMS[] = {
    {"shape", "Wave", 0.0f, 1.0f, 0.2f, MG_LIN, 1, "sound"},
    {"width", "Pulse width", 0.05f, 0.5f, 0.5f, MG_LIN, 1, "sound"},
    {"detune", "Second oscillator", -24.0f, 24.0f, 0.1f, MG_LIN, 1, "colour"},
    {"osc2", "Second level", 0.0f, 1.0f, 0.4f, MG_LIN, 1, "sound"},
    {"sub", "Sub octave", 0.0f, 1.0f, 0.2f, MG_LIN, 1, "sound"},
    {"noise", "Noise", 0.0f, 1.0f, 0.02f, MG_LIN, 1, "sound"},
    {"cutoff", "Cutoff", 40.0f, 16000.0f, 1800.0f, MG_EXP, 1, "filter"},
    {"resonance", "Resonance", 0.0f, 0.95f, 0.25f, MG_LIN, 1, "filter"},
    {"envAmount", "Filter sweep", -4.0f, 6.0f, 2.0f, MG_LIN, 1, "filter"},
    {"fdecay", "Sweep time", 0.01f, 4.0f, 0.35f, MG_EXP, 1, "filter"},
    {"keytrack", "Key follow", 0.0f, 1.0f, 0.5f, MG_LIN, 1, "filter"},
    {"drive", "Drive", 0.0f, 1.0f, 0.1f, MG_LIN, 1, "sound"},
    {"attack", "Attack", 0.001f, 2.0f, 0.005f, MG_EXP, 1, "shape"},
    {"decay", "Decay", 0.02f, 8.0f, 0.6f, MG_EXP, 1, "shape"},
    {"sustain", "Sustain", 0.0f, 1.0f, 0.7f, MG_LIN, 1, "shape"},
    {"release", "Release", 0.01f, 4.0f, 0.25f, MG_EXP, 1, "shape"},
    {"velocity", "Velocity", 0.0f, 1.0f, 0.6f, MG_LIN, 1, "shape"},
};
static const float MG_SUBTRACTIVE_P0[] = {0.0f, 0.5f, -12.0f, 0.5f, 0.6f, 0.02f, 260.0f, 0.3f, 2.5f, 0.18f, 0.5f, 0.1f, 0.002f, 0.4f, 0.6f, 0.08f, 0.6f};
static const float MG_SUBTRACTIVE_P1[] = {0.0f, 0.5f, 0.08f, 0.7f, 0.2f, 0.02f, 500.0f, 0.1f, 2.2f, 0.5f, 0.5f, 0.1f, 0.06f, 0.6f, 0.85f, 0.25f, 0.6f};
static const float MG_SUBTRACTIVE_P2[] = {1.0f, 0.32f, 12.0f, 0.25f, 0.2f, 0.02f, 2400.0f, 0.45f, 0.8f, 0.3f, 0.5f, 0.1f, 0.01f, 0.6f, 0.9f, 0.2f, 0.6f};
static const mg_preset_t MG_SUBTRACTIVE_PRESETS[] = {
    {"Round bass", MG_SUBTRACTIVE_P0, -4.51f},
    {"Soft brass", MG_SUBTRACTIVE_P1, -6.81f},
    {"Hollow lead", MG_SUBTRACTIVE_P2, -13.34f},
};

/* FM */
enum { MG_FM_ALGORITHM, MG_FM_R1, MG_FM_R2, MG_FM_R3, MG_FM_R4, MG_FM_L2, MG_FM_L3, MG_FM_L4, MG_FM_D2, MG_FM_D3, MG_FM_D4, MG_FM_MODSUSTAIN, MG_FM_FEEDBACK, MG_FM_VELINDEX, MG_FM_ATTACK, MG_FM_DECAY, MG_FM_SUSTAIN, MG_FM_RELEASE, MG_FM_VELOCITY, MG_FM_N };
static const mg_param_t MG_FM_PARAMS[] = {
    {"algorithm", "Algorithm", 0.0f, 7.0f, 0.0f, MG_INT, 0, "sound"},
    {"r1", "Op 1 ratio", 0.5f, 4.0f, 1.0f, MG_EXP, 1, "ratios"},
    {"r2", "Op 2 ratio", 0.5f, 16.0f, 1.0f, MG_EXP, 1, "ratios"},
    {"r3", "Op 3 ratio", 0.5f, 16.0f, 2.0f, MG_EXP, 1, "ratios"},
    {"r4", "Op 4 ratio", 0.5f, 16.0f, 3.0f, MG_EXP, 1, "ratios"},
    {"l2", "Op 2 depth", 0.0f, 1.0f, 0.45f, MG_LIN, 1, "depths"},
    {"l3", "Op 3 depth", 0.0f, 1.0f, 0.2f, MG_LIN, 1, "depths"},
    {"l4", "Op 4 depth", 0.0f, 1.0f, 0.1f, MG_LIN, 1, "depths"},
    {"d2", "Op 2 fall", 0.02f, 8.0f, 1.0f, MG_EXP, 1, "falls"},
    {"d3", "Op 3 fall", 0.02f, 8.0f, 0.5f, MG_EXP, 1, "falls"},
    {"d4", "Op 4 fall", 0.02f, 8.0f, 0.3f, MG_EXP, 1, "falls"},
    {"modSustain", "Brightness that stays", 0.0f, 1.0f, 0.3f, MG_LIN, 1, "falls"},
    {"feedback", "Op 4 feedback", 0.0f, 1.0f, 0.0f, MG_LIN, 1, "sound"},
    {"velIndex", "Velocity to brightness", 0.0f, 1.0f, 0.6f, MG_LIN, 1, "sound"},
    {"attack", "Attack", 0.001f, 2.0f, 0.005f, MG_EXP, 1, "shape"},
    {"decay", "Decay", 0.02f, 8.0f, 0.6f, MG_EXP, 1, "shape"},
    {"sustain", "Sustain", 0.0f, 1.0f, 0.7f, MG_LIN, 1, "shape"},
    {"release", "Release", 0.01f, 4.0f, 0.25f, MG_EXP, 1, "shape"},
    {"velocity", "Velocity", 0.0f, 1.0f, 0.6f, MG_LIN, 1, "shape"},
};
static const float MG_FM_P0[] = {4.0f, 1.0f, 1.0f, 7.0f, 14.0f, 0.35f, 0.2f, 0.3f, 1.5f, 0.5f, 0.25f, 0.05f, 0.0f, 0.6f, 0.001f, 3.0f, 0.0f, 0.3f, 0.6f};
static const float MG_FM_P1[] = {0.0f, 1.0f, 3.5f, 1.41f, 1.0f, 0.55f, 0.3f, 0.0f, 4.0f, 2.0f, 0.3f, 0.0f, 0.0f, 0.6f, 0.001f, 6.0f, 0.0f, 1.5f, 0.6f};
static const float MG_FM_P2[] = {0.0f, 0.5f, 1.0f, 1.0f, 3.0f, 0.5f, 0.25f, 0.1f, 0.25f, 0.15f, 0.3f, 0.2f, 0.3f, 0.6f, 0.001f, 0.6f, 0.5f, 0.08f, 0.6f};
static const float MG_FM_P3[] = {2.0f, 1.0f, 2.0f, 1.0f, 3.0f, 0.3f, 0.25f, 0.2f, 2.0f, 3.0f, 2.0f, 0.7f, 0.0f, 0.6f, 0.3f, 1.0f, 0.9f, 0.8f, 0.6f};
static const mg_preset_t MG_FM_PRESETS[] = {
    {"Struck tine", MG_FM_P0, -1.97f},
    {"Bell", MG_FM_P1, -9.37f},
    {"FM bass", MG_FM_P2, -6.25f},
    {"Reedy pad", MG_FM_P3, -9.94f},
};

/* Phase distortion */
enum { MG_PHASEDIST_WAVE, MG_PHASEDIST_DCW, MG_PHASEDIST_DCWENV, MG_PHASEDIST_DCWTIME, MG_PHASEDIST_LINE2, MG_PHASEDIST_DETUNE, MG_PHASEDIST_LINE2WAVE, MG_PHASEDIST_ATTACK, MG_PHASEDIST_DECAY, MG_PHASEDIST_SUSTAIN, MG_PHASEDIST_RELEASE, MG_PHASEDIST_VELOCITY, MG_PHASEDIST_N };
static const mg_param_t MG_PHASEDIST_PARAMS[] = {
    {"wave", "Wave", 0.0f, 4.0f, 0.0f, MG_INT, 0, "sound"},
    {"dcw", "Bend", 0.0f, 1.0f, 0.4f, MG_LIN, 1, "sound"},
    {"dcwEnv", "Bend on strike", 0.0f, 1.0f, 0.5f, MG_LIN, 1, "motion"},
    {"dcwTime", "Bend settle", 0.01f, 6.0f, 0.5f, MG_EXP, 1, "motion"},
    {"line2", "Second line", 0.0f, 1.0f, 0.0f, MG_LIN, 1, "sound"},
    {"detune", "Second line detune", 0.0f, 30.0f, 8.0f, MG_LIN, 1, "sound"},
    {"line2Wave", "Second line wave", 0.0f, 4.0f, 1.0f, MG_INT, 0, "sound"},
    {"attack", "Attack", 0.001f, 2.0f, 0.005f, MG_EXP, 1, "shape"},
    {"decay", "Decay", 0.02f, 8.0f, 0.6f, MG_EXP, 1, "shape"},
    {"sustain", "Sustain", 0.0f, 1.0f, 0.7f, MG_LIN, 1, "shape"},
    {"release", "Release", 0.01f, 4.0f, 0.25f, MG_EXP, 1, "shape"},
    {"velocity", "Velocity", 0.0f, 1.0f, 0.6f, MG_LIN, 1, "shape"},
};
static const float MG_PHASEDIST_P0[] = {0.0f, 0.2f, 0.7f, 0.4f, 0.6f, 9.0f, 1.0f, 0.04f, 0.6f, 0.8f, 0.25f, 0.6f};
static const float MG_PHASEDIST_P1[] = {3.0f, 0.1f, 0.9f, 0.25f, 0.0f, 8.0f, 1.0f, 0.001f, 0.8f, 0.1f, 0.15f, 0.6f};
static const mg_preset_t MG_PHASEDIST_PRESETS[] = {
    {"CZ-ish brass", MG_PHASEDIST_P0, -6.06f},
    {"Resonant pluck", MG_PHASEDIST_P1, 0.61f},
};

/* Wavefolding */
enum { MG_WAVEFOLD_FOLD, MG_WAVEFOLD_SYMMETRY, MG_WAVEFOLD_FOLDENV, MG_WAVEFOLD_FOLDTIME, MG_WAVEFOLD_MODRATIO, MG_WAVEFOLD_MODINDEX, MG_WAVEFOLD_TRIANGLE, MG_WAVEFOLD_GATE, MG_WAVEFOLD_GATERES, MG_WAVEFOLD_ATTACK, MG_WAVEFOLD_DECAY, MG_WAVEFOLD_SUSTAIN, MG_WAVEFOLD_RELEASE, MG_WAVEFOLD_VELOCITY, MG_WAVEFOLD_N };
static const mg_param_t MG_WAVEFOLD_PARAMS[] = {
    {"fold", "Fold", 0.0f, 1.0f, 0.35f, MG_LIN, 1, "sound"},
    {"symmetry", "Symmetry", -1.0f, 1.0f, 0.0f, MG_LIN, 1, "sound"},
    {"foldEnv", "Fold on strike", 0.0f, 1.0f, 0.4f, MG_LIN, 1, "motion"},
    {"foldTime", "Fold settle", 0.01f, 4.0f, 0.3f, MG_EXP, 1, "motion"},
    {"modRatio", "Modulator ratio", 0.25f, 8.0f, 2.0f, MG_EXP, 1, "source"},
    {"modIndex", "Modulator depth", 0.0f, 1.0f, 0.1f, MG_LIN, 1, "source"},
    {"triangle", "Triangle core", 0.0f, 1.0f, 0.0f, MG_LIN, 1, "source"},
    {"gate", "Low-pass gate", 0.0f, 1.0f, 0.7f, MG_LIN, 1, "gate"},
    {"gateRes", "Gate resonance", 0.0f, 0.9f, 0.2f, MG_LIN, 1, "gate"},
    {"attack", "Attack", 0.001f, 2.0f, 0.005f, MG_EXP, 1, "shape"},
    {"decay", "Decay", 0.02f, 8.0f, 0.6f, MG_EXP, 1, "shape"},
    {"sustain", "Sustain", 0.0f, 1.0f, 0.7f, MG_LIN, 1, "shape"},
    {"release", "Release", 0.01f, 4.0f, 0.25f, MG_EXP, 1, "shape"},
    {"velocity", "Velocity", 0.0f, 1.0f, 0.6f, MG_LIN, 1, "shape"},
};
static const float MG_WAVEFOLD_P0[] = {0.15f, 0.0f, 0.8f, 0.08f, 2.0f, 0.1f, 0.0f, 1.0f, 0.4f, 0.001f, 0.35f, 0.0f, 0.2f, 0.6f};
static const float MG_WAVEFOLD_P1[] = {0.45f, 0.3f, 0.3f, 0.3f, 1.0f, 0.15f, 0.0f, 0.4f, 0.2f, 0.01f, 0.6f, 0.85f, 0.25f, 0.6f};
static const mg_preset_t MG_WAVEFOLD_PRESETS[] = {
    {"Bongo ping", MG_WAVEFOLD_P0, 1.79f},
    {"Rubber lead", MG_WAVEFOLD_P1, -8.63f},
};

/* Formant */
enum { MG_FORMANT_VOWEL, MG_FORMANT_VOWELENV, MG_FORMANT_VOWELTIME, MG_FORMANT_SHIFT, MG_FORMANT_WIDTH, MG_FORMANT_BUZZ, MG_FORMANT_BREATHY, MG_FORMANT_VIBRATO, MG_FORMANT_VIBRATE, MG_FORMANT_ATTACK, MG_FORMANT_DECAY, MG_FORMANT_SUSTAIN, MG_FORMANT_RELEASE, MG_FORMANT_VELOCITY, MG_FORMANT_N };
static const mg_param_t MG_FORMANT_PARAMS[] = {
    {"vowel", "Vowel", 0.0f, 4.0f, 0.0f, MG_LIN, 1, "sound"},
    {"vowelEnv", "Vowel move on strike", -2.0f, 2.0f, 0.0f, MG_LIN, 1, "motion"},
    {"vowelTime", "Vowel move time", 0.02f, 3.0f, 0.3f, MG_EXP, 1, "motion"},
    {"shift", "Mouth size", 0.6f, 1.8f, 1.0f, MG_EXP, 1, "sound"},
    {"width", "Resonance", 0.3f, 0.97f, 0.8f, MG_LIN, 1, "sound"},
    {"buzz", "Buzz", 0.0f, 1.0f, 0.6f, MG_LIN, 1, "sound"},
    {"breathy", "Breath", 0.0f, 1.0f, 0.1f, MG_LIN, 1, "sound"},
    {"vibrato", "Vibrato", 0.0f, 1.0f, 0.25f, MG_LIN, 1, "expression"},
    {"vibRate", "Vibrato rate", 3.0f, 8.0f, 5.5f, MG_LIN, 1, "expression"},
    {"attack", "Attack", 0.001f, 2.0f, 0.005f, MG_EXP, 1, "shape"},
    {"decay", "Decay", 0.02f, 8.0f, 0.6f, MG_EXP, 1, "shape"},
    {"sustain", "Sustain", 0.0f, 1.0f, 0.7f, MG_LIN, 1, "shape"},
    {"release", "Release", 0.01f, 4.0f, 0.25f, MG_EXP, 1, "shape"},
    {"velocity", "Velocity", 0.0f, 1.0f, 0.6f, MG_LIN, 1, "shape"},
};
static const float MG_FORMANT_P0[] = {4.0f, 0.0f, 0.3f, 1.1f, 0.85f, 0.3f, 0.2f, 0.35f, 5.5f, 0.25f, 0.6f, 0.9f, 0.6f, 0.6f};
static const float MG_FORMANT_P1[] = {1.0f, -1.0f, 0.15f, 0.8f, 0.8f, 0.9f, 0.1f, 0.25f, 5.5f, 0.005f, 0.5f, 0.6f, 0.1f, 0.6f};
static const mg_preset_t MG_FORMANT_PRESETS[] = {
    {"Choir oo", MG_FORMANT_P0, -1.92f},
    {"Talking bass", MG_FORMANT_P1, -8.33f},
};

/* Karplus-Strong */
enum { MG_KARPLUS_BRIGHT, MG_KARPLUS_T60, MG_KARPLUS_PICK, MG_KARPLUS_HARDNESS, MG_KARPLUS_STRETCH, MG_KARPLUS_BODY, MG_KARPLUS_BODYHZ, MG_KARPLUS_RELEASE, MG_KARPLUS_VELOCITY, MG_KARPLUS_N };
static const mg_param_t MG_KARPLUS_PARAMS[] = {
    {"bright", "Brightness", 0.0f, 1.0f, 0.6f, MG_LIN, 1, "sound"},
    {"t60", "Ring", 0.1f, 20.0f, 3.0f, MG_EXP, 1, "sound"},
    {"pick", "Pick position", 0.02f, 0.5f, 0.15f, MG_LIN, 1, "sound"},
    {"hardness", "Pluck", 0.0f, 1.0f, 0.7f, MG_LIN, 1, "sound"},
    {"stretch", "Stiffness", 0.0f, 1.0f, 0.1f, MG_LIN, 1, "sound"},
    {"body", "Body", 0.0f, 1.0f, 0.3f, MG_LIN, 1, "sound"},
    {"bodyHz", "Body size", 80.0f, 800.0f, 200.0f, MG_EXP, 1, "sound"},
    {"release", "Damping on release", 0.01f, 2.0f, 0.15f, MG_EXP, 1, "shape"},
    {"velocity", "Velocity", 0.0f, 1.0f, 0.7f, MG_LIN, 1, "shape"},
};
static const float MG_KARPLUS_P0[] = {0.35f, 2.5f, 0.2f, 0.4f, 0.1f, 0.5f, 110.0f, 0.15f, 0.7f};
static const float MG_KARPLUS_P1[] = {0.75f, 5.0f, 0.1f, 0.85f, 0.1f, 0.25f, 180.0f, 0.15f, 0.7f};
static const float MG_KARPLUS_P2[] = {0.6f, 3.0f, 0.06f, 0.9f, 0.3f, 0.15f, 200.0f, 0.15f, 0.7f};
static const float MG_KARPLUS_P3[] = {0.2f, 0.6f, 0.25f, 0.3f, 0.1f, 0.6f, 90.0f, 0.05f, 0.7f};
static const mg_preset_t MG_KARPLUS_PRESETS[] = {
    {"Nylon", MG_KARPLUS_P0, 4.4f},
    {"Steel", MG_KARPLUS_P1, 1.05f},
    {"Koto-ish", MG_KARPLUS_P2, 5.17f},
    {"Muted bass", MG_KARPLUS_P3, 8.86f},
};

/* Modal */
enum { MG_MODAL_MATERIAL, MG_MODAL_SPREAD, MG_MODAL_BRIGHT, MG_MODAL_T60, MG_MODAL_DAMPING, MG_MODAL_POSITION, MG_MODAL_HARDNESS, MG_MODAL_NOISE, MG_MODAL_BOW, MG_MODAL_RELEASE, MG_MODAL_VELOCITY, MG_MODAL_N };
static const mg_param_t MG_MODAL_PARAMS[] = {
    {"material", "Material", 0.0f, 7.0f, 1.0f, MG_INT, 0, "sound"},
    {"spread", "Mode spread", 0.6f, 1.4f, 1.0f, MG_LIN, 1, "sound"},
    {"bright", "Brightness", -12.0f, 6.0f, -3.0f, MG_LIN, 1, "sound"},
    {"t60", "Ring", 0.05f, 15.0f, 2.0f, MG_EXP, 1, "sound"},
    {"damping", "Upper modes fade", 0.0f, 1.0f, 0.5f, MG_LIN, 1, "sound"},
    {"position", "Strike position", 0.02f, 0.5f, 0.2f, MG_LIN, 1, "sound"},
    {"hardness", "Mallet", 0.0f, 1.0f, 0.6f, MG_LIN, 1, "sound"},
    {"noise", "Strike noise", 0.0f, 1.0f, 0.1f, MG_LIN, 1, "sound"},
    {"bow", "Held rubbing", 0.0f, 1.0f, 0.0f, MG_LIN, 1, "sound"},
    {"release", "Damping on release", 0.01f, 3.0f, 0.3f, MG_EXP, 1, "shape"},
    {"velocity", "Velocity", 0.0f, 1.0f, 0.7f, MG_LIN, 1, "shape"},
};
static const float MG_MODAL_P0[] = {2.0f, 1.0f, -6.0f, 1.2f, 0.7f, 0.22f, 0.45f, 0.1f, 0.0f, 0.3f, 0.7f};
static const float MG_MODAL_P1[] = {3.0f, 1.0f, -2.0f, 9.0f, 0.4f, 0.1f, 0.9f, 0.05f, 0.0f, 0.3f, 0.7f};
static const float MG_MODAL_P2[] = {5.0f, 1.0f, -8.0f, 0.6f, 0.6f, 0.3f, 0.5f, 0.4f, 0.0f, 0.3f, 0.7f};
static const float MG_MODAL_P3[] = {6.0f, 1.0f, -2.0f, 6.0f, 0.2f, 0.2f, 0.1f, 0.1f, 0.6f, 0.3f, 0.7f};
static const mg_preset_t MG_MODAL_PRESETS[] = {
    {"Marimba", MG_MODAL_P0, -1.39f},
    {"Church bell", MG_MODAL_P1, 3.58f},
    {"Tom", MG_MODAL_P2, -7.85f},
    {"Bowed glass", MG_MODAL_P3, 6.99f},
};

enum { MG_E_SUBTRACTIVE, MG_E_FM, MG_E_PHASEDIST, MG_E_WAVEFOLD, MG_E_FORMANT, MG_E_KARPLUS, MG_E_MODAL, MG_ENGINES };
static const mg_engine_t MG_ENGINE[MG_ENGINES] = {
    {"subtractive", "Subtractive", "subtractive", MG_SUBTRACTIVE_PARAMS, MG_SUBTRACTIVE_N, MG_SUBTRACTIVE_PRESETS, 3u},
    {"fm", "FM", "frequency modulation", MG_FM_PARAMS, MG_FM_N, MG_FM_PRESETS, 4u},
    {"phasedist", "Phase distortion", "phase distortion", MG_PHASEDIST_PARAMS, MG_PHASEDIST_N, MG_PHASEDIST_PRESETS, 2u},
    {"wavefold", "Wavefolding", "waveshaping", MG_WAVEFOLD_PARAMS, MG_WAVEFOLD_N, MG_WAVEFOLD_PRESETS, 2u},
    {"formant", "Formant", "source and filter", MG_FORMANT_PARAMS, MG_FORMANT_N, MG_FORMANT_PRESETS, 2u},
    {"karplus", "Karplus-Strong", "physical model", MG_KARPLUS_PARAMS, MG_KARPLUS_N, MG_KARPLUS_PRESETS, 4u},
    {"modal", "Modal", "physical model", MG_MODAL_PARAMS, MG_MODAL_N, MG_MODAL_PRESETS, 4u},
};

#endif
