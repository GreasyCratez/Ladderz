// ld_engine.h - the Ladderz voices: an East Coast modular, eight circuits side by side.
//
// SPDX-License-Identifier: MIT
//
//   VCO 1 -+   (VCO 2 / 3 can be hard synced to VCO 1; VCO 3, the patchbay and the cables bend pitch at audio rate)
//   VCO 2 -+
//   VCO 3 -+-> MIXER, overloads -> HIGH PASS 24 dB -> LOW PASS ladder -> VCA -+-> pan -> out
//   noise -+      ^                (coupler: series, band-pass or notch)      |
//   ring  -+      +------- FEEDBACK: tone, phase, DC block <------------------+
//
//   Three contours (filter ADSR with trigger delay, loudness ADSR, AR), one LFO, sample + hold, an 8 x 8 patchbay, four cables.
//
// Four circuits share one vector (V); everything in the sound path runs at twice the sample rate, with one decimator at the
// end. Control values are worked out every 16 samples and ramped in between. Numbers and sources: docs/DESIGN.md.
#pragma once
#include "ld_params.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#endif

namespace ld {

typedef float V __attribute__((vector_size(16)));
typedef int32_t I4 __attribute__((vector_size(16)));
typedef uint32_t U4 __attribute__((vector_size(16)));

static inline V splat(float x) { return V{x, x, x, x}; }
static inline V vsel(I4 m, V a, V b) { return (V)((m & (I4)a) | (~m & (I4)b)); }
static inline V vmaxv(V a, V b) { return vsel(a > b, a, b); }
static inline V vminv(V a, V b) { return vsel(a < b, a, b); }
static inline V vabsv(V a) { return (V)((I4)a & I4{0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF}); }
static inline float sum4(V a) { return a[0] + a[1] + a[2] + a[3]; }

static inline V rcp(V x)            // 1 / x. 32-bit ARM has no vector division: estimate and two Newton steps (24 bits)
{
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    float32x4_t v; std::memcpy(&v, &x, 16);
    float32x4_t e = vrecpeq_f32(v);
    e = vmulq_f32(e, vrecpsq_f32(v, e));
    e = vmulq_f32(e, vrecpsq_f32(v, e));
    V r; std::memcpy(&r, &e, 16); return r;
#else
    return splat(1.0f) / x;
#endif
}
static inline V vexp2(V x)          // 2^x, relative error under 1e-4, for audio-rate pitch and cutoff
{
    x = vmaxv(vminv(x, splat(12.0f)), splat(-12.0f)) + splat(16.0f);        // positive: truncation is floor
    const I4 i = __builtin_convertvector(x, I4);
    const V f = x - __builtin_convertvector(i, V);
    const V m = splat(1.0f) + f * (splat(0.695976f) + f * (splat(0.224940f) + f * splat(0.079084f)));
    return (V)((I4)m + ((i - 16) << 23));
}
static inline V clip(V x)           // straight in the middle, flat at +-1 from +-1.5
{
    x = vmaxv(vminv(x, splat(1.5f)), splat(-1.5f));
    return x - x * x * x * splat(4.0f / 27.0f);
}
static inline float clip1(float x) { x = x < 1.5f ? (x > -1.5f ? x : -1.5f) : 1.5f; return x - x * x * x * (4.0f / 27.0f); }

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float wrap01(float p) { return p - std::floor(p); }
static inline float fexp2(float x)
{
    x = clampf(x, -40.0f, 40.0f);
    const float fl = std::floor(x), f = x - fl;
    const float m = 1.0f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * (0.0096181f + f * 0.0013333f))));
    union { int32_t i; float f; } u;
    u.i = ((int32_t)fl + 127) << 23;
    return u.f * m;
}
static inline float fsin1(float p)       // sin(2 pi p)
{
    p -= std::floor(p + 0.5f);
    const float t = 1.0f - 4.0f * std::fabs(p - (p > 0.0f ? 0.25f : -0.25f));
    const float s = t * (1.5706268f + t * t * (-0.6432292f + t * t * 0.0727102f));
    return p >= 0.0f ? s : -s;
}
static inline float ftan(float x) { const float q = x * x; return x * (15.0f - q) / (15.0f - 6.0f * q); }   // x < 0.8

