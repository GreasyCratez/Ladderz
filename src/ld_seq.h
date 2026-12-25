// ld_seq.h - three rows by eight steps, and the arpeggiator. It plays the voices the way a second pair of hands would.
//
// SPDX-License-Identifier: MIT
//
// It starts on the key you press and runs at the song's tempo. Row A is pitch, added to every held key; rows B and C are
// patched wherever you like. A step can play, slide into its note, rest, or be left out altogether.
#pragma once
#include "ld_engine.h"

namespace ld {

enum Run { rOff, rKeys, rLatch, rUp, rDown, rUpDown };
enum StepKind { kPlay, kSlide, kRest, kSkip };

class Seq
{
public:
    int lamp = 0;                       // the step that is on now, 1..8, 0 = none
    void reset() { n_ = down_ = 0; on_ = 0; running_ = false; lamp = 0; mode_ = rOff; pedal_ = false; count_ = 0; pos_ = -1; dir_ = 1; arp_ = -1; arpDir_ = 1; left_ = gate_ = 0; rnd_.seed(0x51E9u); }
    bool on(const Patch& p) const { return p[p_smode] > 0.5f; }

    void key(int note, float vel)
    {
        if (down_ == 0 && mode_ == rLatch && running_)            // a new chord replaces the latched one; its own key stops it
        {
            for (int i = 0; i < n_; ++i) if (k_[i].note == note) { n_ = 0; ++down_; eat_ = true; return; }
            n_ = 0;
        }
        if (down_ == 0 && !pedal_ && mode_ != rLatch) n_ = 0;
        eat_ = false;
        ++down_;
        for (int i = 0; i < n_; ++i) if (k_[i].note == note) { k_[i].down = true; k_[i].vel = vel; return; }
        if (n_ == 12) return;
        k_[n_++] = {note, vel, true};
        if (!running_) { running_ = true; pos_ = -1; dir_ = 1; arp_ = -1; arpDir_ = 1; count_ = 0; left_ = 0; }
    }
    void up(int note)
    {
        if (down_ > 0) --down_;
        for (int i = 0; i < n_; ++i) if (k_[i].note == note) { k_[i].down = false; if (mode_ != rLatch && !pedal_) drop(i); return; }
    }
    void pedal(bool on) { pedal_ = on; if (!on && mode_ != rLatch) for (int i = n_ - 1; i >= 0; --i) if (!k_[i].down) drop(i); }
    void stop(Engine& e, const Ctl& c) { lift(e, c); n_ = down_ = 0; running_ = false; lamp = 0; }

    // Called when the settings changed, before any key is handled: turning the sequencer on or off lets go of everything.
    void mode(Engine& e, const Ctl& c, const Patch& p)
    {
        const int m = std::min(5, std::max(0, (int)(p[p_smode] + 0.5f)));
        if (m == mode_) return;
        if (m == rOff || mode_ == rOff || (mode_ == rLatch && down_ == 0)) stop(e, c);
        if (m == rOff || mode_ == rOff) e.allOff();
        mode_ = m;
    }

    // One control tick, before the engine's.
    void tick(Engine& e, const Ctl& c, const Patch& p)
    {
        const int m = mode_;
        if (m == rOff || !running_) { rest(e, c); return; }
        if (gate_ > 0) { gate_ -= kTick; if (gate_ <= 0) lift(e, c); }
        left_ -= kTick;
        if (left_ > 0) return;
        if (n_ == 0) { lift(e, c); running_ = false; lamp = 0; return; }
        if (!advance(p)) { lift(e, c); left_ = 0.02 * c.sr; lamp = 0; return; }
        const int s = pos_;
        static const double kBeats[8] = {2, 1, 0.75, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125};
        double len = kBeats[std::min(7, std::max(0, (int)(p[p_sdiv] + 0.5f)))] * 60.0 / c.bpm * c.sr;
        const double sw = p[p_swing] * 0.01 * (2.0 / 3.0);
        len *= (count_ & 1) ? 1.0 - sw : 1.0 + sw;
        ++count_;
        for (int r = 0; r < 2; ++r)
        {
            const float v = p[(size_t)((r ? p_k1 : p_b1) + s * kStride)] * 0.01f;
            e.row[r] = v;
            if (c.rDst[r] == tTime) len *= (double)fexp2(2.0f * (v - 0.5f) * c.rAmt[r]);
        }
        e.seqStep();
        lamp = s + 1;
        left_ += len;
        const int kind = kindOf(p, s);
        const double g = p[p_sgate] * 0.01 * len;
        const bool held = nextKind(p) == kSlide;                 // tied to what follows
        if (kind == kRest) { lift(e, c); return; }
        int want[12], num = 0;
        if (m >= rUp) { want[0] = arpNote(p); num = 1; }
        else { const int a = (int)std::lrintf(p[(size_t)(p_a1 + s * kStride)]); for (int i = 0; i < n_; ++i) want[num++] = k_[i].note + a; }
        for (int i = 0; i < num; ++i) want[i] = std::min(127, std::max(0, want[i]));
        const float vel = k_[n_ - 1].vel;
        if (kind == kSlide && on_ == num)
        {
            for (int i = 0; i < num; ++i) if (want[i] != sound_[i]) { e.slide(sound_[i], want[i]); sound_[i] = want[i]; }
        }
        else
        {
            lift(e, c);
            for (int i = 0; i < num; ++i) { bool twice = false; for (int j = 0; j < on_; ++j) twice = twice || sound_[j] == want[i]; if (!twice) { e.noteOn(want[i], vel, c); sound_[on_++] = want[i]; } }
        }
        gate_ = held ? 0 : std::max((double)kTick, g);
    }

private:
    static constexpr int kStride = p_a2 - p_a1;
    struct Key { int note; float vel; bool down; } k_[12];
    int n_ = 0, down_ = 0, sound_[12] = {}, on_ = 0, mode_ = rOff, pos_ = -1, dir_ = 1, arp_ = -1, arpDir_ = 1, count_ = 0;
    bool running_ = false, pedal_ = false, eat_ = false;
    double left_ = 0, gate_ = 0;                                 // samples to the next step, samples of gate left
    Rng rnd_;

