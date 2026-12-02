// SPDX-License-Identifier: GPL-3.0-only
// WindCore's C port (core/windcore.c) against Vane's C++ (WindCore/WindCharacter.h), the same performance: each
// note from F#1 up held at three breaths, then slurs. Per note: the pitch (cents off the note, by autocorrelation),
// the level (dB) and the brightness (the first difference's level over the signal's, dB), for the C++ (always two
// times the rate inside), the port at two times, and the port at one (the FM-1's). Not bit for bit: float against
// double, fastmath against libm.
//   make windcore-cmp VANE=../vane      (writes build/desktop/windcore_{cpp,c2,c1}.wav too)
// --cal: every note from 30 to 99 held at four breaths by the C++ and the port at one times the rate; their difference
// per note (cents, dB), smoothed over three notes, added to what core/windcore_os1.h has: a new windcore_os1.h on
// stdout (make windcore-cal, twice: the second pass checks the first)
#include "WindCharacter.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
extern "C" {
#include "windcore.h"
#include "windcore_os1.h"
}

static const double SR = 44100.0;
struct Seg { int note; float breath; double dur; bool slur; };

static std::vector<Seg> phrase()
{
    std::vector<Seg> s;
    for (int n = 42; n <= 96; n += 3)
        for (float b : {0.25f, 0.55f, 0.9f}) s.push_back({n, b, 0.7, false});
    for (int n : {60, 62, 64, 65, 67, 69, 71, 72, 74, 76, 72, 67, 64, 60, 55, 52, 48})   // a slurred line
        s.push_back({n, 0.6f, 0.35, true});
    return s;
}

template <class F> static std::vector<float> render(const std::vector<Seg>& ph, F&& tick)
{
    std::vector<float> out;
    int last = -1;
    for (const auto& g : ph) {
        if (!g.slur || last < 0) {        // a gap: breath and gate off for 0.15 s
            for (int i = 0; i < (int) (0.15 * SR); ++i) out.push_back(tick(last < 0 ? g.note : last, 0.0f, false));
        }
        for (int i = 0; i < (int) (g.dur * SR); ++i) {
            const double t = i / SR;
            const float b = g.breath * (float) std::min(1.0, t / 0.04);   // 40 ms rise
            out.push_back(tick(g.note, b, true));
        }
        last = g.note;
    }
    return out;
}

static double cents_of(const float* x, int n, int note)   // the last part of a note: its period by autocorrelation
{
    const double f = 440.0 * std::pow(2.0, (note - 69) / 12.0), P = SR / f;
    const int lo = (int) (P / 1.06), hi = (int) (P * 1.06) + 2;
    double best = -1e30; int bk = lo;
    std::vector<double> r(hi + 2);
    for (int k = lo - 1; k <= hi + 1; ++k) {
        double a = 0, e0 = 0, e1 = 0;
        for (int i = 0; i + k < n; ++i) a += x[i] * x[i + k], e0 += x[i] * x[i], e1 += x[i + k] * x[i + k];
        r[k] = a / std::sqrt(e0 * e1 + 1e-30);
        if (k >= lo && k <= hi && r[k] > best) best = r[k], bk = k;
    }
    const double a = r[bk - 1], b = r[bk], c = r[bk + 1], d = 0.5 * (a - c) / (a - 2 * b + c + 1e-30);
    if (best < 0.5) return NAN;          // not speaking (or not periodic)
    return 1200.0 * std::log2(P / (bk + d));
}

static void wav(const char* path, const std::vector<float>& x)
{
    FILE* f = std::fopen(path, "wb");
    if (!f) return;
    const uint32_t n = (uint32_t) x.size(), bytes = n * 2;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(1);
    u32((uint32_t) SR); u32((uint32_t) SR * 2); u16(2); u16(16); std::fwrite("data", 1, 4, f); u32(bytes);
    for (float v : x) { const float c = std::max(-1.0f, std::min(1.0f, v * 0.5f)); u16((uint16_t) (int16_t) std::lround(c * 32767)); }
    std::fclose(f);
}