struct Rng
{
    uint32_t s = 0x9E3779B9u;
    void seed(uint32_t v) { s = v ? v : 1u; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float bi() { return (float)(int32_t)next() * (1.0f / 2147483648.0f); }
};

constexpr int kLanes = 8;            // voice circuits
constexpr int kTick = 16;            // samples between control updates
constexpr int kOs = 2 * kTick;       // the same in oversampled samples

enum Source { sOff, sFilt, sAr, sLfo, sSh, sVco2, sVco3, sNoise, sKeys, sVel, sPress, sWheel };
enum Target { tOff, tP1, tP2, tP3, tWidth, tLow, tHigh, tEmph, tLevel, tPan, tLoop, tFm, tAccent, tTime };
// The patchbay: rows and columns of its pins, in the order of the panel. PITCH is all three oscillators.
constexpr int kPinRow[8] = {sFilt, sAr, sLfo, sSh, sVco3, sNoise, sVel, sPress};
constexpr int kPinCol[8] = {tP1, tP2, tWidth, tLow, tHigh, tEmph, tLevel, tPan};
constexpr bool pinAudio(int r, int c) { return (r == 4 || r == 5) && (c == 0 || c == 1 || c == 3 || c == 6); }      // these run at audio rate
enum Mode { mMono, mDuo, mStack4, mStack8, mPoly4, mPoly6 };

// ---------------------------------------------------------------------------------------------------------------------
// Control values, derived from the parameters once per block
// ---------------------------------------------------------------------------------------------------------------------
struct Env { float a = 1, d = 1, s = 1, r = 1; };

struct Ctl
{
    float sr = 44100, dt = kTick / 44100.0f, bpm = 120;
    int mode = mPoly4, prio = 0, circuit = 0, couple = 0, sync = 0, ringSel = 0, wheelTo = 0;
    bool multi = true, repeat = false, fmLin = false, glideLegato = false, hpOn = false;
    float range[3] = {0, 0, 0}, wSaw[3] = {0, 0, 0}, wPul[3] = {0, 0, 0}, wTri[3] = {0, 0, 0}, wSin[3] = {0, 0, 0}, pw[3] = {0.5f, 0.5f, 0.5f};
    bool key3 = true;
    float lvl[3] = {0, 0, 0}, noise = 0, ncol = 1, ring = 0;
    float fm = 0, drive = 1, mk = 1, bias = 0, loop = 0, loopLp = 0.3f, vd = 0.5f, vmk = 1;
    float pwm = 0, pwmRate = 1;
    float lp = 9, emph = 0, bass = 0, hp = 3, hpEmph = 0, width = 1.5f, contour = 0, fkey = 0, hpEnv = 0, hpKey = 0, velF = 0, pressF = 0, velA = 0, fmLp = 0;
    Env fe, ae; float xa = 1, xr = 1, xPitch = 0, xPitch2 = 0; int fDelay = 0; float envKey = 0;
    float lfoInc = 0.001f; double lfoBeats = 0; int lfoShape = 0; float lfoIn = 1, lPitch = 0, lLow = 0, lAmp = 0, lWheel = 0;
    int shSrc = 0, shClock = 0; float shBeat = 0, shLag = 1, shPan = 0, shPitch = 0, shPitch2 = 0, shLow = 0, shPw = 0;
    int cSrc[4] = {0, 0, 0, 0}, cDst[4] = {0, 0, 0, 0}; float cAmt[4] = {0, 0, 0, 0}, cLag[4] = {1, 1, 1, 1}; bool cAudio[4] = {false, false, false, false};
    float pin[8][8] = {};                            // what a plugged pin passes on, 0 = open
    int rDst[2] = {0, 0}; float rAmt[2] = {0, 0}, rLag[2] = {1, 1};
    float glide = 1, slide = 1, drift = 0, tune = 0, spread = 0, uni = 0;
    bool fmOn = false, syncOn = false;
    float zero[3] = {0, 0, 0};                       // where in its cycle each oscillator's fundamental starts to fall, as a saw's does at 0
};

inline float tickStep(float shape, float ms, float dt) { return 1.0f - std::exp(-dt * shape / (0.001f * std::max(ms, 0.2f))); }

inline void deriveCtl(const Patch& p, Ctl& c, float sr, float bpm)
{
    auto pc = [&](int i) { return p[(size_t)i] * 0.01f; };
    auto pick = [&](int i, int n) { return std::min(n - 1, std::max(0, (int)std::floor(p[(size_t)i] + 0.5f))); };
    c.sr = sr; c.dt = (float)kTick / sr; c.bpm = bpm;
    c.mode = pick(p_voices, 6); c.prio = pick(p_prio, 3);
    static const int kR[3] = {p_r1, p_r2, p_r3}, kW[3] = {p_w1, p_w2, p_w3}, kPw[3] = {p_pw1, p_pw2, p_pw3}, kL[3] = {p_l1, p_l2, p_l3};
    static const float oct = 12.0f;
    for (int n = 0; n < 3; ++n)
    {
        const int r = pick(kR[n], n == 2 ? 6 : 5) - (n == 2 ? 1 : 0);
        c.range[n] = r < 0 ? -84.0f : ((float)r - 2.0f) * oct;
        const int w = pick(kW[n], 7);
        c.wTri[n] = w == 0 ? 1.0f : w == 1 ? 0.55f : 0.0f;
        c.wSaw[n] = w == 1 ? 0.45f : w == 2 ? 0.82f : w == 3 ? -0.82f : 0.0f;
        c.wPul[n] = w == 4 || w == 5 ? 0.62f : 0.0f;
        c.wSin[n] = w == 6 ? 1.0f : 0.0f;
        c.pw[n] = w == 4 ? 0.5f : 1.0f - pc(kPw[n]);
        const float l = pc(kL[n]);
        c.lvl[n] = l * std::sqrt(l);
        const float tri = 0.811f * c.wTri[n] + c.wSin[n], pul = 1.273f * fsin1(0.5f * c.pw[n]) * c.wPul[n], at = 0.5f * (1.0f + c.pw[n]);
        c.zero[n] = std::atan2(pul * fsin1(at) - 0.637f * c.wSaw[n], pul * fsin1(at + 0.25f) - tri) * 0.1591549f - 0.75f;
    }
    c.range[1] += p[p_semi2] + 0.01f * p[p_fine2]; c.range[2] += p[p_semi3] + 0.01f * p[p_fine3];
    c.key3 = pick(p_key3, 2) == 1;
    c.sync = pick(p_sync, 4); c.syncOn = c.sync > 0;
    c.fmLin = pick(p_fmmode, 2) == 1;
    c.fm = pc(p_fm) * pc(p_fm) * (c.fmLin ? 5.0f : 3.0f);
    c.noise = pc(p_noise) * pc(p_noise) * 1.1f;
    c.ncol = 1.0f - std::exp(-6.2832f * 60.0f * std::pow(300.0f, pc(p_ncolor)) / (2.0f * sr));
    c.ring = pc(p_ring) * std::sqrt(pc(p_ring)) * 1.6f; c.ringSel = pick(p_ringsrc, 3);
    const float d = pc(p_drive);
    c.drive = 0.22f * std::pow(26.0f, d);                        // quiet mixer .. three oscillators far past the rails
    c.mk = 0.55f * (1.13f + c.drive * (0.36f + 0.045f * c.drive)) / c.drive;      // measured: Drive changes colour, hardly loudness
    c.bias = pc(p_bias) * 0.55f;
    const float lo = pc(p_loop);
    c.loop = (pick(p_loopphase, 2) ? -1.0f : 1.0f) * lo * lo * 3.2f;
    c.loopLp = 1.0f - std::exp(-6.2832f * 250.0f * std::pow(40.0f, pc(p_looptone)) / (2.0f * sr));
    const float v = pc(p_vcadrive);
    c.vd = 0.35f * std::pow(9.0f, v); c.vmk = 1.0f / (0.72f * std::pow(c.vd, 0.8f) + 0.28f * c.vd);
    c.pwm = pc(p_pwm); c.pwmRate = p[p_pwmrate];
    c.circuit = pick(p_circuit, 4); c.couple = pick(p_couple, 3);
    c.lp = std::log2(std::max(16.0f, p[p_cutoff])); c.emph = pc(p_emph); c.bass = pc(p_bass);
    c.hp = std::log2(std::max(10.0f, p[p_hpf])); c.hpEmph = pc(p_hpemph); c.width = p[p_width];
    c.contour = pc(p_contour) * 7.0f; c.fkey = pc(p_fkey); c.hpEnv = pc(p_hpenv) * 7.0f; c.hpKey = pc(p_hpkey);
    c.velF = pc(p_velf); c.pressF = pc(p_pressf); c.velA = pc(p_vela); c.fmLp = pc(p_fmlp) * pc(p_fmlp) * 4.0f;
    c.wheelTo = pick(p_wheel, 4);
    c.multi = pick(p_trig, 2) == 1; c.repeat = pick(p_repeat, 2) == 1; c.glideLegato = pick(p_gmode, 2) == 1;
    c.fe = {tickStep(1.466f, p[p_fa], c.dt), tickStep(4.0f, p[p_fd], c.dt), pc(p_fs), tickStep(4.0f, p[p_fr], c.dt)};
    c.ae = {tickStep(1.466f, p[p_aa], c.dt), tickStep(4.0f, p[p_ad], c.dt), pc(p_as), tickStep(4.6f, p[p_ar], c.dt)};
    c.xa = tickStep(1.466f, p[p_xa], c.dt); c.xr = tickStep(4.0f, p[p_xr], c.dt);
    c.xPitch = p[p_xpitch]; c.xPitch2 = p[p_xpitch2];
    c.fDelay = p[p_fdelay] < 1.05f ? 0 : (int)(0.001f * p[p_fdelay] / c.dt + 0.5f); c.envKey = pc(p_envkey);
    static const double kLs[11] = {0, 16, 8, 4, 2, 1, 0.75, 0.5, 1.0 / 3.0, 0.25, 0.125};
    c.lfoBeats = kLs[pick(p_lsync, 11)];
    c.lfoInc = c.lfoBeats > 0 ? (float)(bpm / 60.0 / c.lfoBeats) * c.dt : p[p_lrate] * c.dt;
    c.lfoShape = pick(p_lshape, 5); c.lfoIn = p[p_ldelay] < 1.05f ? 1.0f : c.dt / (0.001f * p[p_ldelay]);
    c.lPitch = pc(p_lpitch); c.lLow = pc(p_llow) * 4.0f; c.lAmp = pc(p_lamp); c.lWheel = pc(p_lwheel);
    c.shSrc = pick(p_shsrc, 3); c.shClock = pick(p_shclock, 6);
    c.shBeat = c.shClock >= 3 ? (float)(bpm / 60.0) * c.dt * (c.shClock == 3 ? 1.0f : c.shClock == 4 ? 2.0f : 4.0f) : 0.0f;
    c.shLag = p[p_shlag] < 1.05f ? 1.0f : tickStep(1.0f, p[p_shlag], c.dt);
    c.shPan = pc(p_shpan); c.shPitch = p[p_shpitch]; c.shPitch2 = p[p_shpitch2]; c.shLow = pc(p_shlow) * 4.0f; c.shPw = pc(p_shpw) * 0.45f;
    static const int kC[4] = {p_c1src, p_c2src, p_c3src, p_c4src};
    c.fmOn = c.fm > 1e-5f || c.fmLp > 1e-5f; bool hpCable = false;
    for (int n = 0; n < 4; ++n)
    {
        c.cSrc[n] = pick(kC[n], kSources); c.cDst[n] = pick(kC[n] + 1, kTargets); c.cAmt[n] = pc(kC[n] + 2);
        const float lag = p[(size_t)kC[n] + 3];
        c.cLag[n] = lag < 1.05f ? 1.0f : tickStep(1.0f, lag, c.dt);
        const int s = c.cSrc[n], t = c.cDst[n];
        if (t == tP1 || t == tP2 || t == tP3) c.cAmt[n] *= std::fabs(c.cAmt[n]);
        c.cAudio[n] = lag < 1.05f && (s == sVco2 || s == sVco3 || s == sNoise) && (t == tP1 || t == tP2 || t == tP3 || t == tLow || t == tLevel);
        c.fmOn = c.fmOn || c.cAudio[n] || (s && t == tFm);
        hpCable = hpCable || (s && t == tHigh);
    }
    for (int r = 0; r < 8; ++r)
    {
        const float a = pc(p_att1 + r / 2);
        for (int t = 0; t < 8; ++t)
        {
            const bool in = p[(size_t)(p_pin00 + 8 * r + t)] > 0.5f && std::fabs(a) > 1e-4f;
            c.pin[r][t] = !in ? 0.0f : t < 2 ? a * a * a * (pinAudio(r, t) ? 1.0f : 0.5f) : a;       // pitch: fine near the middle, two octaves at the end
            c.fmOn = c.fmOn || (in && pinAudio(r, t));
            hpCable = hpCable || (in && t == 4);
        }
    }
    c.rDst[0] = pick(p_bdst, kRowTargets); c.rDst[1] = pick(p_cdst, kRowTargets); c.rAmt[0] = pc(p_bamt); c.rAmt[1] = pc(p_camt);
    for (int n = 0; n < 2; ++n)
    {
        const float lag = p[(size_t)(n ? p_clag : p_blag)];
        c.rLag[n] = lag < 1.05f ? 1.0f : tickStep(1.0f, lag, c.dt);
        if (std::fabs(c.rAmt[n]) > 1e-4f) { c.fmOn = c.fmOn || c.rDst[n] == tFm; hpCable = hpCable || c.rDst[n] == tHigh; }
    }
    c.fmOn = c.fmOn || c.wheelTo == 2;
    c.hpOn = c.couple > 0 || p[p_hpf] > 10.2f || hpCable || c.hpEnv > 0.01f || c.hpKey > 0.01f;
    c.glide = p[p_glide] < 1.05f ? 1.0f : tickStep(4.0f, p[p_glide], c.dt);      // an RC glide: fast first, then easing in
    c.slide = tickStep(4.0f, p[p_sslide], c.dt);
    c.drift = pc(p_drift); c.tune = 0.01f * p[p_tune] + 12.0f * p[p_octave]; c.spread = pc(p_spread); c.uni = pc(p_unidet);
}

// What the player is doing (standard MIDI): the same for all voices, but poly pressure is per note.
struct Hands { float bend = 0, wheel = 0, press = 0, poly[128] = {}; };

struct Contour { float v = 0; int st = 2; };      // 0 attack, 1 decay to sustain, 2 release

struct Voice
{
    bool active = false, gate = false, held = false, fresh = false, sliding = false;
    int note = 60, note2 = 60; float vel = 0.8f, velSm = 0.8f; uint32_t age = 0;
    float pitch[2] = {60, 60}, target[2] = {60, 60}, uniDet = 0, uniGain = 1, uniPan = 0;
    Contour f, a; float x = 0; bool xUp = false; int wait = 0;
    float lfoIn = 1, press = 0, sh = 0, shOut = 0, cab[4] = {0, 0, 0, 0};
    float swing[3] = {0, 0, 0};                      // which way a low, detuned oscillator is drifting against VCO 1
    float dTune[3] = {0, 0, 0}, walk[3] = {0, 0, 0}, walkTo[3] = {0, 0, 0}, dCut = 0, dTime = 0;
};

struct Ramp
{
    V cur = {0, 0, 0, 0}, step = {0, 0, 0, 0};
    float to[4] = {0, 0, 0, 0};
    void aim() { const V t = V{to[0], to[1], to[2], to[3]}; step = (t - cur) * splat(1.0f / kOs); }
    void land() { cur = V{to[0], to[1], to[2], to[3]}; }
    void snap(int lane) { cur[lane] = to[lane]; }
};

// ---------------------------------------------------------------------------------------------------------------------
// Four circuits at once: the sound path
// ---------------------------------------------------------------------------------------------------------------------
struct Quad
{
    V ph[3] = {{0.1f, 0.37f, 0.61f, 0.83f}, {0.45f, 0.72f, 0.05f, 0.29f}, {0.9f, 0.2f, 0.5f, 0.67f}};
    V out[3] = {}, late[3] = {};                     // last value of each oscillator; the sample held back for hard sync
    V s1 = {}, s2 = {}, s3 = {}, s4 = {}, h1 = {}, h2 = {}, h3 = {}, h4 = {}, red = {}, nz = {}, fbLp = {}, fbDc = {}, loopy = {};
    U4 rnd = {0x1234567u, 0x89ABCDEu, 0x3C6EF372u, 0xA54FF53Au};
    float inc[3][4] = {{0.001f, 0.001f, 0.001f, 0.001f}, {0.001f, 0.001f, 0.001f, 0.001f}, {0.001f, 0.001f, 0.001f, 0.001f}};
    Ramp pw[3], g, k, hg, hk, amp, panL, panR, loop, fm;
    float over = 0;                                  // the highest level the mixer saw, 1 = where it bends

