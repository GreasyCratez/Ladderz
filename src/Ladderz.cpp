// GreasyCratez Ladderz - East Coast modular synthesizer for Akai MPC standalone.
//
// SPDX-License-Identifier: MIT
//
// Signal flow:
//   MIDI -> (sequencer / arpeggiator) -> 1, 2, 4 or 6 voices, or one stacked 4 or 8 deep
//     each: three oscillators + noise + ring mod -> overloading mixer -> high-pass -> low-pass ladder -> VCA -> pan
//                                                        ^------------- feedback -------------------+
//     contours, LFO, sample + hold, an 8 x 8 patchbay and four patch cables (VCO 2, VCO 3 and noise also run at audio rate)
//   -> fixed filter bank -> frequency shifter -> tape echo -> spring tank -> volume -> soft limit
//
// Files: ld_params.h (generated contract, tools/panel.py), ld_engine.h (voices), ld_seq.h (sequencer), ld_fx.h (effects),
//        ld_bank.h (programs, tools/bank.py), ld_scope.h (the picture on the first page). Numbers and sources: docs/DESIGN.md.
// Parameter 0 is Volume. The last 22 parameters are lamps and bars that the plugin sets itself.
#include "ld_engine.h"
#include "ld_fx.h"
#include "ld_seq.h"
#include "ld_scope.h"
#include "ld_bank.h"
#include "mpc_cc_map.h"
#include "gc_preset_report.h"

#include <atomic>
#include <cstdio>

using namespace ld;

class Ladderz : public mpc::Plugin
{
    Engine engine_;
    Fx fx_;
    Seq seq_;
    Ctl ctl_;
    FxCtl fxc_;
    Hands hands_;
    Patch last_{};
    float lastBpm_ = 0.0f;
    bool stale_ = true;

    mpc::CcMap ccMap_;
    std::atomic<bool> clearReq_{true};
    float sr_ = 44100.0f;

    // Sound is made kTick samples at a time, whatever the block size.
    float bufL_[kTick]{}, bufR_[kTick]{};
    int bufPos_ = kTick;
    int silent_ = 0;                                // samples since anything was heard; long silence costs nothing

    float bend_ = 0, bendSm_ = 0, wheelTo_ = 0, level_ = 1, levelSm_ = 1;
    bool hold_ = false;

    Scope scope_;
    int quiet_ = 0, liveClock_ = 0, liveNext_ = 0, shown_[kBars + 2]{};
    float overHold_ = 0;

    // The patchbay's keys. Each one acts once and springs back to 0, so a saved project or a program can never press it again.
    static constexpr int kPatchFirst = p_att1, kPatchCount = p_pin77 - p_att1 + 1;      // the four amounts and the 64 pins
    bool tell_[kPatchCount]{};
    int tellLeft_ = 0, tellNext_ = 0;
    Rng dice_;

