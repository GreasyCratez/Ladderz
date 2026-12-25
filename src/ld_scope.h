// ld_scope.h - the picture on the first page: what the mixer makes, and what the filters carve out of it.
//
// SPDX-License-Identifier: MIT
//
// Worked out from the settings (harmonics of the three oscillators, response of the two filters), one bar at a time, so it
// costs next to nothing and shows the knobs' effect even while no key is down.
#pragma once
#include "ld_engine.h"

namespace ld {

class Scope
{
public:
    static constexpr int kFrames = kLevels * (kLevels + 1) / 2;          // raw level r and carved level c <= r

    int bar(int b, const Engine& e, const Ctl& c)
    {
        const Voice& v = e.v[e.lead];
        const bool on = v.active;
        const float lo = 40.0f * fexp2((float)b * kStep), hi = lo * kWide, mid = lo * 1.17f;
        // --- the mixer: how much of each oscillator's harmonics falls between lo and hi
        float pw = c.noise * c.noise * (hi - lo) * 1.2e-4f / (1.0f + (c.ncol < 0.9f ? mid * mid / (9e6f * c.ncol) : 0.0f)), all = 0;
        for (int n = 0; n < 3; ++n)
        {
            const float key = on ? v.pitch[n == 1] : 48.0f, f = 440.0f * fexp2(((n == 2 && !c.key3 ? 60.0f : key) + c.range[n] - 69.0f) * (1.0f / 12.0f));
            const int h0 = std::max(1, (int)std::ceil(lo / f)), h1 = (int)std::ceil(hi / f) - 1;
            const float g = c.lvl[n] * c.lvl[n];
            all += g;
            if (g < 1e-5f || h1 < h0) continue;
            float s = 0;
            const int step = std::max(1, (h1 - h0 + 1) / 6);
            for (int h = h0, k = 0; h <= h1 && k < 8; h += step, ++k)
            {
                const float r = 1.0f / (float)h, sw = 0.64f * std::fabs(c.wSaw[n]) * r, pu = 1.27f * c.wPul[n] * std::fabs(fsin1(0.5f * (float)h * c.pw[n])) * r;
                const float tr = (h & 1) ? 0.81f * c.wTri[n] * r * r : 0.0f, si = h == 1 ? c.wSin[n] : 0.0f;
                s += (sw * sw + pu * pu + tr * tr + si * si) * (float)step;
            }
            pw += g * s;
        }
        pw += c.ring * c.ring * 0.012f * (mid > 90.0f && mid < 5000.0f ? 1.0f : 0.3f);
        // drive fills in what is not there: the harder it is pushed, the flatter the top end
        pw += all * 0.0035f * std::min(1.0f, c.drive * 0.4f) * (mid > 150.0f ? 1.0f : 0.1f);
        const float top = 10.0f * 0.30103f * std::log2(std::max(1e-7f, pw));
        const int r = level(top);
        // --- the filters
        const float lp = on ? e.lastLow : c.couple == 2 ? c.lp - 0.5f * c.width : c.lp, hpf = on ? e.lastHigh : c.couple == 1 ? c.lp - c.width : c.couple == 2 ? c.lp + 0.5f * c.width : c.hpOn ? c.hp : 0.0f;
        const float k = on ? e.lastK : 4.75f * c.emph;
        const float x = mid * fexp2(-lp);
        float g2;
        if (c.circuit == 3) { const float d = 1.0f - x * x, q = std::max(0.05f, 2.0f - 0.46f * k); g2 = 1.0f / (d * d + q * q * x * x); }
        else
        {
            const float a = 1.0f - x * x, bb = 2.0f * x, re = a * a - bb * bb + k, im = 2.0f * a * bb, up = c.circuit == 2 ? 1.0f + 0.16f * k : 1.0f + 0.45f * c.bass * k;
            g2 = up * up / std::max(0.02f, re * re + im * im);
            if (c.circuit == 1) g2 *= (1.0f + x * x) * (1.0f + x * x);
        }
        if (hpf > 3.4f)
        {
            const float y = mid * fexp2(-hpf), y4 = y * y * y * y, h2 = y4 * y4 / (1.0f + y4 * y4);
            g2 = c.couple == 2 ? std::max(g2, h2) : g2 * h2;
        }
        const float amp = on ? v.a.v * v.a.v : 1.0f;
        const float cut = 10.0f * 0.30103f * std::log2(std::max(1e-7f, g2 * amp));
        const int s = std::min(r, level(top + cut));
        return r * (r + 1) / 2 + s;
    }

private:
    static constexpr float kStep = 0.4377f, kWide = 1.3545f;             // twenty bars from 40 Hz to 16 kHz
    static int level(float db) { return std::min(kLevels - 1, std::max(0, (int)((db + 46.0f) * (9.0f / 44.0f) + 0.5f))); }
};

} // namespace ld