    void clearLane(int n)
    {
        for (V* v : {&s1, &s2, &s3, &s4, &h1, &h2, &h3, &h4, &red, &fbLp, &fbDc, &loopy, &out[0], &out[1], &out[2], &late[0], &late[1], &late[2]}) (*v)[n] = 0.0f;
    }

    struct Mod { float p[3][3], low[3], lev[3]; };   // audio-rate cables: rows = targets, columns = VCO 2, VCO 3, noise

    // One oscillator. PolyBLEP: a parabola on each side of every jump. `quiet` = lanes whose jump is handled by sync.
    static inline V wave(V p, V ri, V w, float saw, float pul, float tri, float sn, I4 quiet)
    {
        const V one = splat(1.0f), zero = splat(0.0f);
        const V a0 = vmaxv(one - p * ri, zero), b0 = vmaxv(one + (p - one) * ri, zero);
        const V blep0 = (V)((I4)(b0 * b0 - a0 * a0) & ~quiet);
        V y = zero;
        if (saw != 0.0f) y += splat(saw) * (splat(2.0f) * p - one - blep0);
        if (pul != 0.0f)
        {
            V t1 = p - w;
            const I4 below = t1 < zero;
            const V level = vsel(below, -one, one);
            t1 += (V)(below & (I4)one);
            const V a1 = vmaxv(one - t1 * ri, zero), b1 = vmaxv(one + (t1 - one) * ri, zero);
            y += splat(pul) * (level - blep0 + b1 * b1 - a1 * a1 - (one - splat(2.0f) * w));
        }
        if (tri != 0.0f || sn != 0.0f)
        {
            const V t = one - splat(4.0f) * vabsv(p - splat(0.5f)), t2 = t * t;
            y += splat(tri) * t + splat(sn) * t * (splat(1.5706268f) + t2 * (splat(-0.6432292f) + t2 * splat(0.0727102f)));
        }
        return y;
    }
    // The size of the jump when an oscillator at phase p is thrown back to 0.
    static inline V jump(V p, V w, float saw, float pul, float tri, float sn)
    {
        const V one = splat(1.0f), t = one - splat(4.0f) * vabsv(p - splat(0.5f)), t2 = t * t;
        const V s = t * (splat(1.5706268f) + t2 * (splat(-0.6432292f) + t2 * splat(0.0727102f)));
        return splat(-2.0f * saw) * p - splat(pul) * vsel(p < w, splat(0.0f), splat(2.0f)) - splat(tri) * (one + t) - splat(sn) * (one + s);
    }

