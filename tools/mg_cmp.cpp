// SPDX-License-Identifier: CC0-1.0
// Menagerie's C port (core/mg.c) against the suite's C++ (mtilt-suite packages/menagerie/cpp/Menagerie.hpp): the
// same notes through both, at 44.1 kHz, each engine's every preset. Not bit for bit (float and fastmath.h against
// double): the level in 20 ms windows, and the spectrum of each note's first half second, as clair_cmp does.
// Fails when a preset is further off than the limits below.
//   make mg-cmp SUITE=../mtilt-suite
#include "Menagerie.hpp"
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
extern "C" {
#include "mg.h"
}

static const double SR = 44100.0;
static const double kLevelLimit = 1.5, kSpectrumLimit = 3.0;   // dB: the worst window, the weighted spectrum

static std::vector<float> ref(const char* engine, const float* values, int note, double vel, double held, double total)
{
    const int e = menagerie::engineIndex(engine);
    menagerie::Host h;
    h.setEngine(e, SR, 1);
    h.setParams(values);
    const int n = int(total * SR), off = int(held * SR);
    std::vector<float> out(size_t(n), 0.0f);
    h.noteOn(note, vel);
    h.render(out.data(), 0, off);
    h.noteOff(note);
    h.render(out.data(), off, n);
    return out;
}

static std::vector<float> port(int engine, const float* values, int note, double vel, double held, double total)
{
    static float mem[8192];
    mg_voice v;
    mg_voice_init(&v, engine, float(SR), mem);
    mg_voice_params(&v, values);
    const int n = int(total * SR), off = int(held * SR);
    std::vector<float> out(size_t(n), 0.0f);
    mg_voice_on(&v, float(note), float(vel), 0);
    for (int i = 0; i < n;)   // (blocks of 64, as the page's host, cut where the key lifts)
    {
        if (i == off) mg_voice_off(&v);
        const int k = std::min(64, (i < off ? off : n) - i);
        mg_voice_render(&v, out.data() + i, uint32_t(k));
        i += k;
    }
    return out;
}

static double db(double x) { return 10 * std::log10(x + 1e-20); }

int main()
{
    const int notes[] = { 36, 48, 60, 72, 84 };
    double worst_lvl = 0, worst_spec = 0;
    int fails = 0;
    if (MG_ENGINES > 0 && mg_voice_floats(MG_E_KARPLUS, float(SR)) > 8192u) { std::printf("mg_cmp: Karplus needs more memory\n"); return 1; }
    std::printf("mg_cmp: the C port against Menagerie.hpp (44.1 kHz; a note held 0.75 s, then 0.75 s more)\n");
    for (int e = 0; e < MG_ENGINES; ++e)
        for (unsigned s = 0; s < MG_ENGINE[e].npresets; ++s)
        {
            const mg_preset_t& pr = MG_ENGINE[e].presets[s];
            double wl = 0, ws = 0;
            for (int note : notes)
            {
                const std::vector<float> a = ref(MG_ENGINE[e].id, pr.values, note, 0.8, 0.75, 1.5), b = port(e, pr.values, note, 0.8, 0.75, 1.5);
                const int win = int(0.02 * SR);
                double peak = 0;
                std::vector<double> ea, eb;
                for (size_t i = 0; i + size_t(win) <= a.size(); i += size_t(win))
                {
                    double x = 0, y = 0;
                    for (int j = 0; j < win; ++j) x += double(a[i + j]) * a[i + j], y += double(b[i + j]) * b[i + j];
                    ea.push_back(x), eb.push_back(y), peak = std::max(peak, x);
                }
                for (size_t w = 0; w < ea.size(); ++w)   // (windows within 40 dB of the note's loudest)
                    if (ea[w] > peak * 1e-4)
                    {
                        const double d = std::fabs(db(eb[w]) - db(ea[w]));
                        if (getenv("MG_CMP_WHERE") && d > kLevelLimit) std::printf("    note %d at %.2f s: %.2f dB\n", note, w * 0.02, d);
                        wl = std::max(wl, d);
                    }
                const int N = int(0.5 * SR);
                const double f0 = 440 * std::pow(2.0, (note - 69) / 12.0);
                double se = 0, sa = 0;
                for (double fr = f0 * 0.25; fr < std::min(16000.0, SR * 0.45); fr += f0 * 0.25)
                {
                    std::complex<double> x = 0, y = 0;
                    for (int i = 0; i < N; i += 1)
                    {
                        const std::complex<double> c = std::polar(1.0, -2 * M_PI * fr * i / SR);
                        x += double(a[size_t(i)]) * c, y += double(b[size_t(i)]) * c;
                    }
                    const double pa = std::norm(x), pb = std::norm(y);
                    if (pa > 1e-9 * N * N) se += pa * std::pow(db(pb) - db(pa), 2), sa += pa;
                }
                ws = std::max(ws, std::sqrt(se / (sa + 1e-30)));
            }
            const bool ok = wl <= kLevelLimit && ws <= kSpectrumLimit;
            fails += ! ok;
            std::printf("  %s %-14s %-22s level within %.2f dB, spectrum %.2f dB\n", ok ? "  " : "!!", MG_ENGINE[e].name, pr.name, wl, ws);
            worst_lvl = std::max(worst_lvl, wl), worst_spec = std::max(worst_spec, ws);
        }
    std::printf("all: level %.2f dB at worst, spectrum %.2f dB at worst; %d preset(s) beyond %.1f / %.1f dB\n", worst_lvl, worst_spec,
                fails, kLevelLimit, kSpectrumLimit);
    return fails ? 1 : 0;
}