    void drop(int i) { for (int j = i + 1; j < n_; ++j) k_[j - 1] = k_[j]; --n_; }
    void lift(Engine& e, const Ctl& c) { for (int i = 0; i < on_; ++i) e.noteOff(sound_[i], false, c); on_ = 0; gate_ = 0; }
    static void rest(Engine& e, const Ctl& c) { for (int r = 0; r < 2; ++r) e.row[r] = c.rDst[r] == tAccent || c.rDst[r] == tPan ? 0.5f : 0.0f; }
    static int kindOf(const Patch& p, int s) { return std::min(3, std::max(0, (int)(p[(size_t)(p_g1 + s * kStride)] + 0.5f))); }
    static int lenOf(const Patch& p) { return std::min(8, std::max(1, (int)(p[p_slen] + 0.5f))); }

    static bool walk(const Patch& p, int& pos, int& dir, int order)
    {
        const int n = lenOf(p);
        for (int tries = 0; tries < 2 * n + 2; ++tries)
        {
            if (order == 0) pos = pos + 1 >= n ? 0 : pos + 1;
            else if (order == 1) pos = pos <= 0 || pos >= n ? n - 1 : pos - 1;
            else if (n == 1) pos = 0;
            else { if (pos < 0) { pos = 0; dir = 1; } else { if (pos >= n - 1) dir = -1; else if (pos <= 0) dir = 1; pos = std::min(n - 1, std::max(0, pos + dir)); } }
            if (kindOf(p, pos) != kSkip) return true;
        }
        return false;
    }
    bool advance(const Patch& p)
    {
        const int order = std::min(3, std::max(0, (int)(p[p_sdir] + 0.5f)));
        if (order < 3) return walk(p, pos_, dir_, order);
        int ok[8], n = 0;
        for (int i = 0; i < lenOf(p); ++i) if (kindOf(p, i) != kSkip) ok[n++] = i;
        if (n) pos_ = ok[rnd_.next() % (uint32_t)n];
        return n > 0;
    }
    int nextKind(const Patch& p) const
    {
        const int order = (int)(p[p_sdir] + 0.5f);
        if (order >= 3) return kPlay;
        int a = pos_, d = dir_;
        return walk(p, a, d, order) ? kindOf(p, a) : (int)kPlay;
    }
    int arpNote(const Patch& p)
    {
        int s[12];
        for (int i = 0; i < n_; ++i) { int j = i; for (; j > 0 && s[j - 1] > k_[i].note; --j) s[j] = s[j - 1]; s[j] = k_[i].note; }
        const int total = n_ * std::min(4, std::max(1, (int)(p[p_soct] + 0.5f)));
        if (mode_ == rUp) arp_ = arp_ + 1 >= total ? 0 : arp_ + 1;
        else if (mode_ == rDown) arp_ = arp_ <= 0 || arp_ >= total ? total - 1 : arp_ - 1;
        else if (total == 1) arp_ = 0;
        else if (arp_ < 0) { arp_ = 0; arpDir_ = 1; }
        else { if (arp_ >= total - 1) arpDir_ = -1; else if (arp_ <= 0) arpDir_ = 1; arp_ = std::min(total - 1, std::max(0, arp_ + arpDir_)); }
        return s[arp_ % n_] + 12 * (arp_ / n_);
    }
};

} // namespace ld