    template <bool FM, bool SYNC, bool HP>
    void render(const Ctl& c, const Mod& m, V* outL, V* outR)
    {
        const V one = splat(1.0f), two = splat(2.0f), zero = splat(0.0f);
        V vi[3], ri[3];
        for (int n = 0; n < 3; ++n) { vi[n] = V{inc[n][0], inc[n][1], inc[n][2], inc[n][3]}; ri[n] = rcp(vi[n]); }
        Ramp* all[] = {&pw[0], &pw[1], &pw[2], &g, &k, &hg, &hk, &amp, &panL, &panR, &loop, &fm};
        for (Ramp* r : all) r->aim();
        V w0 = pw[0].cur, w1 = pw[1].cur, w2 = pw[2].cur, vg = g.cur, vk = k.cur, vhg = hg.cur, vhk = hk.cur, va = amp.cur, pl = panL.cur, pr = panR.cur,
          vlo = loop.cur, vfm = fm.cur;
        V p0 = ph[0], p1 = ph[1], p2 = ph[2], o0 = out[0], o1 = out[1], o2 = out[2], q1 = late[1], q2 = late[2];
        V x1 = s1, x2 = s2, x3 = s3, x4 = s4, y1 = h1, y2 = h2, y3 = h3, y4 = h4, vred = red, vn = nz, vf = fbLp, vdc = fbDc, vloop = loopy, top = zero;
        U4 r = rnd;
        const V l0 = splat(c.lvl[0]), l1 = splat(c.lvl[1]), l2 = splat(c.lvl[2]), ln = splat(c.noise), lr = splat(c.ring), ncol = splat(c.ncol);
        const V nmk = splat(1.0f + 2.2f * (1.0f - std::min(1.0f, c.ncol * 1.5f)));
        const V dg = splat(c.drive), mk = splat(c.mk), bias = splat(c.bias), biasOut = clip(bias), flp = splat(c.loopLp), fhp = splat(1.0f - std::exp(-6.2832f * 25.0f / (2.0f * c.sr)));
        const V vd = splat(c.vd), vmk = splat(c.vmk), fmlp = splat(c.fmLp), bk = splat(0.45f * c.bass), bo = splat(0.16f * c.bass);
        const bool ladder = c.circuit < 2, two12 = c.circuit == 1, svf = c.circuit == 3, notch = c.couple == 2, lin = c.fmLin;
        const bool n1 = c.sync == 1 || c.sync == 3, n2 = c.sync >= 2;
        const I4 none = {0, 0, 0, 0};
        const V bend = splat(ladder ? 0.16f : 0.0f), dcap = splat(2.6f);

        for (int n = 0; n < kOs; ++n)
        {
            // --- noise: white, then a one-pole that takes it to pink and rumble
            r ^= r << 13; r ^= r >> 17; r ^= r << 5;
            const V white = (V)((r >> 9) | U4{0x40000000u, 0x40000000u, 0x40000000u, 0x40000000u}) - splat(3.0f);
            vred += (white - vred) * ncol;
            vn = vred * nmk;
            // --- pitch, bent at audio rate by VCO 3 and by cables
            V i0 = vi[0], i1 = vi[1], i2 = vi[2], r0 = ri[0], r1 = ri[1], r2 = ri[2], glow = vg, lev = one;
            if (FM)
            {
                V e0 = o1 * splat(m.p[0][0]) + o2 * splat(m.p[0][1]) + vn * splat(m.p[0][2]);
                V e1 = o1 * splat(m.p[1][0]) + o2 * splat(m.p[1][1]) + vn * splat(m.p[1][2]);
                const V e2 = o1 * splat(m.p[2][0]) + o2 * splat(m.p[2][1]) + vn * splat(m.p[2][2]);
                V f = one;
                if (lin) f = vmaxv(one + vfm * o2, zero);
                else { e0 += vfm * o2; e1 += vfm * o2; }
                const V mx = splat(0.45f), mn = splat(1e-7f);
                i0 = vmaxv(vminv(i0 * f * vexp2(e0), mx), mn); i1 = vmaxv(vminv(i1 * f * vexp2(e1), mx), mn); i2 = vmaxv(vminv(i2 * vexp2(e2), mx), mn);
                r0 = rcp(i0); r1 = rcp(i1); r2 = rcp(i2);
                glow = vminv(vg * vexp2(o2 * fmlp + o1 * splat(m.low[0]) + o2 * splat(m.low[1]) + vn * splat(m.low[2])), splat(1.6f));
                lev = vmaxv(one + o1 * splat(m.lev[0]) + o2 * splat(m.lev[1]) + vn * splat(m.lev[2]), zero);
            }
            // --- three oscillators
            p0 += i0;
            const I4 turn = p0 >= one;
            p0 -= (V)(turn & (I4)one);
            o0 = wave(p0, r0, w0, c.wSaw[0], c.wPul[0], c.wTri[0], c.wSin[0], none);
            if (SYNC)
            {
                const V d = vminv(p0 * r0, one), e = one - d;            // how long ago VCO 1 turned over, in samples
                auto osc = [&](V& p, V i, V rr, V w, V& held, V& o, int q, bool locked)
                {
                    const V was = p;
                    p += i; p -= (V)((p >= one) & (I4)one);
                    I4 hit = none; V step = zero;
                    if (locked)
                    {
                        V at = was + i * e; at -= (V)((at >= one) & (I4)one);
                        hit = turn;
                        step = (V)((I4)jump(at, w, c.wSaw[q], c.wPul[q], c.wTri[q], c.wSin[q]) & turn) * splat(0.5f);
                        p = vsel(turn, i * d, p);
                    }
                    const V now = wave(p, rr, w, c.wSaw[q], c.wPul[q], c.wTri[q], c.wSin[q], hit) - step * e * e;
                    o = held + step * d * d;
                    held = now;
                };
                osc(p1, i1, r1, w1, q1, o1, 1, n1);
                osc(p2, i2, r2, w2, q2, o2, 2, n2);
            }
            else
            {
                p1 += i1; p1 -= (V)((p1 >= one) & (I4)one);
                p2 += i2; p2 -= (V)((p2 >= one) & (I4)one);
                o1 = wave(p1, r1, w1, c.wSaw[1], c.wPul[1], c.wTri[1], c.wSin[1], none);
                o2 = wave(p2, r2, w2, c.wSaw[2], c.wPul[2], c.wTri[2], c.wSin[2], none);
            }
            const V rg = c.ringSel == 0 ? o0 * o1 : c.ringSel == 1 ? o0 * o2 : o1 * o2;
            // --- the mixer, and what comes back round the feedback loop
            const V x = (o0 * l0 + o1 * l1 + o2 * l2 + vn * ln + rg * lr + vloop * vlo) * dg;
            top = vmaxv(top, vabsv(x));
            const V mixed = (clip(x + bias) - biasOut) * mk;
            // --- high-pass: two state-variable stages, 24 dB an octave, the second one can ring
            V in = mixed, high = zero;
            if (HP)
            {
                const V ka = splat(1.8478f);
                V a = rcp(one + vhg * (vhg + ka)), v3 = in - y2, v1 = a * (y1 + vhg * v3), v2 = y2 + vhg * v1;
                y1 = two * v1 - y1; y2 = two * v2 - y2;
                const V half = in - ka * v1 - v2;
                a = rcp(one + vhg * (vhg + vhk)); v3 = half - y4; v1 = a * (y3 + vhg * v3); v2 = y4 + vhg * v1;
                y3 = two * v1 - y3; y4 = two * v2 - y4;
                high = half - vhk * v1 - v2;
                if (!notch) in = high;
            }
            // --- low-pass: four one-pole steps with the last one fed back, solved without a delay in the loop
            V y;
            if (svf)
            {
                const V kk = vmaxv(two - vk * splat(0.46f), splat(-0.06f)) + splat(0.22f) * vminv(x1 * x1, splat(4.0f));
                const V a = rcp(one + glow * (glow + kk)), v3 = in - x2, v1 = a * (x1 + glow * v3), v2 = x2 + glow * v1;
                x1 = two * v1 - x1; x2 = two * v2 - x2;
                x1 = vmaxv(vminv(x1, splat(4.0f)), splat(-4.0f));
                y = v2;
            }
            else
            {
                const V G = glow * rcp(one + glow), G2 = G * G, ig = one - G;
                const V S = ig * (x4 + G * (x3 + G * (x2 + G * x1)));
                V u;
                if (ladder) u = clip((in * (one + bk * vk) - vk * S) * rcp(one + vk * G2 * G2));
                else u = in * (one + splat(0.16f) * vk + bk * vk) - vk * clip((S + G2 * G2 * in) * rcp(one + vk * G2 * G2) * splat(2.0f)) * splat(0.5f);
                auto pole = [&](V a, V& s) { const V d = a - s, v = d * G * (one - bend * vminv(d * d, dcap)), o = v + s; s = o + v; return o; };
                const V t1 = pole(u, x1), t2 = pole(t1, x2), t3 = pole(t2, x3), t4 = pole(t3, x4);
                y = (two12 ? t2 : t4) * (one + bo * vk);
            }
            if (HP && notch) y += high;
            // --- VCA: bends when pushed, then the loudness contour
            y = clip(y * vd) * vmk * va * lev;
            vf += (y - vf) * flp;
            vdc += (vf - vdc) * fhp;
            vloop = clip(vf - vdc);
            outL[n] += y * pl; outR[n] += y * pr;
            w0 += pw[0].step; w1 += pw[1].step; w2 += pw[2].step; vg += g.step; vk += k.step; vhg += hg.step; vhk += hk.step;
            va += amp.step; pl += panL.step; pr += panR.step; vlo += loop.step; vfm += fm.step;
        }
        ph[0] = p0; ph[1] = p1; ph[2] = p2; out[0] = o0; out[1] = o1; out[2] = o2; late[1] = q1; late[2] = q2;
        s1 = x1; s2 = x2; s3 = x3; s4 = x4; h1 = y1; h2 = y2; h3 = y3; h4 = y4; red = vred; nz = vn; fbLp = vf; fbDc = vdc; loopy = vloop; rnd = r;
        for (Ramp* q : all) q->land();
        over = std::max(std::max(top[0], top[1]), std::max(top[2], top[3]));
    }