static int calibrate()
{
    static windcore::Character ch;
    static float buf1[2048];
    static wc_engine c1;
    float pos[WC_NCONTROLS];
    for (unsigned i = 0; i < WC_NCONTROLS; ++i) pos[i] = wc_control_default(i);
    double dc[128] = {}, dg[128] = {};
    int cnt[128] = {};
    for (int note = 30; note <= 99; ++note)
        for (float b : {0.3f, 0.5f, 0.7f, 0.9f}) {
            windcore::Engine ref; ref.prepare(SR); ref.p = ch.params; ref.shared = &ch.tables; ref.reset();
            wc_prepare(&c1, (float) SR, 1, buf1, 2048); wc_character(&c1, pos); wc_reset(&c1);
            const int n = (int) (0.6 * SR), w = (int) (0.25 * SR);
            std::vector<float> a(n), c(n);
            for (int i = 0; i < n; ++i) {
                const float bb = b * (float) std::min(1.0, i / SR / 0.04);
                ref.setPitch((float) note, 0); ref.setBreath(bb); ref.setGate(true); a[i] = ref.tickHost();
                wc_set_pitch(&c1, (float) note, 0); wc_set_breath(&c1, bb); wc_set_gate(&c1, 1); c[i] = wc_tick(&c1);
            }
            const double ca = cents_of(a.data() + n - w, w, note), cc = cents_of(c.data() + n - w, w, note);
            double sa = 0, sc = 0;
            for (int i = n - w; i < n; ++i) sa += a[i] * a[i], sc += c[i] * c[i];
            if (std::isnan(ca) || std::isnan(cc) || sa <= 0 || sc <= 0) continue;
            dc[note] += cc - ca, dg[note] += 10 * std::log10(sc / sa), cnt[note]++;
        }
    double sm_c[128] = {}, sm_g[128] = {};
    for (int note = 0; note < 128; ++note) {   // smoothed over three notes; outside 30..99 the nearest
        double c = 0, g = 0; int k = 0;
        for (int j = note - 1; j <= note + 1; ++j) {
            const int jj = std::max(30, std::min(99, j));
            if (cnt[jj]) c += dc[jj] / cnt[jj], g += dg[jj] / cnt[jj], ++k;
        }
        sm_c[note] = k ? c / k : 0, sm_g[note] = k ? g / k : 0;
    }
    std::printf("/* GENERATED by tools/windcore_cmp.cpp --cal (make windcore-cal). Do not edit.\n"
                " * WindCore at one times the rate (the FM-1's): its tuning and level per note against Vane's (two times), in hundredths\n"
                " * of a cent and of a dB, added to WC_CENTS and WC_GAIN */\n#ifndef MVANE_WINDCORE_OS1_H\n#define MVANE_WINDCORE_OS1_H\n"
                "#include <stdint.h>\nstatic const int16_t WC_OS1_CENTS[128] = {");
    for (int i = 0; i < 128; ++i) std::printf("%s%d", i ? ", " : "", (int) std::lround(WC_OS1_CENTS[i] - 100.0 * sm_c[i]));
    std::printf("};\nstatic const int16_t WC_OS1_GAIN[128] = {");
    for (int i = 0; i < 128; ++i) std::printf("%s%d", i ? ", " : "", (int) std::lround(WC_OS1_GAIN[i] - 100.0 * sm_g[i]));
    std::printf("};\n#endif\n");
    double mc = 0, mg = 0; int k = 0;
    for (int i = 30; i <= 99; ++i) if (cnt[i]) mc = std::max(mc, std::fabs(dc[i] / cnt[i])), mg = std::max(mg, std::fabs(dg[i] / cnt[i])), ++k;
    std::fprintf(stderr, "windcore-cal: %d notes; before this pass, the worst note %.1f cents, %.1f dB\n", k, mc, mg);
    return 0;
}

