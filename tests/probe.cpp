// Sound and behaviour checks for GreasyCratez Ladderz. It runs the real plugin class, not a copy of its loop.
//
//   probe                 all checks (PASS / FAIL lines, exit code = failures);  --part N = only that part
//   probe --level I N     measures every Nth program from I (tools/level.py turns that into trims)
//   probe --wav DIR I N   renders demo phrases
//   probe --study       response curves and tables for docs/DESIGN.md
#include "mpc_plugin.h"
#define GC_PLUGIN_ENTRY(x)
#include "../src/Ladderz.cpp"

#include <chrono>
#include <complex>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using mpc::MidiEvent;
typedef std::vector<float> Buf;

struct Rig
{
    std::unique_ptr<Ladderz> p{new Ladderz()};
    int block = 128; double sr = 44100; bool host = false;        // host: through the SDK's own block call, as the MPC does (it resets after a load)
    std::vector<MidiEvent> q; long now = 0; Buf L, R;
    Rig() { p->prepare(sr, 512); }
    void prog(int i) { p->setProgram(i); p->reset(); }
    void put(int i, float v) { p->set(i, v); }
    void dry() { put(p_smix, 0); put(p_emix, 0); put(p_bmix, 0); put(p_fsmix, 0); }
    void send(MidiEvent e) { e.sampleOffset = 0; q.push_back(e); }
    void on(int n, int v = 100, int ch = 0) { send(MidiEvent::noteOn(ch, n, v)); }
    void off(int n, int ch = 0) { send(MidiEvent::noteOff(ch, n)); }
    void raw(int s, int a, int b) { MidiEvent e; e.size = 3; e.data[0] = (uint8_t)s; e.data[1] = (uint8_t)a; e.data[2] = (uint8_t)b; send(e); }
    void run(double sec) { runN((long)(sec * sr)); }
    void runN(long n)
    {
        while (n > 0)
        {
            const int k = (int)std::min<long>(n, block);
            const size_t at = L.size(); L.resize(at + k); R.resize(at + k);
            float* o[2] = {&L[at], &R[at]};
            mpc::ProcessContext c; c.outputs = o; c.numOutputs = 2; c.numFrames = k; c.sampleRate = sr;
            c.midi = q.data(); c.numMidiEvents = (int)q.size();
            c.transport.bpm = 120; c.transport.tempoValid = true;
            if (host) p->internalProcess(nullptr, o, k); else p->process(c);
            q.clear(); n -= k;
        }
    }
    void clear() { L.clear(); R.clear(); }
};

static double rms(const Buf& b, size_t a = 0, size_t e = (size_t)-1)
{ e = std::min(e, b.size()); double s = 0; for (size_t i = a; i < e; ++i) s += (double)b[i] * b[i]; return std::sqrt(s / std::max<size_t>(1, e - a)); }
static double peak(const Buf& b) { double m = 0; for (float x : b) m = std::max(m, (double)std::fabs(x)); return m; }
static double db(double x) { return 20 * std::log10(std::max(1e-9, x)); }
static bool finite(const Buf& b) { for (float x : b) if (!std::isfinite(x)) return false; return true; }

static std::vector<double> spectrum(const Buf& b, size_t at, size_t n = 32768)      // magnitudes, Blackman-Harris
{
    std::vector<std::complex<double>> a(n);
    for (size_t i = 0; i < n; ++i)
    {
        const double t = 2 * M_PI * i / n, w = 0.35875 - 0.48829 * cos(t) + 0.14128 * cos(2 * t) - 0.01168 * cos(3 * t);
        a[i] = (at + i < b.size() ? b[at + i] : 0) * w;
    }
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> wl = std::polar(1.0, -2 * M_PI / len);
        for (size_t i = 0; i < n; i += len) { std::complex<double> w = 1; for (size_t k = 0; k < len / 2; ++k, w *= wl) { auto u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; } }
    }
    std::vector<double> m(n / 2); for (size_t i = 0; i < n / 2; ++i) m[i] = std::abs(a[i]); return m;
}
static double centroid(const Buf& b, size_t at, size_t n = 8192)
{ auto m = spectrum(b, at, n); double s = 0, t = 0; for (size_t i = 2; i < m.size(); ++i) { s += m[i] * i; t += m[i]; } return t > 0 ? s / t * 44100 / n : 0; }
static double peakHz(const Buf& b, size_t at, double sr = 44100)
{ const size_t n = 32768; auto m = spectrum(b, at, n); size_t k = 2; for (size_t i = 2; i + 1 < m.size(); ++i) if (m[i] > m[k]) k = i;
  const double a = std::log(m[k - 1] + 1e-12), c = std::log(m[k] + 1e-12), d = std::log(m[k + 1] + 1e-12); return (k + 0.5 * (a - d) / (a - 2 * c + d)) * sr / n; }