    void run(const Ctl& c, const Mod& m, V* L, V* R)
    {
        if (c.fmOn) { if (c.syncOn) { if (c.hpOn) render<true, true, true>(c, m, L, R); else render<true, true, false>(c, m, L, R); }
                      else { if (c.hpOn) render<true, false, true>(c, m, L, R); else render<true, false, false>(c, m, L, R); } }
        else { if (c.syncOn) { if (c.hpOn) render<false, true, true>(c, m, L, R); else render<false, true, false>(c, m, L, R); }
               else { if (c.hpOn) render<false, false, true>(c, m, L, R); else render<false, false, false>(c, m, L, R); } }
    }
};

// 2:1 decimator: a 47-tap half-band low-pass (every second tap is zero).
struct Decimator
{
    static constexpr int kHalf = 12;
    float c[kHalf], z[128], mid; int w = 0;
    Decimator()
    {
        double s = 0.5;
        for (int i = 0; i < kHalf; ++i)
        {
            const double n = 2 * i + 1, x = n / 24.0, pi = 3.14159265358979;
            c[i] = (float)(std::sin(0.5 * pi * n) / (pi * n) * (0.42 + 0.5 * std::cos(pi * x) + 0.08 * std::cos(2 * pi * x)));
            s += 2.0 * c[i];
        }
        for (float& v : c) v = (float)(v / s);
        mid = (float)(0.5 / s);
        clear();
    }
    void clear() { std::memset(z, 0, sizeof z); w = 0; }
    float push(float a, float b)
    {
        put(a); put(b);
        const float* p = z + ((w - 48) & 63);
        float y = mid * p[24];
        for (int i = 0; i < kHalf; ++i) y += c[i] * (p[24 - (2 * i + 1)] + p[24 + (2 * i + 1)]);
        return y;
    }
private:
    void put(float x) { z[w] = x; z[w + 64] = x; w = (w + 1) & 63; }
};

// ---------------------------------------------------------------------------------------------------------------------
class Engine
{
public:
    Voice v[kLanes];
    float row[2] = {0, 0};             // rows B and C of the sequencer, 0..1
    float over = 0;                    // mixer level for the overload lamp
    float lastLow = 9, lastHigh = 0, lastK = 0; int lead = 0;      // the newest circuit's filter, for the picture

    Engine() { build(); reset(); }

    void reset()
    {
        for (Voice& x : v)
        {
            const Voice n = x; x = Voice();
            for (int k = 0; k < 3; ++k) x.dTune[k] = n.dTune[k];
            x.dCut = n.dCut; x.dTime = n.dTime;
        }
        for (int i = 0; i < 2; ++i) { q_[i] = Quad(); q_[i].rnd = seed_[i]; }
        decL_.clear(); decR_.clear();
        next_ = 0; age_ = 0; lfoPh_ = 0; pwmPh_ = 0; shPh_ = 0; rnd_.seed(0x0EA57C0Au); heldN_ = 0; snap_ = true; row[0] = row[1] = rowSm_[0] = rowSm_[1] = 0;
        lastPitch_[0] = lastPitch_[1] = 60; seqTick_ = false; over = 0; lead = 0; std::memset(pinSm_, 0, sizeof pinSm_);
    }

    bool busy() const { for (const Voice& x : v) if (x.active) return true; return false; }
    void lockLfo(double ppq, const Ctl& c)        // a synced LFO follows the song: gently, so that no cycle is counted twice
    {
        if (c.lfoBeats <= 0) return;
        const double t = ppq / c.lfoBeats;
        float d = (float)(t - std::floor(t)) - lfoPh_;
        d -= std::floor(d + 0.5f);
        lfoPh_ = std::fabs(d) > 0.04f ? wrap01(lfoPh_ + d) : clampf(lfoPh_ + 0.1f * d, 0.0f, 0.99999f);
    }
    void seqStep() { seqTick_ = true; }

    // ----- keys ------------------------------------------------------------------------------------------------------
    void noteOn(int note, float vel, const Ctl& c)
    {
        ++age_;
        if (c.mode >= mPoly4)
        {
            const int i = assign(note, c.mode == mPoly4 ? 4 : 6);
            start(v[i], i, note, note, vel, c, true, false);
            v[i].uniDet = 0; v[i].uniGain = 1; v[i].uniPan = 0;
            lead = i;
            return;
        }
        for (int i = 0; i < heldN_; ++i) if (held_[i].note == note) { drop(i); break; }
        if (heldN_ == 16) drop(0);
        const bool legato = heldN_ > 0;
        held_[heldN_++] = {note, vel};
        solo(c, vel, !legato || c.multi, legato);
    }
    void noteOff(int note, bool pedal, const Ctl& c)
    {
        if (c.mode >= mPoly4) { for (Voice& x : v) if (x.active && x.gate && x.note == note) letGo(x, pedal); return; }
        for (int i = 0; i < heldN_; ++i) if (held_[i].note == note) { drop(i); break; }
        if (heldN_ > 0) { ++age_; solo(c, held_[heldN_ - 1].vel, false, true); }
        else for (Voice& x : v) if (x.active && x.gate) letGo(x, pedal);
    }
    // A slide: the sounding note moves to a new pitch without a new contour.
    bool slide(int from, int to)
    {
        bool did = false;
        for (int i = 0; i < heldN_; ++i) if (held_[i].note == from) held_[i].note = to;
        for (Voice& x : v)
        {
            if (!x.active || !x.gate) continue;
            if (x.note == from) { x.note = to; x.target[0] = (float)to; x.sliding = did = true; }
            if (x.note2 == from) { x.note2 = to; x.target[1] = (float)to; x.sliding = did = true; }
        }
        return did;
    }
    void pedalUp() { for (Voice& x : v) if (x.held) { x.held = false; release(x); } }
    void allOff() { heldN_ = 0; for (Voice& x : v) { x.gate = x.held = false; release(x); } }