int main(int argc, char** argv)
{
    if (argc > 1 && !std::strcmp(argv[1], "--cal")) return calibrate();
    const char* dir = argc > 1 ? argv[1] : ".";
    const auto ph = phrase();
    static windcore::Character ch;
    windcore::Engine ref; ref.prepare(SR); ref.p = ch.params; ref.shared = &ch.tables; ref.reset();
    static float buf2[4096], buf1[2048];
    static wc_engine c2, c1;
    float pos[WC_NCONTROLS];
    for (unsigned i = 0; i < WC_NCONTROLS; ++i) pos[i] = wc_control_default(i);
    wc_prepare(&c2, (float) SR, 2, buf2, 4096); wc_character(&c2, pos); wc_reset(&c2);
    wc_prepare(&c1, (float) SR, 1, buf1, 2048); wc_character(&c1, pos); wc_reset(&c1);
    // the settings agree with the character's, field for field
    int bad = 0;
    for (unsigned i = 0; i < WC_NPARAMS; ++i) {
        const float a = reinterpret_cast<const float*>(&ch.params)[i], b = reinterpret_cast<const float*>(&c1.p)[i];
        if (std::fabs(a - b) > 1e-5f * std::max(1.0f, std::fabs(a))) { std::printf("FAIL setting %u: C++ %g, C %g\n", i, a, b); ++bad; }
    }
    auto tr = [](auto& e, auto setp, auto setb, auto setg, auto tk) {
        return [&e, setp, setb, setg, tk](int note, float b, bool gate) { setp(e, note); setb(e, b); setg(e, gate); return tk(e); };
    };
    auto yr = render(ph, tr(ref, [](auto& e, int n) { e.setPitch((float) n, 0); }, [](auto& e, float b) { e.setBreath(b); },
                            [](auto& e, bool g) { e.setGate(g); }, [](auto& e) { return e.tickHost(); }));
    auto y2 = render(ph, tr(c2, [](auto& e, int n) { wc_set_pitch(&e, (float) n, 0); }, [](auto& e, float b) { wc_set_breath(&e, b); },
                            [](auto& e, bool g) { wc_set_gate(&e, g); }, [](auto& e) { return wc_tick(&e); }));
    auto y1 = render(ph, tr(c1, [](auto& e, int n) { wc_set_pitch(&e, (float) n, 0); }, [](auto& e, float b) { wc_set_breath(&e, b); },
                            [](auto& e, bool g) { wc_set_gate(&e, g); }, [](auto& e) { return wc_tick(&e); }));
    char p[512];
    std::snprintf(p, sizeof p, "%s/windcore_cpp.wav", dir); wav(p, yr);
    std::snprintf(p, sizeof p, "%s/windcore_c2.wav", dir); wav(p, y2);
    std::snprintf(p, sizeof p, "%s/windcore_c1.wav", dir); wav(p, y1);
    // per segment: the last 0.25 s (held) or 0.15 s (slurred)
    std::printf("note breath | cents: C++ C2 C1 | dB: C++ C2 C1 | bright dB: C++ C2 C1\n");
    size_t at = 0; int last = -1, n = 0, spoke[3] = {0, 0, 0};
    double dc2 = 0, dc1 = 0, dl2 = 0, dl1 = 0, db2 = 0, db1 = 0, mc1 = 0, ml1 = 0;
    for (const auto& g : ph) {
        if (!g.slur || last < 0) at += (size_t) (0.15 * SR);
        const size_t len = (size_t) (g.dur * SR), win = (size_t) ((g.slur ? 0.15 : 0.25) * SR), s0 = at + len - win;
        double c[3], l[3], br[3];
        const std::vector<float>* ys[3] = {&yr, &y2, &y1};
        for (int k = 0; k < 3; ++k) {
            const float* x = ys[k]->data() + s0;
            double ss = 0, dd = 0;
            for (size_t i = 1; i < win; ++i) ss += x[i] * x[i], dd += (x[i] - x[i - 1]) * (x[i] - x[i - 1]);
            l[k] = 10 * std::log10(ss / win + 1e-20), br[k] = 10 * std::log10((dd + 1e-20) / (ss + 1e-20));
            c[k] = cents_of(x, (int) win, g.note);
            spoke[k] += !std::isnan(c[k]);
        }
        std::printf("%3d %.2f%s | %6.1f %6.1f %6.1f | %6.1f %6.1f %6.1f | %6.1f %6.1f %6.1f\n", g.note, g.breath, g.slur ? " slur" : "     ",
                    c[0], c[1], c[2], l[0], l[1], l[2], br[0], br[1], br[2]);
        if (!std::isnan(c[0]) && !std::isnan(c[1]) && !std::isnan(c[2])) {
            dc2 += std::fabs(c[1] - c[0]), dc1 += std::fabs(c[2] - c[0]), mc1 = std::max(mc1, std::fabs(c[2] - c[0]));
            dl2 += std::fabs(l[1] - l[0]), dl1 += std::fabs(l[2] - l[0]), ml1 = std::max(ml1, std::fabs(l[2] - l[0]));
            db2 += std::fabs(br[1] - br[0]), db1 += std::fabs(br[2] - br[0]);
            ++n;
        }
        at += len; last = g.note;
    }
    std::printf("\n%d notes speaking in all three (of %zu; C++ %d, C2 %d, C1 %d)\n", n, ph.size(), spoke[0], spoke[1], spoke[2]);
    std::printf("mean |difference| from the C++: C2 %.2f cents %.2f dB %.2f dB bright; C1 %.2f cents %.2f dB %.2f dB bright"
                " (worst C1 %.1f cents, %.1f dB)\n", dc2 / n, dl2 / n, db2 / n, dc1 / n, dl1 / n, db1 / n, mc1, ml1);
    return bad;
}
