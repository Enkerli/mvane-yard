// SPDX-License-Identifier: CC0-1.0
// CLAIR's C port (core/clair.c) against the suite's C++ (mtilt-suite packages/clair/cpp/Clair.hpp): the same notes
// through both, at 44.1 kHz, each of the kit's six sounds. Not bit for bit (float against double, the controls at
// 16 samples, a voice mono): the level in 20 ms windows, and the spectrum of each note's first half second.
//   make clair-cmp SUITE=../mtilt-suite
#include "Clair.hpp"
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <vector>
extern "C" {
#include "clair.h"
}

static const double SR = 44100.0;

// the C++: one note, plain MIDI, its output stage's volume 1 (its soft clip stays: these levels are far under it)
static std::vector<float> ref(int sound, int note, int vel, double held, double total)
{
    clair::Synth s;
    s.setSampleRate(SR);
    s.zones(0, 0, 2);
    s.setPatch(clair::bank(sound));
    s.setVolume(1.0);
    const int n = (int) (total * SR), off = (int) (held * SR);
    std::vector<float> l(n), r(n);
    const uint8_t on[3] = { 0x90, (uint8_t) note, (uint8_t) vel }, of[3] = { 0x80, (uint8_t) note, 64 };
    s.midi(on, 3);
    s.render(l.data(), r.data(), off);
    s.midi(of, 3);
    s.render(l.data() + off, r.data() + off, n - off);
    std::vector<float> m(n);
    for (int i = 0; i < n; ++i)   // (undo the soft clip: x / sqrt(1 - y^2))
    {
        const double a = l[i] / std::sqrt(1 - (double) l[i] * l[i]), b = r[i] / std::sqrt(1 - (double) r[i] * r[i]);
        m[i] = (float) (0.5 * (a + b));
    }
    return m;
}

// the port, as synth.c drives it (no YARD envelope or filter: Clair's own)
static std::vector<float> port(int sound, int note, int vel, double held, double total)
{
    const cl_patch* p = &CL_BANK[sound];
    cl_voice v;
    cl_coef c;
    cl_seg g;
    cl_room room;
    static float mem[2 * 5300];
    cl_room_set(&room, mem, 2 * 5292, (float) SR);   // (the C++'s 0.12 s; the FM-1's is WINDCORE's memory, 0.119 s)
    cl_voice_on(&v);
    const int n = (int) (total * SR), off = (int) (held * SR);
    std::vector<float> dry(n, 0.0f), l(n), r(n), m(n);
    const float f = (float) (clair::equal(note) / SR);
    float inc[16];
    for (int i = 0; i < 16; ++i) inc[i] = f;
    cl_coef_set(&c, p, (float) note, (float) SR);
    for (int i0 = 0; i0 < n; i0 += 16)
    {
        const int k = std::min(16, n - i0);
        cl_seg_set(&g, p, f, 0, 0, 0, 0, vel / 127.0f, (float) SR);
        if (v.gate > 0) cl_voice_run(&v, p, &c, &g, inc, i0 < off, dry.data() + i0, (uint32_t) k);
    }
    cl_room_run(&room, p, dry.data(), l.data(), r.data(), (uint32_t) n);
    const float trim = (float) clair::bank(sound).trim;   // (the kit's trim: the firmware's is LEVEL)
    for (int i = 0; i < n; ++i) m[i] = 0.5f * (l[i] + r[i]) * trim;
    return m;
}

static double db(double x) { return 10 * std::log10(x + 1e-20); }

int main()
{
    const int notes[] = { 36, 48, 60, 72, 84 };
    double worst_lvl = 0, worst_spec = 0, sum_lvl = 0;
    int count = 0;
    std::printf("clair_cmp: the C port against Clair.hpp (44.1 kHz; a note held 1 s, then 1 s more)\n");
    for (int s = 0; s < clair::kSoundCount; ++s)
    {
        double sl = 0, ws = 0, wl = 0;
        for (int note : notes)
        {
            const std::vector<float> a = ref(s, note, 100, 1.0, 2.0), b = port(s, note, 100, 1.0, 2.0);
            const int win = (int) (0.02 * SR);
            double peak = 0;
            std::vector<double> ea, eb;
            for (size_t i = 0; i + win <= a.size(); i += win)
            {
                double x = 0, y = 0;
                for (int j = 0; j < win; ++j) x += (double) a[i + j] * a[i + j], y += (double) b[i + j] * b[i + j];
                ea.push_back(x), eb.push_back(y), peak = std::max(peak, x);
            }
            for (size_t w = 0; w < ea.size(); ++w)   // (windows within 50 dB of the note's loudest)
                if (ea[w] > peak * 1e-5)
                {
                    const double d = std::fabs(db(eb[w]) - db(ea[w]));
                    if (getenv("CLAIR_CMP_WHERE") && d > 1.5) std::printf("    note %d at %.2f s: %.2f dB (%.1f dB under its peak)\n", note, w * 0.02, d, db(peak) - db(ea[w]));
                    wl = std::max(wl, d), sl += d, ++count, sum_lvl += d;
                }
            // the spectrum of the first 0.5 s (a DFT at each harmonic and between: 1/4 of the fundamental's steps)
            const int N = (int) (0.5 * SR);
            const double f0 = clair::equal(note);
            double se = 0, sa = 0;
            for (double fr = f0 * 0.25; fr < std::min(16000.0, SR * 0.45); fr += f0 * 0.25)
            {
                std::complex<double> x = 0, y = 0;
                for (int i = 0; i < N; i += 1)
                {
                    const std::complex<double> e = std::polar(1.0, -2 * M_PI * fr * i / SR);
                    x += (double) a[i] * e, y += (double) b[i] * e;
                }
                const double pa = std::norm(x), pb = std::norm(y);
                if (pa > 1e-9 * N * N) se += pa * std::pow(db(pb) - db(pa), 2), sa += pa;
            }
            ws = std::max(ws, std::sqrt(se / (sa + 1e-30)));
        }
        std::printf("  %-15s level within %.2f dB at worst (20 ms windows), spectrum %.2f dB (rms, weighted)\n",
                    clair::soundName(s), wl, ws);
        worst_lvl = std::max(worst_lvl, wl), worst_spec = std::max(worst_spec, ws);
    }
    std::printf("all: level %.2f dB on average, %.2f at worst; spectrum %.2f dB at worst\n", sum_lvl / count, worst_lvl,
                worst_spec);
    return 0;
}