static void wav(const std::string& path, const Buf& L, const Buf& R)
{
    std::ofstream f(path, std::ios::binary);
    auto w4 = [&](uint32_t v) { f.write((char*)&v, 4); }; auto w2 = [&](uint16_t v) { f.write((char*)&v, 2); };
    const uint32_t n = (uint32_t)L.size() * 4;
    f.write("RIFF", 4); w4(36 + n); f.write("WAVEfmt ", 8); w4(16); w2(1); w2(2); w4(44100); w4(176400); w2(4); w2(16); f.write("data", 4); w4(n);
    for (size_t i = 0; i < L.size(); ++i) { w2((uint16_t)(int16_t)(clampf(L[i], -1, 1) * 32767)); w2((uint16_t)(int16_t)(clampf(R[i], -1, 1) * 32767)); }
}

static int fails = 0, only = 0;
static bool part(int n) { return only == 0 || only == n; }
constexpr int kParts = 14;
static void check(bool ok, const char* fmt, double a = 0, double b = 0)
{ char t[256]; std::snprintf(t, sizeof t, fmt, a, b); std::printf("%s: %s\n", ok ? "PASS" : "FAIL", t); if (!ok) ++fails; }

// One plain oscillator, filters open, everything else out of the way.
static void bare(Rig& r)
{
    r.dry();
    for (int i : {(int)p_drift, (int)p_spread, (int)p_l2, (int)p_l3, (int)p_loop, (int)p_emph, (int)p_contour, (int)p_fkey, (int)p_bias, (int)p_vcadrive, (int)p_velf, (int)p_pressf, (int)p_vela, (int)p_bass, (int)p_fine2, (int)p_fine3, (int)p_lwheel}) r.put(i, 0);
    r.put(p_drive, 0); r.put(p_cutoff, 18000); r.put(p_l1, 60); r.put(p_volume, 0); r.put(p_voices, mMono); r.put(p_as, 100); r.put(p_aa, 1); r.put(p_ar, 20);
}