    void change(int id, float v)
    {
        if (get(id) == v) return;
        set(id, v);
        bool& t = tell_[id - kPatchFirst];
        if (!t) { t = true; ++tellLeft_; }
    }
    void tellSome()                                // at most 8 a block
    {
        for (int sent = 0; tellLeft_ > 0 && sent < 8; tellNext_ = (tellNext_ + 1) % kPatchCount)
            if (tell_[tellNext_]) { tell_[tellNext_] = false; --tellLeft_; ++sent; notifyHostParameterChanged(kPatchFirst + tellNext_); }
    }
    bool patchKeys(const Patch& p)
    {
        bool acted = false;
        for (int key : {(int)p_mclassic, (int)p_mrepatch, (int)p_mclear})
        {
            if (p[(size_t)key] <= 0.5f) continue;
            set(key, 0.0f);
            notifyHostParameterChanged(key);
            acted = true;
            uint64_t in = 0;                                                    // bit 8 * row + column
            auto plug = [&](int r, int c) { in |= (uint64_t)1 << (8 * r + c); };
            if (key == p_mclassic)          // LFO and pressure open the filter, velocity sharpens it, sample + hold throws notes about
            {
                plug(2, 3); plug(3, 7); plug(6, 5); plug(7, 3);
                change(p_att1, 50); change(p_att1 + 1, 25); change(p_att1 + 2, 40); change(p_att1 + 3, 35);
            }
            if (key == p_mrepatch)          // four to six pins, always one into the low-pass; pitch only seldom, so it stays in tune
            {
                auto roll = [&](int n) { return (int)(dice_.next() % (uint32_t)n); };
                plug(roll(8), 3);
                for (int k = 3 + roll(3); k > 0; --k) { const int c = 1 + roll(7), r = roll(8); if (c > 1 || r == 4 || roll(4) == 0) plug(r, c); else plug(r, 2 + roll(6)); }
                for (int k = 0; k < 4; ++k) change(p_att1 + k, (float)((roll(4) == 0 ? -1 : 1) * (20 + roll(36))));
            }
            for (int k = 0; k < 64; ++k) change(p_pin00 + k, (in >> k) & 1 ? 1.0f : 0.0f);
        }
        return acted;
    }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name = "Ladderz";
        info.vendor = "GreasyCratez";
        info.isInstrument = true;
        info.uniqueId = MPC_FOURCC('L', 'd', 'r', 'z');
        info.version = 3100; // 0.3.1
        info.numInputs = 0;
        info.numOutputs = 2;
        info.tailSamples = 441000;
        return info;
    }

    void handleMidi(const mpc::MidiEvent& e, const Patch& p)
    {
        if (ccMap_.handle(*this, e)) return;
        if (e.isNoteOn())
        {
            const float v = (float)e.velocity() / 127.0f;
            hands_.poly[e.note() & 127] = 0.0f;
            if (seq_.on(p)) seq_.key(e.note(), v); else engine_.noteOn(e.note(), v, ctl_);
            silent_ = 0;
        }
        else if (e.isNoteOff()) { if (seq_.on(p)) seq_.up(e.note()); else engine_.noteOff(e.note(), hold_, ctl_); }
        else if (e.isAllNotesOff()) { hold_ = false; seq_.pedal(false); seq_.stop(engine_, ctl_); engine_.allOff(); }
        else if (e.isPitchBend()) bend_ = clampf((float)e.pitchBend() / 8191.0f, -1.0f, 1.0f);
        else if (e.status() == 0xD0) hands_.press = (float)e.data[1] / 127.0f;
        else if (e.status() == 0xA0) hands_.poly[e.data[1] & 127] = (float)e.data[2] / 127.0f;
        else if (e.isController())
        {
            const float v = (float)e.controllerValue() / 127.0f;
            if (e.controller() == 1) wheelTo_ = v;
            else if (e.controller() == 11) level_ = v * v;
            else if (e.controller() == 64)
            {
                const bool on = v >= 0.5f;
                if (on != hold_) { seq_.pedal(on); if (!on) engine_.pedalUp(); }
                hold_ = on;
            }
        }
    }

    // The lamps and the bars: at most 8 changes a block, about ten rounds a second, and nothing at all for 2 s after a load,
    // so an opened project is never marked as changed.
    void lamps(int n)
    {
        if (quiet_ > 0) { quiet_ -= n; return; }
        liveClock_ += n;
        overHold_ = std::max(overHold_, engine_.busy() ? engine_.over : 0.0f);
        const int half = (int)(0.05f * sr_);
        if (liveClock_ < half) return;
        if (liveNext_ < kBars)
        {
            for (int k = 0; k < 2 && liveNext_ < kBars; ++k, ++liveNext_) show(liveNext_, kSound + liveNext_, scope_.bar(liveNext_, engine_, ctl_), (float)Scope::kFrames - 1.0f);
            return;
        }
        show(kBars, p_overlamp, overHold_ > 1.35f ? 2 : overHold_ > 0.75f ? 1 : 0, 2.0f);
        show(kBars + 1, p_steplamp, seq_.lamp, 8.0f);
        overHold_ = 0; liveClock_ = 0; liveNext_ = 0;
    }
    void show(int slot, int id, int f, float top)
    {
        if (f == shown_[slot]) return;
        shown_[slot] = f;
        set(id, (float)f / top);
        notifyHostParameterChanged(id);
    }

    void startClean(float rate)
    {
        sr_ = rate;
        engine_.reset(); fx_.clear(sr_); seq_.reset(); ccMap_.reset();
        hands_ = Hands(); bend_ = bendSm_ = wheelTo_ = 0; level_ = levelSm_ = 1; hold_ = false;
        quiet_ = (int)(2.0f * sr_); liveClock_ = 0; liveNext_ = 0; overHold_ = 0;
        for (int& f : shown_) f = -1;
        for (bool& t : tell_) t = false;
        tellLeft_ = 0; tellNext_ = 0;
        for (int key : {(int)p_mclassic, (int)p_mrepatch, (int)p_mclear}) set(key, 0.0f);
        bufPos_ = kTick; silent_ = 1 << 28; stale_ = true;
    }