    // ----- one tick of sound: kTick samples --------------------------------------------------------------------------
    void tick(const Ctl& now, const Hands& h, float* L, float* R)
    {
        follow(now);
        control(s_, h);
        V aL[kOs], aR[kOs];
        for (int n = 0; n < kOs; ++n) aL[n] = aR[n] = splat(0.0f);
        float o = 0;
        for (int g = 0; g < 2; ++g)
        {
            bool on = false;
            for (int i = 0; i < 4; ++i) on = on || v[4 * g + i].active;
            if (!on) continue;
            q_[g].run(s_, mod_, aL, aR);
            o = std::max(o, q_[g].over);
        }
        over = std::max(o, over * 0.985f);
        float l[kOs], r[kOs];
        for (int n = 0; n < kOs; ++n) { l[n] = sum4(aL[n]); r[n] = sum4(aR[n]); }
        for (int n = 0; n < kTick; ++n) { L[n] = decL_.push(l[2 * n], l[2 * n + 1]); R[n] = decR_.push(r[2 * n], r[2 * n + 1]); }
        for (Voice& x : v) if (x.active && x.a.st == 2 && x.a.v < 4e-5f) { x.active = x.held = false; }
    }

private:
    Ctl s_; bool snap_ = true;
    Quad q_[2]; U4 seed_[2]; Quad::Mod mod_{}; float pinSm_[8][8] = {};
    Decimator decL_, decR_;
    Rng rnd_;
    int next_ = 0; uint32_t age_ = 0;
    float lfoPh_ = 0, pwmPh_ = 0, shPh_ = 0, rowSm_[2] = {0, 0}, lastPitch_[2] = {60, 60};
    bool seqTick_ = false, bent_ = false;            // bent_: a pin or a cable bends pitch at audio rate
    struct Key { int note; float vel; } held_[16]; int heldN_ = 0;

    void build()          // trimmers and part tolerances: fixed, so a song sounds the same the next day
    {
        Rng r; r.seed(0x1964E57Cu);
        for (Voice& x : v) { for (float& t : x.dTune) t = 0.09f * r.bi(); x.dCut = 0.22f * r.bi(); x.dTime = 0.12f * r.bi(); }
        for (int k = 0; k < 3; ++k) { float m = 0; for (Voice& x : v) m += x.dTune[k] / kLanes; for (Voice& x : v) x.dTune[k] -= m; }
        for (int k = 0; k < 3; ++k) v[0].dTune[k] *= 0.3f;               // the mono circuit is the one that was tuned last
        for (U4& s : seed_) s = U4{r.next() | 1u, r.next() | 1u, r.next() | 1u, r.next() | 1u};
    }
    void drop(int i) { for (int j = i + 1; j < heldN_; ++j) held_[j - 1] = held_[j]; --heldN_; }

    int assign(int note, int limit)
    {
        for (int i = 0; i < limit; ++i) if (v[i].active && v[i].note == note) return i;
        for (int k = 0; k < limit; ++k) { const int i = (next_ + k) % limit; if (!v[i].active) { next_ = i + 1; return i; } }
        int best = -1; float q = 1e9f;
        for (int i = 0; i < limit; ++i) if (!v[i].gate && !v[i].held && v[i].a.v < q) { q = v[i].a.v; best = i; }
        if (best < 0) { uint32_t o = 0xFFFFFFFFu; for (int i = 0; i < limit; ++i) if (v[i].age < o) { o = v[i].age; best = i; } }
        next_ = best + 1;
        return best;
    }

    void solo(const Ctl& c, float vel, bool strike, bool legato)
    {
        int lo = held_[0].note, hi = lo;
        for (int i = 1; i < heldN_; ++i) { lo = std::min(lo, held_[i].note); hi = std::max(hi, held_[i].note); }
        int a = c.prio == 1 ? lo : c.prio == 2 ? hi : held_[heldN_ - 1].note, b = a;
        if (c.mode == mDuo) { a = lo; b = hi; }
        const int n = c.mode == mStack8 ? 8 : c.mode == mStack4 ? 4 : 1;
        static const float det[8] = {-0.18f, 0.55f, -1.0f, 0.86f, -0.62f, 0.22f, 1.0f, -0.42f}, pan[8] = {-0.1f, 0.5f, -0.9f, 0.8f, -0.55f, 0.15f, 1.0f, -0.85f};
        for (int i = 0; i < n; ++i)
        {
            start(v[i], i, a, b, vel, c, strike, legato);
            v[i].uniDet = n == 1 ? 0.0f : det[i] * c.uni * 0.45f; v[i].uniGain = n == 1 ? 1.0f : n == 4 ? 0.56f : 0.41f; v[i].uniPan = n == 1 ? 0.0f : pan[i];
        }
        lead = 0;
    }

    // Two oscillators on one note, half a cycle apart, lose the fundamental, and a low note beats so slowly that it stays lost.
    // So a note out of silence starts with VCO 2 and 3 in step with VCO 1 ...
    void line(Voice& x, int lane, const Ctl& c)
    {
        Quad& q = q_[lane / 4];
        const int n = lane & 3;
        if (c.mode < mStack4) q.ph[0][n] = wrap01(c.zero[0]);            // a solo voice: every note the same attack
        const float turn = wrap01(q.ph[0][n] - c.zero[0]);
        for (int k = 1; k < 3; ++k)
        {
            x.swing[k] = 0.0f;
            const bool locked = k == 1 ? (c.sync == 1 || c.sync == 3) : c.sync >= 2;
            if (locked || (k == 2 && (!c.key3 || c.range[2] < -48.0f))) continue;
            q.ph[k][n] = wrap01(c.zero[k] + fexp2(std::floor((c.range[k] - c.range[0]) * (1.0f / 12.0f) + 0.5f)) * turn);
        }
    }
    // ... and below 200 Hz a detuned unison or octave swings to and fro within a fifth of a cycle instead of drifting right round:
    // the upper harmonics still beat, the lowest one stays.
    void hold(Voice& x, Quad& q, int n, const Ctl& c) const
    {
        const float i0 = q.inc[0][n];
        if (bent_ || std::fabs(q.fm.to[n]) > 1e-5f || c.syncOn || i0 * 2.0f * c.sr > 200.0f) return;
        for (int k = 1; k < 3; ++k)
        {
            float ratio = 0.25f;
            while (ratio < 4.0f && q.inc[k][n] > 1.4f * ratio * i0) ratio *= 2.0f;
            const float even = ratio * i0, apart = q.inc[k][n] - even;
            if (std::fabs(apart) > 0.0095f * even) { x.swing[k] = 0.0f; continue; }          // 16 cents: wider is meant to beat
            const float unit = std::min(ratio, 1.0f);                    // an octave down fits in two places, two octaves in four
            float e = (q.ph[k][n] - c.zero[k] - ratio * (q.ph[0][n] - c.zero[0])) / unit;
            e -= std::floor(e + 0.5f);
            if (x.swing[k] == 0.0f) x.swing[k] = apart < 0.0f ? -1.0f : 1.0f;
            if (e > 0.18f) x.swing[k] = -1.0f; else if (e < -0.18f) x.swing[k] = 1.0f;
            const float pace = std::fabs(e) > 0.25f ? std::max(std::fabs(apart), 0.0095f * even) : std::fabs(apart);
            q.inc[k][n] = even + x.swing[k] * pace;
        }
    }