int main(int argc, char** argv)
{
    const std::string mode = argc > 1 ? argv[1] : "";
    const int share_ = argc > 2 ? std::atoi(argv[2]) : 0;
    const int of = argc > 3 ? std::atoi(argv[3]) : 1;
    auto chordFor = [](int i) -> std::vector<int>
    {
        Rig r; r.prog(i); const int vm = (int)r.p->get(p_voices); const bool low = r.p->get(p_r1) < 1.5f || r.p->get(p_r2) < 1.5f, seq = r.p->get(p_smode) > 0.5f;
        if (vm == mDuo) return {55, 62};
        if (vm < mPoly4) return {low ? 45 : 60};
        if (seq && r.p->get(p_smode) < 2.5f) return {48, 55, 64};
        return {48, 60, 64, 67};
    };
    if (mode == "--level")
    {
        for (int i = share_; i < kProgramCount; i += of)
        {
            Rig r; r.prog(i); r.put(p_volume, -6);
            for (int n : chordFor(i)) r.on(n, 104);
            r.run(2.4); for (int n : chordFor(i)) r.off(n); r.run(0.6);
            double best = 0;                                                    // loudest 0.4 s
            for (size_t a = 0; a + 17640 < r.L.size(); a += 4410) best = std::max(best, std::sqrt((std::pow(rms(r.L, a, a + 17640), 2) + std::pow(rms(r.R, a, a + 17640), 2)) / 2));
            Rig t; t.prog(i); for (int n : chordFor(i)) t.on(n, 127);
            t.raw(0xD0, 127, 0); t.raw(0xB0, 1, 127); t.run(2.0);
            std::printf("%s\t%.2f\t%.3f\t%.3f\t%.0f\t%+.1f\n", kPrograms[i].name, db(best), peak(r.L), std::max(peak(t.L), peak(t.R)), centroid(r.L, 8820), db(rms(r.L) / rms(r.R)));
        }
        return 0;
    }
    if (mode == "--wav")
    {
        for (int i = std::atoi(argv[3]); i < kProgramCount; i += std::atoi(argv[4]))
        {
            Rig r; r.prog(i); const auto c = chordFor(i);
            for (int n : c) r.on(n, 104);
            r.run(1.6); for (int n : c) r.off(n); r.run(0.4); for (int n : c) r.on(n + 5, 118); r.run(1.6); for (int n : c) r.off(n + 5); r.run(1.4);
            char nm[300]; std::snprintf(nm, sizeof nm, "%s/%02d %s.wav", argv[2], i, kPrograms[i].name); wav(nm, r.L, r.R);
        }
        return 0;
    }
    if (mode == "--study")
    {
        for (int c = 0; c < 4; ++c) for (float e : {0.0f, 50.0f, 80.0f, 90.0f, 100.0f})
        {
            Rig r; bare(r); r.put(p_circuit, (float)c); r.put(p_emph, e); r.put(p_l1, 0); r.put(p_noise, 45); r.put(p_ncolor, 100); r.put(p_cutoff, 1000);
            r.on(60); r.run(4.0);
            std::vector<double> acc(4096, 0);
            for (int k = 1; k < 18; ++k) { auto m = spectrum(r.L, (size_t)k * 8192, 8192); for (size_t i = 0; i < m.size(); ++i) acc[i] += m[i] * m[i]; }
            std::printf("circuit %d emph %3.0f:", c, e);
            for (double hz : {60., 125., 250., 500., 800., 1000., 1250., 2000., 4000., 8000., 14000.})
            { const double bin = hz * 8192 / 44100; double s = 0; int n = 0; for (int i = (int)(bin * 0.93); i <= (int)(bin * 1.07 + 1); ++i) { s += acc[i]; ++n; } std::printf(" %6.1f", 10 * std::log10(s / n)); }
            std::printf("  rms %.1f\n", db(rms(r.L, 8192)));
        }
        for (int c = 0; c < 4; ++c) for (float hz : {110.0f, 440.0f, 1760.0f, 5000.0f})
        {
            Rig r; bare(r); r.put(p_circuit, (float)c); r.put(p_emph, 100); r.put(p_l1, 0); r.put(p_cutoff, hz); r.put(p_noise, 4);
            r.on(60); r.run(2.0);
            std::printf("self-osc circuit %d at %.0f: %.1f Hz (%.0f cents), %.1f dB\n", c, hz, peakHz(r.L, 44100), 1200 * std::log2(peakHz(r.L, 44100) / hz), db(rms(r.L, 44100)));
        }
        Rig d; d.on(48); d.on(60); d.on(64); d.on(67); d.run(2); std::printf("default chord %.1f dB peak %.2f\n", db(rms(d.L, 22050)), peak(d.L));
        for (float dr : {0.f, 25.f, 50.f, 75.f, 100.f}) { Rig r; r.dry(); r.put(p_voices, 0); r.put(p_drive, dr); r.on(48); r.run(2); std::printf("drive %3.0f: %.1f dB over %.2f\n", dr, db(rms(r.L, 22050)), r.L.size() ? 0.0 : 0.0); }
        for (float dr : {0.f, 25.f, 50.f, 75.f, 100.f}) { Rig r; r.dry(); r.put(p_voices, 0); r.put(p_loop, dr); r.on(48); r.run(2); std::printf("loop %3.0f: %.1f dB\n", dr, db(rms(r.L, 22050))); }
        for (float dr : {0.f, 25.f, 50.f, 75.f, 100.f}) { Rig r; r.dry(); r.put(p_voices, 0); r.put(p_vcadrive, dr); r.on(48); r.run(2); std::printf("vca %3.0f: %.1f dB\n", dr, db(rms(r.L, 22050))); }
        return 0;
    }
    if (mode == "--part") only = share_;
    if (mode == "--parts") { std::printf("%d\n", kParts); return 0; }

    if (part(1))        // tuning: every range and wave, high and low
    {
        double worst = 0;
        for (int rg = 0; rg < 5; ++rg) for (int w = 0; w < 7; ++w)
        {
            Rig r; bare(r); r.put(p_r1, (float)rg); r.put(p_w1, (float)w); r.on(69); r.run(1.3);
            const double f = 440.0 * std::pow(2.0, rg - 2), got = peakHz(r.L, 16384);
            worst = std::max(worst, std::fabs(1200 * std::log2(got / f)));
        }
        check(worst < 1.5, "VCO 1 in tune over five ranges and seven waves: worst %.2f cents", worst);
        // aliasing: a saw two octaves above middle C, everything that is not a harmonic
        for (int w : {2, 4, 1})
        {
            Rig r; bare(r); r.put(p_w1, (float)w); r.on(93); r.run(1.5);
            auto m = spectrum(r.L, 22050); double good = 0, bad = 0; const double f0 = 1760.0 * 32768 / 44100;
            for (size_t i = 20; i < 14860; ++i) { const double h = i / f0; if (std::fabs(h - std::round(h)) * f0 < 12) good += m[i] * m[i]; else bad += m[i] * m[i]; }
            check(10 * std::log10(bad / good) < -58, "wave %.0f at 1760 Hz: everything out of tune is %.1f dB down", w, 10 * std::log10(bad / good));
        }
        Rig r; bare(r); r.put(p_l1, 0); r.put(p_l2, 60); r.put(p_sync, 1); r.put(p_semi2, 7); r.on(81); r.run(1.5);
        auto m = spectrum(r.L, 22050); double good = 0, bad = 0; const double f0 = 880.0 * 32768 / 44100;
        for (size_t i = 20; i < 14860; ++i) { const double h = i / f0; if (std::fabs(h - std::round(h)) * f0 < 12) good += m[i] * m[i]; else bad += m[i] * m[i]; }
        check(10 * std::log10(bad / good) < -45, "hard sync at 880 Hz: everything off the master's harmonics is %.1f dB down", 10 * std::log10(bad / good));
        Rig l; bare(l); l.put(p_l1, 0); l.put(p_l3, 60); l.put(p_r3, 0); l.put(p_w3, 2); l.on(60); l.run(3.0);
        int turns = 0; double top = 0; for (size_t i = 22050; i < l.L.size(); ++i) top = std::max(top, (double)std::fabs(l.L[i])); long lastT = 0; for (size_t i = 22051; i < l.L.size(); ++i) if (std::fabs(l.L[i]) > 0.5 * top && (long)i - lastT > 4000) { ++turns; lastT = (long)i; }
        check(turns >= 4 && turns <= 6, "VCO 3 in Low is an LFO: %.0f turns in 2.5 s", turns);
    }
    if (part(2))        // filters
    {
        for (int c = 0; c < 4; ++c)
        {
            double worst = 0, lo = 0, hi = -99;
            for (float hz : {110.0f, 440.0f, 1760.0f, 5000.0f})
            {
                Rig r; bare(r); r.put(p_circuit, (float)c); r.put(p_emph, 100); r.put(p_l1, 0); r.put(p_cutoff, hz); r.put(p_noise, 4); r.on(60); r.run(1.6);
                worst = std::max(worst, std::fabs(1200 * std::log2(peakHz(r.L, 30000) / hz))); const double d = db(rms(r.L, 44100)); lo = std::min(lo, d); hi = std::max(hi, d);
            }
            check(worst < 32, "circuit %.0f sings in tune with the knob: worst %.0f cents", c, worst);
            check(hi - lo < 14 && hi < -5, "... at %.1f dB", hi);
        }
        // slopes from filtered noise
        auto noiseCurve = [&](std::function<void(Rig&)> set, std::vector<double> hz)
        {
            Rig r; bare(r); r.put(p_l1, 0); r.put(p_noise, 45); r.put(p_ncolor, 100); set(r); r.on(60); r.run(6.0);
            std::vector<double> acc(4096, 0), out; for (int k = 1; k < 30; ++k) { auto m = spectrum(r.L, (size_t)k * 8192, 8192); for (size_t i = 0; i < m.size(); ++i) acc[i] += m[i] * m[i]; }
            for (double f : hz) { const double bin = f * 8192 / 44100; double s = 0; int n = 0; for (int i = (int)(bin * 0.9); i <= (int)(bin * 1.1 + 1); ++i) { s += acc[(size_t)i]; ++n; } out.push_back(10 * std::log10(s / n)); }
            return out;
        };
        auto a = noiseCurve([](Rig& r) { r.put(p_cutoff, 500); r.put(p_emph, 0); }, {2000, 4000});
        check(std::fabs(a[0] - a[1] - 23) < 3, "Ladder 24 falls %.1f dB an octave", a[0] - a[1]);
        a = noiseCurve([](Rig& r) { r.put(p_circuit, 1); r.put(p_cutoff, 500); r.put(p_emph, 0); }, {2000, 4000});
        check(std::fabs(a[0] - a[1] - 12) < 2.5, "Ladder 12 falls %.1f dB an octave", a[0] - a[1]);
        a = noiseCurve([](Rig& r) { r.put(p_hpf, 4000); r.put(p_drive, 0); }, {900, 1800});
        check(std::fabs(a[1] - a[0] - 24) < 3, "the high-pass rises %.1f dB an octave", a[1] - a[0]);
        a = noiseCurve([](Rig& r) { r.put(p_couple, 1); r.put(p_width, 1.0); r.put(p_cutoff, 2000); r.put(p_emph, 0); }, {250, 1300, 8000});
        check(a[1] - a[0] > 25 && a[1] - a[2] > 25, "coupled band-pass: %.0f dB down below, %.0f above", a[1] - a[0], a[1] - a[2]);
        a = noiseCurve([](Rig& r) { r.put(p_couple, 2); r.put(p_width, 2.5); r.put(p_cutoff, 1000); r.put(p_emph, 0); }, {100, 1000, 9000});
        check(a[0] - a[1] > 14 && a[2] - a[1] > 14, "coupled notch: %.0f dB hole seen from below, %.0f from above", a[0] - a[1], a[2] - a[1]);
        a = noiseCurve([](Rig& r) { r.put(p_emph, 70); r.put(p_bass, 0); r.put(p_cutoff, 1000); }, {100});
        auto b = noiseCurve([](Rig& r) { r.put(p_emph, 70); r.put(p_bass, 100); r.put(p_cutoff, 1000); }, {100});
        check(b[0] - a[0] > 5, "Bass Keep gives back %.1f dB of bass", b[0] - a[0]);
        // Low end: two oscillators on a low note must add up, on the first note and on every note of a line that never falls silent.
        auto low = [](const Buf& x, size_t at, double hz) { double re = 0, im = 0; const int n = (int)(std::floor(0.16 * hz) * 44100 / hz); for (int i = 0; i < n; ++i) { re += x[at + i] * cos(2 * M_PI * hz * i / 44100); im += x[at + i] * sin(2 * M_PI * hz * i / 44100); } return db(2 * std::sqrt(re * re + im * im) / n); };
        double least = 99, most = -99;
        for (int w = 0; w < 7; ++w) for (int u = 0; u < 7; ++u)
        {
            Rig one, two; for (Rig* r : {&one, &two}) { bare(*r); r->put(p_w1, (float)w); r->put(p_w2, (float)u); r->put(p_l1, 40); r->put(p_pw1, 30); r->put(p_pw2, 30); }
            two.put(p_l2, 40); two.put(p_fine2, 7);
            one.on(36); two.on(36); one.run(0.4); two.run(0.4);
            least = std::min(least, low(two.L, 4410, 65.406) - low(one.L, 4410, 65.406));
        }
        check(least > 1.0, "a second oscillator adds to a low note, whatever the two waves: at least %.1f dB", least);
        Rig t; bare(t); t.put(p_w1, 2); t.put(p_w2, 2); t.put(p_l2, 60); t.put(p_fine2, 9); t.put(p_ar, 200); least = 99;
        for (int i = 0; i < 48; ++i)
        {
            t.clear(); t.on(36); t.run(0.2); t.off(36); t.run(0.05);
            const double y = low(t.L, 1500, 65.406); least = std::min(least, y); most = std::max(most, y);
        }
        check(most - least < 2.0, "48 low notes in a row: the fundamental stays within %.1f dB", most - least);
        t.clear(); t.on(36); t.run(12.0); least = 99; most = -99;
        for (double s = 0.2; s < 11.5; s += 0.1) { const double y = low(t.L, (size_t)(s * 44100), 65.406); least = std::min(least, y); most = std::max(most, y); }
        check(most - least < 3.5, "one low note held for 12 s: the fundamental stays within %.1f dB", most - least);
    }
    if (part(3))        // contours, clicks, levels
    {
        for (float d : {50.0f, 400.0f, 2000.0f})
        {
            Rig r; bare(r); r.put(p_w1, 6); r.put(p_as, 0); r.put(p_ad, d); r.on(81); r.run(0.02 + 0.001 * d);
            const double at = rms(r.L, r.L.size() - 300), top = rms(r.L, 300, 700);
            check(std::fabs(db(at / top) + 34.7) < 5, "decay %.0f ms: %.1f dB left at the end", d, db(at / top));
        }
        Rig r; bare(r); r.put(p_w1, 6); r.put(p_aa, 0.5); r.on(45); r.run(0.05);
        size_t i90 = 0; for (size_t i = 0; i < r.L.size() && !i90; ++i) if (std::fabs(r.L[i]) > 0.5 * peak(r.L)) i90 = i;
        check(i90 < 260, "fastest attack: half way up after %.0f samples", (double)i90);
        double lo = 9, hi = -99;
        for (float dr : {0.f, 25.f, 50.f, 75.f, 100.f}) { Rig q; q.dry(); q.put(p_voices, 0); q.put(p_drive, dr); q.on(48); q.run(2); const double x = db(rms(q.L, 22050)); lo = std::min(lo, x); hi = std::max(hi, x); }
        check(hi - lo < 5, "Drive changes loudness by %.1f dB only", hi - lo);
        Rig f; f.dry(); f.put(p_voices, 0); f.put(p_loop, 60); f.on(40); f.run(60);
        double dc = 0; for (size_t i = f.L.size() - 44100; i < f.L.size(); ++i) dc += f.L[i] / 44100.0;
        check(finite(f.L) && peak(f.L) < 1 && std::fabs(dc) < 0.004, "a minute of feedback: peak %.2f, DC %.4f", peak(f.L), dc);
        // retrigger and steal: nothing may jump
        Rig k; bare(k); k.put(p_w1, 6); k.put(p_voices, mPoly4); k.put(p_aa, 5); k.put(p_ar, 60);
        for (int i = 0; i < 40; ++i) { k.on(45 + (i * 7) % 12); k.run(0.031); if (i % 3 == 0) k.off(45 + (i * 7) % 12); }
        double jump = 0; for (size_t i = 1; i < k.L.size(); ++i) jump = std::max(jump, (double)std::fabs(k.L[i] - k.L[i - 1]));
        check(jump < 0.06, "stealing voices: largest step %.3f", jump);
    }
    if (part(4))        // sequencer and arpeggiator
    {
        auto onsets = [](Rig& r) { std::vector<double> t; double e = 0; long last = -9999; for (size_t i = 0; i + 64 < r.L.size(); i += 64) { double s = 0; for (int j = 0; j < 64; ++j) s += std::fabs(r.L[i + j]); if (s > 0.8 && e < 0.1 && (long)i - last > 2000) { t.push_back(i / 44100.0); last = (long)i; } e = s; } return t; };
        Rig r; bare(r); r.put(p_smode, 1); r.put(p_sdiv, 5); r.put(p_sgate, 40); r.put(p_ar, 5); r.put(p_ad, 3000); r.on(48); r.run(4.0);
        auto t = onsets(r); double worst = 0; for (size_t i = 0; i < t.size(); ++i) worst = std::max(worst, std::fabs(t[i] - t[0] - 0.125 * i));
        check(t.size() == 32 && worst < 0.003, "16 beats of 1/16: %.0f notes, worst timing error %.4f s", (double)t.size(), worst);
        r.off(48); r.clear(); r.run(1.0); check(rms(r.L, 30000) < 1e-4, "it stops with the key: %.6f", rms(r.L, 30000));
        Rig l; bare(l); l.put(p_smode, 2); l.on(48); l.run(0.2); l.off(48); l.clear(); l.run(2.0); check(rms(l.L, 44100) > 0.01, "latch keeps it running: %.3f", rms(l.L, 44100));
        l.on(48); l.run(0.1); l.off(48); l.run(0.5); l.clear(); l.run(0.5); check(rms(l.L) < 1e-4, "the latched key stops it: %.6f", rms(l.L));
        Rig a; bare(a); a.put(p_smode, 3); a.put(p_sdiv, 1); a.put(p_w1, 6); a.put(p_sgate, 80); a.on(60); a.on(64); a.on(67); a.run(4.0);
        const double w[4] = {60, 64, 67, 60}; double off = 0;
        for (int i = 0; i < 4; ++i) { Buf s(a.L.begin() + 22050 * i + 2000, a.L.begin() + 22050 * i + 14000); double z = 0; for (size_t j = 1; j < s.size(); ++j) z += s[j - 1] <= 0 && s[j] > 0; off = std::max(off, std::fabs(12 * std::log2(z * 44100 / 12000 / 440) + 69 - w[i])); }
        check(off < 0.6, "arpeggio up plays the chord: worst %.2f semitones off", off);
        Rig s; bare(s); s.put(p_smode, 1); for (int i = 0; i < 8; ++i) s.put(p_g1 + i * (p_g2 - p_g1), 3); s.on(48); s.run(1); check(rms(s.L) < 1e-5, "all steps skipped: silence, no hang (%.6f)", rms(s.L));
        Rig v; bare(v); v.put(p_smode, 1); v.put(p_g2, 1); v.put(p_w1, 6); v.put(p_a2, 12); v.on(60); v.run(0.25);
        double dip = 9; for (size_t i = 3000; i + 400 < 8000; i += 200) dip = std::min(dip, rms(v.L, i, i + 400)); check(dip > 0.5 * rms(v.L, 2500, 4500), "a slide has no gap: dip to %.2f of the level", dip / rms(v.L, 2500, 4500));
    }
    if (part(5))        // effects
    {
        Rig r; bare(r); r.put(p_w1, 6); r.put(p_fsmix, 100); r.put(p_fshz, 100); r.put(p_fsdir, 0); r.on(81); r.run(1.5);
        auto at = [](Rig& q, double hz) { auto m = spectrum(q.L, 22050); const size_t b = (size_t)(hz * 32768 / 44100 + 0.5); double x = 0; for (size_t i = b - 4; i < b + 5; ++i) x = std::max(x, m[i]); return db(x); };
        check(at(r, 980) - at(r, 780) > 38, "shifter: the other sideband is %.0f dB down", at(r, 980) - at(r, 780));
        // the bank, all bands at their default: how flat?
        auto resp = [&](float mix, double hz) { Rig q; bare(q); q.put(p_w1, 6); q.put(p_fkey, 0); q.put(p_bmix, mix); q.put(p_bspread, 0); q.on(69 + (int)std::lround(12 * std::log2(hz / 440))); q.run(0.6); return db(rms(q.L, 13230)); };
        double lo = 99, hi = -99; for (double hz = 60; hz < 9000; hz *= std::pow(2, 0.25)) { const double x = resp(100, hz) - resp(0, hz); lo = std::min(lo, x); hi = std::max(hi, x); std::printf("%.0f:%.1f ", hz, x); }
        std::printf("\n"); check(hi - lo < 7 && hi < 4 && lo > -5, "the bank at rest: %.1f .. %.1f dB", lo, hi);
        for (float d : {0.0f, 50.0f, 100.0f})
        {
            Rig q; bare(q); q.put(p_smix, 100); q.put(p_sdecay, d); q.put(p_l1, 0); q.put(p_noise, 60); q.put(p_as, 0); q.put(p_ad, 20); q.on(60); q.run(9.0);
            const double a = db(rms(q.L, 8820, 17640)); size_t t = 17640; while (t + 8820 < q.L.size() && db(rms(q.L, t, t + 8820)) > a - 30) t += 2205;
            const double t60 = (t - 8820) / 44100.0 * 2; const double want = 0.8 * std::pow(4.3, d / 100);
            check(t60 > 0.7 * want && t60 < 1.4 * want, "spring decay: %.2f s for %.2f s", t60, want);
            check(std::fabs(db(rms(q.L) / rms(q.R))) < 2.0, "... left against right %.1f dB", db(rms(q.L) / rms(q.R)));
        }
        Rig e; bare(e); e.put(p_emix, 100); e.put(p_efb, 95); e.put(p_smix, 100); e.put(p_sdecay, 100); e.put(p_fsmix, 60); e.put(p_fsfb, 90); e.put(p_bmix, 50); for (int i = 0; i < 14; ++i) e.put(p_fb0 + i, 100);
        for (int i = 0; i < 60; ++i) { e.on(40 + i % 24, 127); e.run(1.0); e.off(40 + i % 24); }
        check(finite(e.L) && peak(e.L) < 1.0, "a minute of everything at full: peak %.2f", peak(e.L));
        e.clear(); e.run(30); e.clear(); e.run(1); check(rms(e.L) < 0.02, "and it dies away: %.5f", rms(e.L));
    }
    for (int batch = 0; batch < 4; ++batch) if (part(8 + batch))        // four times 75 random patches, played hard: finite, below full scale, never stuck
    {
        Rng g; g.seed(77 + 1000 * batch); double worst = 0; int bad = 0, stuck = 0;
        for (int k = 0; k < 75; ++k)
        {
            Rig r; r.block = 64 + (int)(g.next() % 400);
            for (int i = 1; i < kSound; ++i) { const mpc::Param& d = r.p->param(i); const float u = 0.5f + 0.5f * g.bi(); r.put(i, d.kind == mpc::Param::Kind::Float && d.max > 900 ? d.min * std::pow(d.max / std::max(1e-3f, d.min), u) : d.min + u * (d.max - d.min)); }
            r.put(p_ar, 100); r.put(p_efb, 30); r.put(p_sdecay, 20); r.put(p_volume, 0);
            for (int n : {36, 60, 67, 96}) r.on(n, 127);
            r.raw(0xB0, 1, 127); r.raw(0xD0, 127, 0); r.raw(0xE0, 127, 127); r.run(0.8);
            for (int i = 1; i < 60; ++i) r.put(i, r.p->param(i).min);
            r.run(0.1);
            for (int i = 1; i < 60; ++i) r.put(i, r.p->param(i).max);
            r.run(0.1);
            r.put(p_smode, 0); r.put(p_ar, 100); for (int n : {36, 60, 67, 96}) r.off(n);
            if (!finite(r.L) || !finite(r.R)) ++bad;
            worst = std::max(worst, std::max(peak(r.L), peak(r.R)));
            r.put(p_smix, 0); r.put(p_emix, 0); r.put(p_fsfb, 0); r.run(3.0); r.clear(); r.run(0.3); if (rms(r.L) > 1e-3) { ++stuck; }
        }
        check(bad == 0 && worst < 1.0, "75 random patches: %.0f broken, peak %.3f", bad, worst);
        check(stuck == 0, "%.0f notes left hanging", stuck);
    }
    if (part(6) || part(7))        // cables, block size, silence, reports
    {
        auto play = [](int block, std::function<void(Rig&)> set) { Rig r; r.block = block; set(r); r.on(48); r.on(55); r.runN(22016); r.off(48); r.runN(22016); return r.L; };
        auto none = [](Rig&) {};
        Buf a = play(128, none), b = play(32, none), c = play(512, none); double d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max(d, (double)std::max(std::fabs(a[i] - b[i]), std::fabs(a[i] - c[i])));
        check(d < 2e-3, "same sound at 32, 128 and 512 frames: %.6f apart", d);
        auto diff = [&](std::function<void(Rig&)> set) { Buf x = play(128, set); double s = 0; for (size_t i = 0; i < x.size(); ++i) s += std::pow(x[i] - a[i], 2); return db(std::sqrt(s / x.size()) / rms(a)); };
        int dead = 0;
        for (int s = only == 7 ? 6 : 1; s < (only == 6 ? 6 : (int)kSources); ++s) for (int t = 1; t < kTargets; ++t)
        {
            const double x = diff([&](Rig& r) { r.put(p_c1src, (float)s); r.put(p_c1dst, (float)t); r.put(p_c1amt, 80); if (s == sWheel) r.raw(0xB0, 1, 100); if (s == sPress) r.raw(0xD0, 100, 0); if (t == tFm) r.put(p_l3, 40); if (t == tP3) r.put(p_l3, 40); if (t == tWidth) r.put(p_w1, 5); if (t == tHigh && s != sNoise) r.put(p_hpf, 200); });
            if (x < -45) { ++dead; std::printf("   source %d to target %d does nothing (%.0f dB)\n", s, t, x); }
        }
        check(dead == 0, "every cable of this half does something: %.0f dead", dead);
        Rig q; q.run(4.0); q.clear(); q.run(0.1); check(peak(q.L) == 0, "silent when nothing plays: %g", peak(q.L));
    }
    if (part(12) || part(13))        // the patchbay: every pin, its keys, and nothing lost or pressed by a saved project
    {
        auto play = [](std::function<void(Rig&)> set)
        {
            Rig r; r.put(p_hpf, 150); r.put(p_l3, 40); r.put(p_w1, 5); r.put(p_w3, 5); r.put(p_as, 90); r.put(p_shclock, 5); r.put(p_xa, 200); set(r);
            r.on(48); r.on(55); r.raw(0xD0, 100, 0); r.runN(22016); r.off(48); r.off(55); r.runN(11008); return r;
        };
        const Rig a = play([](Rig&) {});
        int dead = 0, wild = 0;
        for (int k = only == 13 ? 32 : 0; k < (only == 12 ? 32 : 64); ++k) for (float amount : {60.0f, -60.0f})
        {
            const Rig b = play([&](Rig& r) { r.put(p_pin00 + k, 1); r.put(p_att1 + k / 16, amount); });
            double s = 0; for (size_t i = 0; i < a.L.size(); ++i) s += std::pow(b.L[i] - a.L[i], 2) + std::pow(b.R[i] - a.R[i], 2);
            const double x = db(std::sqrt(s / a.L.size()) / rms(a.L));
            if (x < -40) { ++dead; std::printf("   pin %d%d at %.0f does nothing (%.0f dB)\n", k / 8, k % 8, amount, x); }
            if (!finite(b.L) || peak(b.L) > 1.0) ++wild;
        }
        check(dead == 0 && wild == 0, "every pin of this half does something, both ways: %.0f dead, %.0f too loud", dead, wild);
        if (part(12))
        {
            Rig r; r.on(48); r.run(0.2);
            auto plugged = [&] { int n = 0; for (int k = 0; k < 64; ++k) n += r.p->get(p_pin00 + k) > 0.5f; return n; };
            r.put(p_mclassic, 1); r.run(0.01); check(plugged() == 4 && r.p->get(p_mclassic) == 0, "Classic plugs four pins and springs back: %.0f", plugged());
            int lo = 64, hi = 0, same = 0; std::string was;
            int col[8] = {};
            for (int n = 0; n < 60; ++n)
            {
                r.put(p_mrepatch, 1); r.run(0.013); std::string now; for (int k = 0; k < 64; ++k) now += r.p->get(p_pin00 + k) > 0.5f ? '1' : '0';
                for (int k = 0; k < 64; ++k) col[k % 8] += now[(size_t)k] == '1';
                lo = std::min(lo, plugged()); hi = std::max(hi, plugged()); same += now == was; was = now;
            }
            check(lo >= 2 && hi <= 6 && same == 0, "Repatch plugs %.0f to %.0f pins, never the same twice", lo, hi);
            check(*std::min_element(col, col + 8) > 0, "Repatch reaches every column; Pitch got %.0f pins in 60 rolls, VCO 2 %.0f", col[0], col[1]);
            std::vector<uint8_t> saved = r.p->internalSaveState(); const int had = plugged();
            r.put(p_mclear, 1); r.run(0.01); check(plugged() == 0 && r.p->get(p_mclear) == 0, "Clear pulls every pin: %.0f left", plugged());
            r.p->internalLoadState(saved.data(), saved.size()); r.run(0.5); check(plugged() == had, "a loaded project keeps its %.0f pins, and no key fires (%.0f)", had, plugged());
            for (int key : {(int)p_mclassic, (int)p_mrepatch, (int)p_mclear})          // the worst case: saved in the very moment a key was down
            {
                Rig one; one.put(p_pin00 + 9, 1); one.put(p_pin00 + 42, 1); one.put(p_att1, 33); one.put(key, 1);
                const std::vector<uint8_t> held = one.p->internalSaveState();
                Rig two; two.host = true; two.run(0.1); two.p->internalLoadState(held.data(), held.size()); two.run(0.3);
                int other = 0; for (int i = 0; i < kSound; ++i) other += i != key && two.p->get(i) != one.p->get(i);
                check(other == 0 && two.p->get(key) == 0, "a project saved with a key down opens as it was: %.0f settings differ", other);
            }
            for (int k = 0; k < 64; ++k) r.put(p_pin00 + k, 1);
            for (int k = 0; k < 4; ++k) r.put(p_att1 + k, 100);
            r.on(60, 127); r.on(67, 127); r.raw(0xD0, 127, 0); r.clear(); r.run(3.0); check(finite(r.L) && peak(r.L) < 1.0 && peak(r.R) < 1.0, "all 64 pins at full: peak %.3f", peak(r.L));
        }
        if (part(13))        // a pin pulled or plugged while a plain note sounds must not click
        {
            Rig r; bare(r); r.put(p_w1, 6); r.put(p_att1, 100); r.on(48, 127); r.run(1.0);
            auto step = [&] { double m = 0; for (size_t i = 2; i < r.L.size(); ++i) m = std::max(m, (double)std::fabs(r.L[i] - 2 * r.L[i - 1] + r.L[i - 2])); return m; };
            r.clear(); r.run(0.3); const double calm = step() / rms(r.L);
            r.clear(); r.put(p_pin00 + 6, 1); r.run(0.15); r.put(p_pin00 + 6, 0); r.run(0.15); const double busy = step() / rms(r.L);
            check(busy < 8 * calm + 0.01, "plugging Level while a note sounds: curvature %.4f, calm %.4f", busy, calm);
        }
    }
    if (part(kParts))        // cost, alone
    {
        auto cost = [](const char* n, std::function<void(Rig&)> set, int notes)
        {
            Rig r; set(r); for (int i = 0; i < notes; ++i) r.on(40 + 5 * i); r.run(0.3); r.clear();
            const auto t = std::chrono::steady_clock::now(); r.run(6.0);
            std::printf("   %-34s %.2f %% of one PC core\n", n, 100 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() / 6.0);
        };
        cost("mono", [](Rig& r) { r.put(p_voices, 0); }, 1);
        cost("poly 4", [](Rig&) {}, 4);
        cost("poly 6", [](Rig& r) { r.put(p_voices, 5); }, 6);
        cost("poly 6, high-pass + sync + FM", [](Rig& r) { r.put(p_voices, 5); r.put(p_hpf, 100); r.put(p_sync, 3); r.put(p_fm, 30); }, 6);
        cost("the same + all four effects", [](Rig& r) { r.put(p_voices, 5); r.put(p_hpf, 100); r.put(p_sync, 3); r.put(p_fm, 30); r.put(p_bmix, 100); r.put(p_fsmix, 50); r.put(p_emix, 40); r.put(p_smix, 40); }, 6);
        cost("poly 6, 16 pins", [](Rig& r) { r.put(p_voices, 5); for (int k = 0; k < 64; k += 4) r.put(p_pin00 + k + k / 8 % 4, 1); }, 6);
        cost("dry mono", [](Rig& r) { r.dry(); r.put(p_voices, 0); }, 1);
    }
    return fails;
}