public:
    Ladderz() : mpc::Plugin(makeInfo())
    {
        std::vector<float> base;
        for (int i = 0; i < Count; ++i)
        {
            mpc::Param d = descriptor(i);
            if (i >= p_mclassic) d.automatable = false;
            addParam(d);
            base.push_back(d.def);
        }
        for (const Program& pr : kPrograms)
        {
            std::vector<float> v = base;
            for (int j = 0; j < pr.count; ++j) v[(size_t)pr.set[j].id] = pr.set[j].v;
            addProgram(pr.name, v);
        }
    }

    bool formatValue(int i, float v, std::string& out) override
    {
        if (i >= p_mclassic && i < Count) { out.clear(); return true; }
        if (i < 0 || i >= kSound) return false;
        const char* u = kUnit[i];
        if (!u[0]) return false;
        char b[24];
        if (u[0] == 'm' && u[1] == 's')
        {
            const mpc::Param& d = param(i);
            if (d.min >= 0.99f && v < 1.05f) { out = "Off"; return true; }
            if (v < 9.95f) std::snprintf(b, sizeof b, "%.1f ms", (double)v);
            else if (v < 999.5f) std::snprintf(b, sizeof b, "%.0f ms", (double)v);
            else std::snprintf(b, sizeof b, "%.1f s", (double)(v * 0.001f));
        }
        else if (u[0] == 'H')
        {
            if (i == p_hpf && v < 10.2f) { out = "Off"; return true; }
            if (v < 9.995f) std::snprintf(b, sizeof b, "%.2f Hz", (double)v);
            else if (v < 999.5f) std::snprintf(b, sizeof b, kDecimals[i] ? "%.1f Hz" : "%.0f Hz", (double)v);
            else std::snprintf(b, sizeof b, "%.1f k", (double)(v * 0.001f));
        }
        else if (u[0] == '%') std::snprintf(b, sizeof b, "%.0f %%", (double)(std::fabs(v) < 0.5f ? 0.0f : v));
        else
        {
            const bool sign = param(i).min < 0 && u[0] != 'd';
            if (std::fabs(v) < 0.05f) v = 0;
            std::snprintf(b, sizeof b, kDecimals[i] ? (sign && v > 0 ? "+%.1f %s" : "%.1f %s") : (sign && v > 0 ? "+%.0f %s" : "%.0f %s"), (double)v, u);
        }
        out = b;
        return true;
    }

    void prepare(double, int) override { reset(); }
    void reset() override { clearReq_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        if (ctx.numOutputs < 1 || ctx.numFrames <= 0) return;
        Patch p;
        auto read = [&] { for (int i = 0; i < Count; ++i) { const float x = get(i); p[(size_t)i] = std::isfinite(x) ? x : param(i).def; } };
        read();
        const float rate = (ctx.sampleRate >= 16000.0 && ctx.sampleRate <= 192000.0) ? (float)ctx.sampleRate : 44100.0f;
        if (clearReq_.exchange(false, std::memory_order_acq_rel) || sr_ != rate) { startClean(rate); read(); }
        dice_.next();                                                                  // when the key is pressed is the chance in it
        if (patchKeys(p)) read();
        if (tellLeft_ > 0) tellSome();
        for (int i = kSound; i < Count; ++i) p[(size_t)i] = 0.0f;                      // our own lamps are no reason to work anything out

        const float hostBpm = (float)ctx.transport.bpm;
        const float bpm = (ctx.transport.tempoValid && hostBpm >= 20.0f && hostBpm <= 400.0f) ? hostBpm : 120.0f;
        if (stale_ || bpm != lastBpm_ || std::memcmp(&p, &last_, sizeof p) != 0)
        {
            const int was = ctl_.mode;
            deriveCtl(p, ctl_, sr_, bpm);
            deriveFx(p, fxc_, sr_, bpm);
            if (!stale_ && was != ctl_.mode) { seq_.stop(engine_, ctl_); engine_.allOff(); }
            seq_.mode(engine_, ctl_, p);
            last_ = p; lastBpm_ = bpm; stale_ = false;
        }
        if (ctx.transport.playing && ctx.transport.ppqValid) engine_.lockLfo(ctx.transport.ppqPos, ctl_);

        int ev = 0;
        for (int done = 0; done < ctx.numFrames;)
        {
            if (bufPos_ >= kTick)
            {
                while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset <= done) handleMidi(ctx.midi[ev++], p);
                if (silent_ < (int)(6.0f * sr_)) makeTick(p);
                else for (int i = 0; i < kTick; ++i) bufL_[i] = bufR_[i] = 0.0f;
                bufPos_ = 0;
            }
            const int n = std::min(kTick - bufPos_, ctx.numFrames - done);
            for (int i = 0; i < n; ++i)
            {
                ctx.outputs[0][done + i] = bufL_[bufPos_ + i];
                if (ctx.numOutputs > 1) ctx.outputs[1][done + i] = bufR_[bufPos_ + i];
            }
            bufPos_ += n; done += n;
        }
        while (ev < ctx.numMidiEvents) handleMidi(ctx.midi[ev++], p);
        ccMap_.flush(*this);
        lamps(ctx.numFrames);
    }