    void start(Voice& x, int lane, int note, int note2, float vel, const Ctl& c, bool strike, bool legato)
    {
        const bool was = x.active;
        x.note = note; x.note2 = note2; x.target[0] = (float)note; x.target[1] = (float)note2; x.sliding = false;
        const bool glides = c.glide < 1.0f && (!c.glideLegato || legato);
        for (int k = 0; k < 2; ++k) { if (!glides) x.pitch[k] = x.target[k]; else if (!was) x.pitch[k] = lastPitch_[k]; }
        lastPitch_[0] = (float)note; lastPitch_[1] = (float)note2;
        x.age = age_; x.gate = true; x.held = false;
        if (!strike && was) return;
        x.vel = vel;
        fire(x, c);
        x.lfoIn = c.lfoIn >= 1.0f ? 1.0f : 0.0f;
        if (c.shClock == 1) x.sh = sample(x, lane, c);
        if (!was)
        {
            x.active = x.fresh = true; x.velSm = vel; x.f.v = x.a.v = x.x = 0; x.shOut = x.sh;
            for (float& f : x.cab) f = 0;
            q_[lane / 4].clearLane(lane & 3);
            line(x, lane, c);
        }
    }
    static void fire(Voice& x, const Ctl& c) { x.wait = c.fDelay; if (x.wait == 0) x.f.st = 0; x.a.st = 0; x.xUp = true; }
    static void release(Voice& x) { x.f.st = x.a.st = 2; x.wait = 0; }
    static void letGo(Voice& x, bool pedal) { x.gate = false; if (pedal) x.held = true; else release(x); }

    float sample(Voice&, int lane, const Ctl& c)
    {
        if (c.shSrc == 1) return clampf(q_[lane / 4].out[2][lane & 3], -1.0f, 1.0f);
        if (c.shSrc == 2) return lfoAt(c.lfoShape);
        return rnd_.bi();
    }
    float lfoAt(int shape) const
    {
        switch (shape)
        {
            case 0: return 1.0f - 4.0f * std::fabs(wrap01(lfoPh_ + 0.25f) - 0.5f);
            case 1: return fsin1(lfoPh_);
            case 2: return 2.0f * lfoPh_ - 1.0f;
            case 3: return 1.0f - 2.0f * lfoPh_;
            default: return lfoPh_ < 0.5f ? 1.0f : -1.0f;
        }
    }

    // A turned knob arrives in steps, once a block. The audible ones glide over about 8 ms.
    void follow(const Ctl& c)
    {
        const bool b = busy();
        const Ctl old = s_;
        s_ = c;
        if (snap_ || !b) { snap_ = false; return; }
        const float k = std::min(1.0f, c.dt / 0.008f);
        auto g = [k](float& to, float from) { to = from + (to - from) * k; };
        static constexpr float Ctl::* kC[] = {&Ctl::noise, &Ctl::ring, &Ctl::fm, &Ctl::drive, &Ctl::mk, &Ctl::bias, &Ctl::loop, &Ctl::vd, &Ctl::vmk, &Ctl::pwm, &Ctl::lp,
            &Ctl::emph, &Ctl::bass, &Ctl::hp, &Ctl::hpEmph, &Ctl::width, &Ctl::contour, &Ctl::fkey, &Ctl::hpEnv, &Ctl::hpKey, &Ctl::fmLp, &Ctl::lPitch, &Ctl::lLow,
            &Ctl::lAmp, &Ctl::tune, &Ctl::spread, &Ctl::shLow, &Ctl::shPitch, &Ctl::shPitch2, &Ctl::xPitch, &Ctl::xPitch2, &Ctl::drift};
        for (auto m : kC) g(s_.*m, old.*m);
        for (int n = 0; n < 3; ++n) { g(s_.lvl[n], old.lvl[n]); g(s_.pw[n], old.pw[n]); g(s_.wSaw[n], old.wSaw[n]); g(s_.wPul[n], old.wPul[n]); g(s_.wTri[n], old.wTri[n]); g(s_.wSin[n], old.wSin[n]); }
        for (int n = 0; n < 4; ++n) g(s_.cAmt[n], old.cAmt[n]);
        s_.hpOn = s_.hpOn || s_.hp > 3.35f;                    // keep the high-pass in until it has really opened
    }

    static float adsr(Contour& e, const Env& c, float tm)
    {
        if (e.st == 0) { e.v += (1.3f - e.v) * std::min(1.0f, c.a * tm); if (e.v >= 1.0f) { e.v = 1.0f; e.st = 1; } }
        else if (e.st == 1) e.v += (c.s - e.v) * std::min(1.0f, c.d * tm);
        else e.v -= e.v * std::min(1.0f, c.r * tm);
        return e.v;
    }

