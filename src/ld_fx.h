// ld_fx.h - the modules after the voices: fixed filter bank -> frequency shifter -> tape echo -> spring tank -> output.
//
// SPDX-License-Identifier: MIT
//
// Each one sleeps while its mix is at zero and its tail has died away. Design notes: docs/DESIGN.md.
#pragma once
#include "ld_engine.h"

#include <vector>

namespace ld {

struct FxCtl
{
    V bg[4] = {}, ba[4] = {}, bh[4] = {}, blow = {0, 0, 0, 0}, bhigh = {0, 0, 0, 0}; float bmix = 0, bspread = 0;      // bank: gains and coefficients
    float smix = 0, shz = 3, sfb = 0; int sdir = 2;
    float emix = 0, etime = 20000, efb = 0, elp = 0.3f;
    float rmix = 0, rg = 0.7f, rlp = 0.4f, ra = 0.6f, rlen[4] = {1500, 1700, 2000, 2300};
    float vol = 0.5f;
};

inline void deriveFx(const Patch& p, FxCtl& f, float sr, float bpm)
{
    auto pc = [&](int i) { return p[(size_t)i] * 0.01f; };
    auto pick = [&](int i, int n) { return std::min(n - 1, std::max(0, (int)std::floor(p[(size_t)i] + 0.5f))); };
    f.bmix = pc(p_bmix); f.bspread = pc(p_bspread);
    for (int b = 0; b < 16; ++b)
    {
        const bool real = b < kBands;
        const float hz = real ? std::min(kBandHz[b] * (b == 0 ? 1.18f : b == 13 ? 0.86f : 1.0f), 0.42f * sr) : 1000.0f;
        const float q = b == 0 || b == 13 ? 0.80f : 2.45f;
        const float g = std::tan(3.14159265f * hz / sr), k = 1.0f / q, a = 1.0f / (1.0f + g * (g + k));
        const float v = real ? p[(size_t)(p_fb0 + b)] * (1.0f / 70.0f) : 0.0f;
        f.bg[b / 4][b & 3] = g; f.ba[b / 4][b & 3] = a;
        // Bands side by side add up in phase; the low-pass and the high-pass at the ends only do so upside down.
        f.bh[b / 4][b & 3] = v * v * (b == 0 || b == 13 ? -0.50f : k * 0.61f);
    }
    f.smix = pc(p_fsmix); f.shz = p[p_fshz] / sr; f.sdir = pick(p_fsdir, 3); f.sfb = pc(p_fsfb);
    static const float beats[7] = {0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
    f.emix = pc(p_emix); f.efb = pc(p_efb);
    f.etime = clampf(beats[pick(p_etime, 7)] * 60.0f / bpm * sr, 200.0f, 260000.0f);
    f.elp = 1.0f - std::exp(-6.2832f * 900.0f * std::pow(11.0f, pc(p_etone)) / sr);
    f.rmix = 1.5f * pc(p_smix) * pc(p_smix) + 0.35f * pc(p_smix);
    const float t60 = 0.7f * std::pow(9.0f, pc(p_sdecay)), ten = pc(p_stension);
    static const float kMs[4] = {41.0f, 47.3f, 53.9f, 60.7f};
    for (int s = 0; s < 4; ++s) f.rlen[s] = kMs[s] * std::pow(0.42f, ten - 0.45f) * 0.001f * sr;
    f.rg = std::min(0.95f, std::pow(10.0f, -3.0f * (f.rlen[1] / sr + 0.004f) / t60));
    f.ra = 0.74f - 0.34f * ten;                                      // a slack spring smears more: slower, deeper chirp
    f.rlp = 1.0f - std::exp(-6.2832f * 1100.0f * std::pow(7.0f, pc(p_stone)) / sr);
    f.vol = 1.5f * std::pow(10.0f, p[p_volume] / 20.0f);
}

class Fx
{
public:
    Fx() : el_(kEchoN, 0.0f), er_(kEchoN, 0.0f), chain_(kStages * 8, V{0, 0, 0, 0}), loop_(kLoopN, V{0, 0, 0, 0}) {}

    void clear(float sr)          // only for a reset (resume, project load, program pick)
    {
        sr_ = sr;
        std::fill(el_.begin(), el_.end(), 0.0f); std::fill(er_.begin(), er_.end(), 0.0f);
        std::fill(chain_.begin(), chain_.end(), V{0, 0, 0, 0}); std::fill(loop_.begin(), loop_.end(), V{0, 0, 0, 0});
        for (int c = 0; c < 2; ++c)
        {
            for (int b = 0; b < 4; ++b) b1_[c][b] = b2_[c][b] = splat(0.0f);
            for (int s = 0; s < 8; ++s) for (int k = 0; k < 4; ++k) h_[c][s][k] = 0.0f;
            hd_[c] = back_[c] = bdc_[c] = elp_[c] = ehp_[c] = dcx_[c] = dcy_[c] = rhp_[c] = 0.0f;
        }
        ew_ = cw_ = lw_ = 0; et_ = 0; wow_ = 0; ph_ = 0; damp_ = low_ = splat(0.0f); first_ = true; echoOn_ = ringOn_ = false; echoIn_ = ringIn_ = 0;
    }

    void process(float* L, float* R, int n, const FxCtl& f)
    {
        if (first_) { cur_ = f; et_ = f.etime; first_ = false; }
        bank(L, R, n, f);
        shifter(L, R, n, f);
        echo(L, R, n, f);
        spring(L, R, n, f);
        const float dv = (f.vol - cur_.vol) * std::min(1.0f, (float)n / (0.012f * sr_)) / (float)n, dc = 1.0f - 25.0f / sr_;
        for (int i = 0; i < n; ++i)
        {
            cur_.vol += dv;
            L[i] = knee(dcBlock(L[i], 0, dc) * cur_.vol); R[i] = knee(dcBlock(R[i], 1, dc) * cur_.vol);
        }
    }

private:
    static constexpr int kEchoN = 262144, kStages = 34, kStretch = 4, kLoopN = 8192;
    std::vector<float> el_, er_;
    std::vector<V> chain_, loop_;
    FxCtl cur_; bool first_ = true, echoOn_ = false, ringOn_ = false;
    float sr_ = 44100.0f, echoIn_ = 0, ringIn_ = 0;
    V b1_[2][4], b2_[2][4], damp_, low_;
    float h_[2][8][4] = {}, hd_[2] = {}, back_[2] = {}, bdc_[2] = {}, ph_ = 0;
    int ew_ = 0, cw_ = 0, lw_ = 0;
    float et_ = 0, elp_[2] = {}, ehp_[2] = {}, wow_ = 0, dcx_[2] = {}, dcy_[2] = {}, rhp_[2] = {};

    float dcBlock(float x, int c, float r) { const float y = x - dcx_[c] + r * dcy_[c]; dcx_[c] = x; dcy_[c] = y; return y; }
    static float knee(float x)          // nothing below -3 dBFS, a safety bend above
    {
        const float a = std::fabs(x);
        if (a <= 0.7f) return x;
        const float o = (a - 0.7f) * (1.0f / 0.28f), y = 0.7f + 0.28f * o / (1.0f + o);
        return x < 0 ? -y : y;
    }
    static float read(const std::vector<float>& b, int mask, int base, float d)
    {
        const int i = (int)d; const float fr = d - (float)i;
        const float a = b[(size_t)((base - i) & mask)], c = b[(size_t)((base - i - 1) & mask)];
        return a + (c - a) * fr;
    }

    // Fourteen fixed filters: a low-pass, twelve half-octave bands, a high-pass. Spread sends every other one to each side.
    void bank(float* L, float* R, int n, const FxCtl& f)
    {
        if (f.bmix < 1e-4f && cur_.bmix < 1e-4f) { cur_.bmix = 0; for (int b = 0; b < 4; ++b) cur_.bh[b] = f.bh[b]; return; }
        const float k = std::min(1.0f, (float)n / (0.012f * sr_)), dm = (f.bmix - cur_.bmix) * k / (float)n;
        cur_.bspread += (f.bspread - cur_.bspread) * k;
        V dg[4], g[4];
        for (int b = 0; b < 4; ++b) { g[b] = cur_.bh[b]; dg[b] = (f.bh[b] - g[b]) * splat(k / (float)n); }
        const float s = cur_.bspread;
        const V left = {1.0f + s, 1.0f - s, 1.0f + s, 1.0f - s}, right = {1.0f - s, 1.0f + s, 1.0f - s, 1.0f + s};
        const V two = splat(2.0f);
        for (int i = 0; i < n; ++i)
        {
            const float in[2] = {L[i], R[i]};
            float out[2];
            for (int b = 0; b < 4; ++b) g[b] += dg[b];
            for (int c = 0; c < 2; ++c)
            {
                const V x = splat(in[c]);
                V sum = splat(0.0f);
                for (int b = 0; b < 4; ++b)
                {
                    const V v3 = x - b2_[c][b], v1 = f.ba[b] * (b1_[c][b] + f.bg[b] * v3), v2 = b2_[c][b] + f.bg[b] * v1;
                    b1_[c][b] = two * v1 - b1_[c][b]; b2_[c][b] = two * v2 - b2_[c][b];
                    V y = v1;
                    if (b == 0) y[0] = v2[0];
                    else if (b == 3) y[1] = in[c] - 1.25f * v1[1] - v2[1];
                    sum += y * g[b];
                }
                sum = sum * (c ? right : left);
                out[c] = sum4(sum);
            }
            cur_.bmix += dm;
            L[i] += (out[0] - L[i]) * cur_.bmix; R[i] += (out[1] - R[i]) * cur_.bmix;
        }
        for (int b = 0; b < 4; ++b) cur_.bh[b] = g[b];
    }

    // Single-sideband shifter: every partial moves by the same number of hertz, so harmony turns into bells and barber poles.
    void shifter(float* L, float* R, int n, const FxCtl& f)
    {
        if (f.smix < 1e-4f && cur_.smix < 1e-4f) { cur_.smix = 0; return; }
        static const float kA[2][4] = {{0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f}, {0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f}};
        const float k = std::min(1.0f, (float)n / (0.012f * sr_)), dm = (f.smix - cur_.smix) * k / (float)n, dc = 1.0f - std::exp(-6.2832f * 30.0f / sr_);
        cur_.sfb += (f.sfb - cur_.sfb) * k;
        for (int i = 0; i < n; ++i)
        {
            ph_ += f.shz; if (ph_ >= 1.0f) ph_ -= 1.0f;
            const float s = fsin1(ph_), c = fsin1(ph_ + 0.25f);
            float* io[2] = {&L[i], &R[i]};
            cur_.smix += dm;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float x = *io[ch] + clip1(back_[ch]) * cur_.sfb;
                float a = x, b = x;
                for (int j = 0; j < 4; ++j)
                {
                    float* z = h_[ch][j];
                    const float q = kA[0][j] * kA[0][j], y = q * (a + z[3]) - z[1];
                    z[1] = z[0]; z[0] = a; z[3] = z[2]; z[2] = y; a = y;
                    z = h_[ch][4 + j];
                    const float q2 = kA[1][j] * kA[1][j], y2 = q2 * (b + z[3]) - z[1];
                    z[1] = z[0]; z[0] = b; z[3] = z[2]; z[2] = y2; b = y2;
                }
                const float re = hd_[ch]; hd_[ch] = a;                     // the first path runs one sample behind
                const float up = f.sdir == 0 || (f.sdir == 2 && ch == 0) ? 1.0f : -1.0f;
                const float y = re * c + up * b * s;
                bdc_[ch] += (y - bdc_[ch]) * dc;
                back_[ch] = y - bdc_[ch];
                *io[ch] += (y - *io[ch]) * cur_.smix;
            }
        }
    }

    static float tape(float x) { return clip1(x * 0.7f) * (1.0f / 0.7f); }
    void echo(float* L, float* R, int n, const FxCtl& f)
    {
        const float want = f.emix > 1e-4f ? 1.0f : 0.0f;
        if (want == 0.0f && !echoOn_) { et_ = f.etime; cur_.emix = f.emix; return; }
        echoOn_ = true;
        const float dm = (f.emix - cur_.emix) * 0.05f / (float)n, hp = 6.2832f * 110.0f / sr_, slew = 1.0f / (0.12f * sr_), dw = 0.55f / sr_;
        cur_.efb += (f.efb - cur_.efb) * 0.05f;
        echoIn_ += (want - echoIn_) * 0.05f;
        float most = 0;
        for (int i = 0; i < n; ++i)
        {
            et_ += (f.etime - et_) * slew;
            wow_ += dw; if (wow_ >= 1.0f) wow_ -= 1.0f;
            const float d = std::max(4.0f, et_ + 0.00045f * sr_ * fsin1(wow_));
            float a = read(el_, kEchoN - 1, ew_, d), b = read(er_, kEchoN - 1, ew_, d + 0.011f * sr_);
            elp_[0] += (a - elp_[0]) * f.elp; elp_[1] += (b - elp_[1]) * f.elp;
            ehp_[0] += (elp_[0] - ehp_[0]) * hp; ehp_[1] += (elp_[1] - ehp_[1]) * hp;
            a = elp_[0] - ehp_[0]; b = elp_[1] - ehp_[1];
            ew_ = (ew_ + 1) & (kEchoN - 1);
            const float ia = L[i] * echoIn_ + (0.65f * a + 0.35f * b) * cur_.efb, ib = R[i] * echoIn_ + (0.65f * b + 0.35f * a) * cur_.efb;
            el_[(size_t)ew_] = tape(ia); er_[(size_t)ew_] = tape(ib);
            most = std::max(most, std::max(std::fabs(ia), std::fabs(ib)));
            cur_.emix += dm;
            L[i] += a * cur_.emix; R[i] += b * cur_.emix;
        }
        // Switched off: keep running until one whole tape length has been written with silence.
        if (want == 0.0f && most < 1e-5f) { echoQuiet_ += n; if (echoQuiet_ > kEchoN) echoOn_ = false; } else echoQuiet_ = 0;
    }
    int echoQuiet_ = 0, ringQuiet_ = 0;

    // Four springs side by side. A chain of stretched all-passes makes the lows arrive first and the highs trail behind (the
    // "chirp"), inside a loop that sends the wave up and down the coil.
    void spring(float* L, float* R, int n, const FxCtl& f)
    {
        const float want = f.rmix > 1e-4f ? 1.0f : 0.0f;
        if (want == 0.0f && !ringOn_) { cur_.rmix = f.rmix; for (int s = 0; s < 4; ++s) cur_.rlen[s] = f.rlen[s]; cur_.ra = f.ra; return; }
        ringOn_ = true;
        const float k = std::min(1.0f, (float)n / (0.03f * sr_)), dm = (f.rmix - cur_.rmix) * k / (float)n, hp = 6.2832f * 140.0f / sr_;
        ringIn_ += (want - ringIn_) * k;
        cur_.ra += (f.ra - cur_.ra) * k; cur_.rg += (f.rg - cur_.rg) * k; cur_.rlp += (f.rlp - cur_.rlp) * k;
        const V a = splat(cur_.ra), lp = splat(cur_.rlp), g = splat(-cur_.rg), lo = splat(6.2832f * 90.0f / sr_);
        float dl[4];
        for (int s = 0; s < 4; ++s) dl[s] = (f.rlen[s] - cur_.rlen[s]) * (k * 0.15f) / (float)n;
        float most = 0;
        for (int i = 0; i < n; ++i)
        {
            rhp_[0] += (L[i] - rhp_[0]) * hp; rhp_[1] += (R[i] - rhp_[1]) * hp;
            const float l = (L[i] - rhp_[0]) * ringIn_, r = (R[i] - rhp_[1]) * ringIn_;
            const float m = 0.5f * (l + r), sd = 0.5f * (l - r);
            V out;
            for (int s = 0; s < 4; ++s)
            {
                cur_.rlen[s] += dl[s];
                const int at = (int)cur_.rlen[s]; const float fr = cur_.rlen[s] - (float)at;
                const float p0 = loop_[(size_t)((lw_ - at) & (kLoopN - 1))][s], p1 = loop_[(size_t)((lw_ - at - 1) & (kLoopN - 1))][s];
                out[s] = p0 + (p1 - p0) * fr;
            }
            V x = V{m + 0.5f * sd, m - 0.5f * sd, m + 0.5f * sd, m - 0.5f * sd} + out * g;
            // The chain: y = a x + x' - a y', with x' and y' four samples old. One state per stage and slot.
            V* z = &chain_[(size_t)(cw_ * kStages)];
            for (int s = 0; s < kStages; ++s) { const V y = a * x + z[s]; z[s] = x - a * y; x = y; }
            cw_ = (cw_ + 1) & (kStretch - 1);
            damp_ += (x - damp_) * lp;
            low_ += (damp_ - low_) * lo;
            lw_ = (lw_ + 1) & (kLoopN - 1);
            loop_[(size_t)lw_] = damp_ - low_;
            const float wl = out[0] + 0.8f * out[2] - 0.45f * out[3], wr = out[1] + 0.8f * out[3] - 0.45f * out[2];
            most = std::max(most, std::fabs(wl) + std::fabs(wr));
            cur_.rmix += dm;
            L[i] += wl * cur_.rmix; R[i] += wr * cur_.rmix;
        }
        if (want == 0.0f && most < 1e-5f) { ringQuiet_ += n; if (ringQuiet_ > 2 * kLoopN) ringOn_ = false; } else ringQuiet_ = 0;
    }
};

} // namespace ld