private:
    void makeTick(const Patch& p)
    {
        const float k = ctl_.dt / 0.006f;                      // bend and wheel arrive in steps of 1/127
        bendSm_ += (bend_ * p[p_bend] - bendSm_) * k; hands_.bend = bendSm_;
        hands_.wheel += (wheelTo_ - hands_.wheel) * k;
        seq_.tick(engine_, ctl_, p);
        const bool busy = engine_.busy();
        engine_.tick(ctl_, hands_, bufL_, bufR_);
        const float dl = (level_ - levelSm_) * k / (float)kTick;
        for (int i = 0; i < kTick; ++i) { levelSm_ += dl; bufL_[i] *= levelSm_; bufR_[i] *= levelSm_; }
        fx_.process(bufL_, bufR_, kTick, fxc_);
        float pk = 0.0f;
        bool bad = false;
        for (int i = 0; i < kTick; ++i)
        {
            bad = bad || !(std::fabs(bufL_[i]) < 4.0f) || !(std::fabs(bufR_[i]) < 4.0f);
            pk = std::max(pk, std::max(std::fabs(bufL_[i]), std::fabs(bufR_[i])));
        }
        if (bad)                               // cannot happen; if it ever does, silence instead of noise
        {
            engine_.reset(); fx_.clear(sr_);
            for (int i = 0; i < kTick; ++i) bufL_[i] = bufR_[i] = 0.0f;
        }
        if (busy || seq_.lamp || pk > 1e-6f) silent_ = 0; else silent_ += kTick;
    }
};

GC_PLUGIN_ENTRY(Ladderz)