    void control(const Ctl& c, const Hands& h)
    {
        lfoPh_ += c.lfoInc;
        const bool cycle = lfoPh_ >= 1.0f;
        lfoPh_ = wrap01(lfoPh_);
        const float lfo = lfoAt(c.lfoShape);
        pwmPh_ = wrap01(pwmPh_ + c.pwmRate * c.dt);
        const float pwmT = 1.0f - 4.0f * std::fabs(pwmPh_ - 0.5f);
        bool clock = false;
        if (c.shClock == 0) clock = cycle; else if (c.shClock == 2) clock = seqTick_;
        else if (c.shClock >= 3) { shPh_ += c.shBeat; if (shPh_ >= 1.0f) { shPh_ -= 1.0f; clock = true; } }
        seqTick_ = false;
        for (int n = 0; n < 2; ++n) rowSm_[n] += (row[n] - rowSm_[n]) * c.rLag[n];
        // Audio-rate cables: the weights are the same for every circuit.
        std::memset(&mod_, 0, sizeof mod_);
        for (int n = 0; n < 4; ++n)
        {
            if (!c.cAudio[n]) continue;
            const int s = c.cSrc[n] - sVco2, t = c.cDst[n];
            if (t <= tP3) mod_.p[t - tP1][s] += c.cAmt[n] * 4.0f;
            else if (t == tLow) mod_.low[s] += c.cAmt[n] * 6.0f;
            else mod_.lev[s] += c.cAmt[n];
        }
        // The patchbay. A pin fades in and out over a few ms, so plugging one while a note sounds does not click.
        struct Pin { int col; float w; } pin[8][8]; int pins[8] = {};
        const float pinStep = std::min(1.0f, c.dt / 0.006f);
        for (int r = 0; r < 8; ++r)
            for (int k = 0; k < 8; ++k)
            {
                float& w = pinSm_[r][k];
                w += (c.pin[r][k] - w) * pinStep;
                if (std::fabs(w) < 1e-5f) { w = 0.0f; continue; }
                if (!pinAudio(r, k)) { pin[r][pins[r]++] = {k, w}; continue; }
                const int s = kPinRow[r] - sVco2;
                if (k == 3) mod_.low[s] += w * 6.0f;
                else if (k == 6) mod_.lev[s] += w;
                else
                {
                    if (k == 0) { mod_.p[0][s] += w * 4.0f; if (r != 4) mod_.p[2][s] += w * 4.0f; }        // VCO 3 does not bend itself
                    mod_.p[1][s] += w * 4.0f;
                }
            }
        bent_ = false;
        for (const auto& to : mod_.p) for (float a : to) bent_ = bent_ || a != 0.0f;
        const float sm = std::min(1.0f, c.dt / 0.012f), walkSm = c.dt / 1.6f, hz2inc = 0.5f / c.sr, w = 3.14159265f / (2.0f * c.sr);
        const float shared = rnd_.bi();
        static const float kPan[6] = {-0.9f, 0.9f, 0.4f, -0.4f, -0.65f, 0.65f};

        for (int i = 0; i < kLanes; ++i)
        {
            Voice& x = v[i];
            Quad& q = q_[i / 4];
            const int n = i & 3;
            if (!x.active) { q.amp.to[n] = 0.0f; q.loop.to[n] = 0.0f; continue; }
            if (clock) x.sh = c.shSrc == 0 ? shared : sample(x, i, c);
            x.shOut += (x.sh - x.shOut) * c.shLag;
            if (cycle && c.repeat && x.gate) fire(x, c);
            const float gl = x.sliding ? c.slide : c.glide;
            for (int k = 0; k < 2; ++k) x.pitch[k] += (x.target[k] - x.pitch[k]) * gl;
            x.velSm += (x.vel - x.velSm) * sm;
            x.press += (std::max(h.press, h.poly[x.note & 127]) - x.press) * sm;
            x.lfoIn = std::min(1.0f, x.lfoIn + (c.lfoIn >= 1.0f ? 1.0f : c.lfoIn));
            // --- contours
            const float tm = clampf(fexp2(c.envKey * (x.pitch[0] - 60.0f) * (1.0f / 18.0f)) * (1.0f + x.dTime * c.drift), 0.1f, 10.0f);
            if (x.wait > 0 && --x.wait == 0 && (x.gate || x.held)) x.f.st = 0;
            const float fe = adsr(x.f, c.fe, tm), ae = adsr(x.a, c.ae, tm);
            if (x.xUp) { x.x += (1.3f - x.x) * std::min(1.0f, c.xa * tm); if (x.x >= 1.0f) { x.x = 1.0f; x.xUp = false; } } else x.x -= x.x * std::min(1.0f, c.xr * tm);
            // --- everything a cable or a row can move
            float t[kRowTargets] = {};
            auto source = [&](int which)
            {
                switch (which)
                {
                    case sFilt: return fe;
                    case sAr: return x.x;
                    case sLfo: return lfo * x.lfoIn;
                    case sSh: return x.shOut;
                    case sVco2: return (float)q.out[1][n];
                    case sVco3: return (float)q.out[2][n];
                    case sNoise: return clampf(q.nz[n], -1.0f, 1.0f);
                    case sKeys: return (x.pitch[0] - 60.0f) * (1.0f / 72.0f);
                    case sVel: return x.velSm;
                    case sPress: return x.press;
                    default: return h.wheel;
                }
            };
            for (int r = 0; r < 8; ++r)
            {
                if (!pins[r]) continue;
                const float s = source(kPinRow[r]);
                for (int k = 0; k < pins[r]; ++k)
                {
                    const float y = s * pin[r][k].w;
                    t[kPinCol[pin[r][k].col]] += y;
                    if (pin[r][k].col == 0) { t[tP2] += y; t[tP3] += y; }
                }
            }
            for (int k = 0; k < 4; ++k)
            {
                if (!c.cSrc[k] || !c.cDst[k] || c.cAudio[k]) continue;
                const float s = source(c.cSrc[k]);
                x.cab[k] += (s - x.cab[k]) * (x.fresh ? 1.0f : c.cLag[k]);
                t[c.cDst[k]] += x.cab[k] * c.cAmt[k];
            }
            for (int k = 0; k < 2; ++k)
            {
                const int d = c.rDst[k];
                const float a = d == tP1 || d == tP2 || d == tP3 ? c.rAmt[k] * std::fabs(c.rAmt[k]) : c.rAmt[k];
                t[d] += d == tAccent || d == tPan ? (2.0f * rowSm_[k] - 1.0f) * a : rowSm_[k] * a;
            }
            // --- pitch
            const float wl = c.wheelTo == 0 ? c.lWheel * h.wheel : 0.0f, vib = c.lPitch + wl;
            const float all = c.tune + h.bend + x.uniDet + lfo * x.lfoIn * 12.0f * vib * vib * vib + x.x * c.xPitch + x.shOut * c.shPitch;
            const float each[3] = {48.0f * t[tP1], 48.0f * t[tP2] + x.x * c.xPitch2 + x.shOut * c.shPitch2, 48.0f * t[tP3]};
            for (int k = 0; k < 3; ++k)
            {
                if (rnd_.next() < 4000000u) x.walkTo[k] = 0.07f * rnd_.bi();
                x.walk[k] += (x.walkTo[k] - x.walk[k]) * walkSm;
                float key = k == 1 ? x.pitch[1] : x.pitch[0];
                if (k == 2 && !c.key3) key = 60.0f;
                const float semi = key + c.range[k] + (k == 2 && !c.key3 ? c.tune : all) + each[k] + (x.dTune[k] + x.walk[k]) * c.drift;
                q.inc[k][n] = clampf(440.0f * fexp2((semi - 69.0f) * (1.0f / 12.0f)) * hz2inc, 1e-7f, 0.24f);
                q.pw[k].to[n] = clampf(c.pw[k] + 0.44f * c.pwm * pwmT + 0.45f * t[tWidth] + x.shOut * c.shPw, 0.03f, 0.97f);
            }
            hold(x, q, n, c);
            // --- filters, in octaves
            const float kt = (x.pitch[0] - 60.0f) * (1.0f / 12.0f), pr = x.press;
            float lp = c.lp + c.contour * fe + c.fkey * kt + c.velF * 5.0f * (x.velSm - 0.787f) + c.pressF * 4.0f * pr + c.lLow * lfo * x.lfoIn + c.shLow * x.shOut
                       + 6.0f * t[tLow] + x.dCut * c.drift + (c.wheelTo == 1 ? 4.0f * h.wheel : 0.0f);
            float hp = c.hp + c.hpEnv * fe + c.hpKey * kt + 6.0f * t[tHigh];
            if (c.couple == 1) hp = lp - c.width;
            else if (c.couple == 2) { hp = lp + 0.5f * c.width; lp -= 0.5f * c.width; }
            lp = clampf(lp, 3.0f, 14.3f); hp = clampf(hp, 3.0f, 14.2f);
            q.hg.to[n] = ftan(std::min(fexp2(hp) * w, 0.75f));
            const float em = clampf(c.emph + t[tEmph], 0.0f, 1.0f);
            q.k.to[n] = 4.75f * em;                                  // sings by itself from about 85 %
            float tuned = lp;
            if (c.circuit < 2) { const float e4 = em * em * em * em; tuned += 0.048f * e4 * e4 * e4; }      // a bending ladder rings flat: trimmed out
            q.g.to[n] = ftan(std::min(fexp2(tuned) * w, 0.76f));
            q.hk.to[n] = 0.7654f * (1.0f - c.hpEmph) + 0.09f * c.hpEmph;
            q.loop.to[n] = c.loop + 3.2f * t[tLoop] + (c.wheelTo == 3 ? 1.6f * h.wheel * (c.loop < 0 ? -1.0f : 1.0f) : 0.0f);
            q.fm.to[n] = c.fm + 3.0f * t[tFm] + (c.wheelTo == 2 ? 1.5f * h.wheel * h.wheel : 0.0f);
            if (i == lead) { lastLow = lp; lastHigh = c.hpOn ? hp : 0.0f; lastK = q.k.to[n]; }
            // --- loudness and place
            const float vl = clampf(x.velSm * (1.0f + t[tAccent]), 0.0f, 1.3f);
            const float amp = ae * (1.0f - c.velA * (1.0f - vl * std::sqrt(vl))) * (1.0f - 0.5f * c.lAmp * (1.0f - lfo * x.lfoIn)) * clampf(1.0f + t[tLevel], 0.0f, 2.5f) * x.uniGain;
            q.amp.to[n] = std::max(0.0f, amp);
            const float wide = clampf((x.pitch[0] - 34.0f) * (1.0f / 22.0f), 0.15f, 1.0f);           // bass stays in the middle
            const float pan = clampf((c.mode >= mPoly4 ? kPan[i % 6] * c.spread * 0.8f : x.uniPan * c.spread) * wide + t[tPan] + x.shOut * c.shPan, -1.0f, 1.0f);
            q.panL.to[n] = fsin1(0.125f * (1.0f - pan)); q.panR.to[n] = fsin1(0.125f * (1.0f + pan));
            if (x.fresh)
            {
                for (Ramp* r : {&q.pw[0], &q.pw[1], &q.pw[2], &q.g, &q.k, &q.hg, &q.hk, &q.loop, &q.fm, &q.panL, &q.panR}) r->snap(n);
                q.amp.cur[n] = 0.0f;
                x.fresh = false;
            }
        }
    }
};

} // namespace ld
