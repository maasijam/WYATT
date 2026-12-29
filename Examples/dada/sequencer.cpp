// WYATT dada - clock and sequencer
#include "sequencer.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace app {

static constexpr double kBar  = kPpq * 4;
static constexpr double kNone = -1.0;
static constexpr double kEpsilon = 1e-6; // ticks, against rounding errors of the position

void Sequencer::Init(float sample_rate)
{
    rate_    = sample_rate;
    running_ = false;
    armed_   = false;
    pattern_ = 0;
    queued_  = -1;
    period_  = 0.f;
    since_pulse_ = 0xFFFFFFFF;
    bpm_ = beat_ = 0.f;
    dice_       = false;
    pulse_at_   = -1;
    restart_at_ = -1;
    rnd_        = 0x12345678;
    std::memset(cycles_, 0, sizeof(cycles_));
    std::memset(event_, 0, sizeof(event_));
    Rewind();
    for (auto& s : step_) s = -1;
}

uint32_t Sequencer::Random()
{
    rnd_ ^= rnd_ << 13;
    rnd_ ^= rnd_ >> 17;
    rnd_ ^= rnd_ << 5;
    return rnd_ * 0x9E3779B1u;
}

void Sequencer::Rewind()
{
    phase_ = time_ = 0.0;
    limit_         = 0.0;
    origin_        = 0.0;
    change_at_     = kNone;
    change_to_     = pattern_;
    bars_          = 0;
    bar_index_     = -1;
    dice_bars_     = 0;
    if (queued_ >= 0) {
        pattern_ = queued_;
        queued_  = -1;
    }
    std::memset(cycles_, 0, sizeof(cycles_));
    for (auto& l : lane_) l = { 0.0, pattern_, kNone, false };
    for (auto& t : event_)
        for (auto& e : t) e.used = false;
}

void Sequencer::Start()
{
    Rewind();
    running_ = true;
    armed_   = true; // external clock: waits for the first pulse
}

void Sequencer::Continue()
{
    if (!running_ && time_ <= 0.0) Start();
    running_ = true;
}

void Sequencer::Stop()
{
    running_ = false;
    armed_   = false;
    for (auto& t : event_)
        for (auto& e : t) e.used = false;
    for (auto& s : step_) s = -1;
    if (queued_ >= 0) { // nothing to wait for
        pattern_ = queued_;
        queued_  = -1;
    }
    time_ = phase_ = 0.0;
}

void Sequencer::Reset()
{
    Rewind();
    armed_ = running_;
    // a clock pulse just before the reset belongs to the first step
    if (since_pulse_ < (uint32_t)(rate_ * 0.01f)) pulse_at_ = 0;
}

void Sequencer::Pulse(int at) { pulse_at_ = at; }
void Sequencer::Restart(int at) { restart_at_ = at; }

void Sequencer::SelectPattern(int p)
{
    p = std::clamp(p, 0, kPatterns - 1);
    if (running_ && !armed_) queued_ = p == pattern_ ? -1 : p;
    else {
        pattern_ = p;
        queued_  = -1;
        for (auto& l : lane_) l.pattern = p;
    }
}

bool Sequencer::TakeDice()
{
    if (!dice_) return false;
    dice_ = false;
    return true;
}

// The first of two sixteenths takes the share "swing" of the eighth
double Sequencer::Warp(double p, float swing) const
{
    constexpr double kEighth = kPpq / 2;
    const double     n = std::floor(p / kEighth), f = p / kEighth - n, s = swing;
    return (n + (f < s ? 0.5 * f / s : 0.5 + 0.5 * (f - s) / (1.0 - s))) * kEighth;
}

int Sequencer::TicksOf(int t) const { return kSpeedTicks[std::min<int>(pattern[lane_[t].pattern].track[t].speed, SPEED_COUNT - 1)]; }

void Sequencer::ScheduleStep(int t, const Settings& s, double time, long index)
{
    Lane&        lane   = lane_[t];
    const Track& tr     = pattern[lane.pattern].track[t];
    const int    length = std::clamp<int>(tr.length, 1, kSteps);
    const int    pos    = (int)(index % length);
    const Step   st     = tr.step[pos];
    const Mask   mask   = ComputeMask(tr, t, s.density[t]);
    const bool   ghost  = mask.ghost >> pos & 1;
    if (!(mask.on >> pos & 1) && !ghost) return;

    if (!ghost) {
        const uint32_t cycle = cycles_[t][lane.pattern] + (uint32_t)(index / length);
        bool           play  = true;
        switch (st.cond) {
            case C_FILL: play = s.fill; break;
            case C_NOT_FILL: play = !s.fill; break;
            case C_PRE: play = lane.result; break;
            case C_NOT_PRE: play = !lane.result; break;
            case C_FIRST: play = cycle == 0; break;
            case C_NOT_FIRST: play = cycle != 0; break;
            case C_1_2: case C_2_2: play = cycle % 2 == (uint32_t)(st.cond - C_1_2); break;
            case C_1_3: case C_2_3: case C_3_3: play = cycle % 3 == (uint32_t)(st.cond - C_1_3); break;
            case C_1_4: case C_2_4: case C_3_4: case C_4_4: play = cycle % 4 == (uint32_t)(st.cond - C_1_4); break;
            default: break;
        }
        if (play && st.chance < 100) play = (Random() >> 8) % 100 < st.chance;
        // PRE: result of the last step before that had a condition or a chance
        if (st.chance < 100 || (st.cond != C_ALWAYS && st.cond != C_PRE && st.cond != C_NOT_PRE)) lane.result = play;
        if (!play) return;
    }
    if (s.mute[t]) return;

    const int    ticks = TicksOf(t);
    const int    roll  = ghost ? 1 : std::clamp<int>(st.roll, 1, kMaxRoll);
    const double first = time + (ghost ? 0.0 : st.nudge * 0.01 * ticks);
    for (int r = 0; r < roll; r++) {
        for (auto& e : event_[t]) {
            if (e.used) continue;
            e.used     = true;
            e.time     = first + (double)ticks * r / roll;
            e.velocity = ghost ? 0.35f : st.accent * 0.01f * (r == 0 ? 1.f : 0.75f);
            e.tune     = ghost ? 0.f : st.tune;
            break;
        }
    }
}

// Decides about all steps that are at most half a step ahead of "until"
void Sequencer::Schedule(const Settings& s, double until)
{
    // --- next change of the pattern: the first bar that no track has passed yet ---
    if (change_at_ < 0.0) {
        double busy = until;
        for (auto& l : lane_) busy = std::max(busy, l.last);
        const double next = origin_ + (std::floor((busy - origin_) / kBar) + 1.0) * kBar;
        const long   bars = std::lround((next - origin_) / kBar);
        if (queued_ >= 0) {
            change_at_ = next;
            change_to_ = queued_;
        }
        else if (s.chain > 1) {
            change_at_ = next;
            const int base = pattern_ / s.chain * s.chain;
            change_to_     = base + (pattern_ - base + 1) % s.chain;
        }
        else if (s.resync > 0 && bars >= s.resync) {
            change_at_ = next;
            change_to_ = pattern_;
        }
    }
    else if (queued_ >= 0) change_to_ = queued_; // has not begun yet: the selected pattern has priority

    for (int t = 0; t < kSlots; t++) {
        Lane& l = lane_[t];
        for (int guard = 0; guard < 32; guard++) {
            const int ticks = TicksOf(t);
            long      index = l.last < l.origin ? 0 : (long)std::floor((l.last - l.origin) / ticks + 1e-6) + 1;
            double    time  = l.origin + (double)index * ticks;
            if (change_at_ >= 0.0 && l.origin < change_at_ && time >= change_at_ - 1e-6) {
                if (change_at_ - 0.5 * ticks > until) break;
                // completed runs count for the conditions
                const Track& tr = pattern[l.pattern].track[t];
                const double run = (double)ticks * std::clamp<int>(tr.length, 1, kSteps);
                cycles_[t][l.pattern] += (uint32_t)std::ceil((change_at_ - l.origin) / run - 1e-6);
                l.origin  = change_at_;
                l.pattern = change_to_;
                continue;
            }
            if (time - 0.5 * ticks > until) break;
            l.last = time;
            ScheduleStep(t, s, time, index);
        }
    }
}

// Moves the position from time_ to "to" and collects the hits
void Sequencer::Advance(const Settings& s, double to, Hit hits[kSlots], int from, int count)
{
    if (to < time_) to = time_;
    Schedule(s, to);
    const double span = to - time_;
    for (int t = 0; t < kSlots; t++) {
        for (auto& e : event_[t]) {
            if (!e.used || e.time > to - kEpsilon) continue;
            e.used    = false;
            const int at = from + (span > 0.0 ? std::clamp((int)((e.time - time_) / span * count + 1e-3), 0, count - 1) : 0);
            if (!hits[t].on || at >= hits[t].at) hits[t] = { true, at, e.velocity, e.tune };
        }
    }
    time_ = to;

    if (change_at_ >= 0.0 && time_ >= change_at_) {
        // all tracks have changed
        bool done = true;
        for (auto& l : lane_) done &= l.origin >= change_at_;
        if (done) {
            origin_  = change_at_;
            pattern_ = change_to_;
            if (queued_ == pattern_) queued_ = -1;
            change_at_ = kNone;
        }
    }
    // display
    for (int t = 0; t < kSlots; t++) {
        const Track& tr = pattern[pattern_].track[t];
        const int    n  = std::clamp<int>(tr.length, 1, kSteps);
        step_[t]        = (int)((long)std::floor((time_ - origin_) / kSpeedTicks[std::min<int>(tr.speed, SPEED_COUNT - 1)] + 1e-6) % n);
    }
    beat_ = (float)(time_ / kPpq - std::floor(time_ / kPpq));

    // AUTO RND: a sixteenth before the bar, so that the new pattern is ready in time
    const long bar = (long)std::floor((time_ + kPpq / 4) / kBar);
    if (bar != bar_index_) {
        if (bar_index_ >= 0 && s.auto_dice > 0 && ++dice_bars_ >= s.auto_dice) {
            dice_      = true;
            dice_bars_ = 0;
        }
        bar_index_ = bar;
    }
    bars_ = (uint32_t)(time_ / kBar);
}

void Sequencer::Process(const Settings& s, Hit hits[kSlots], size_t size)
{
    for (int t = 0; t < kSlots; t++) hits[t] = { false, 0, 0.f, 0.f };
    const int n = (int)size;

    if (!s.external) {
        pulse_at_    = -1;
        since_pulse_ = 0xFFFFFFFF;
        period_      = 0.f;
        bpm_         = s.bpm;
        const double inc = s.bpm * kPpq / 60.0 / rate_;
        int from = 0;
        if (restart_at_ >= 0) {
            from        = std::min(restart_at_, n - 1);
            restart_at_ = -1;
            if (running_) Rewind();
        }
        if (!running_) return;
        armed_ = false;
        phase_ += inc * (n - from);
        Advance(s, Warp(phase_, s.swing), hits, from, n - from);
        return;
    }

    // --- external clock: between two pulses the position moves on with the measured speed, but never beyond the next
    //     pulse. It waits there, so that the sequencer stops together with the clock ---
    if (restart_at_ >= 0) {
        // together with a pulse or shortly after it: this pulse is the first step
        if (running_) Reset();
        restart_at_ = -1;
    }
    const uint32_t timeout = (uint32_t)(rate_ * 3.f);
    const int      at      = pulse_at_ >= 0 ? std::min(pulse_at_, n - 1) : n;
    pulse_at_              = -1;
    auto run = [&](int from, int count) {
        if (count <= 0) return;
        if (since_pulse_ < 0xFFFF0000u) since_pulse_ += count;
        if (!running_ || armed_ || period_ <= 0.f) return;
        phase_ = std::min(phase_ + (double)s.pulse / period_ * count, limit_ - 1e-3);
        Advance(s, Warp(phase_, s.swing), hits, from, count);
    };
    run(0, at);
    if (at < n) {
        if (since_pulse_ < timeout) {
            const float p = (float)std::max<uint32_t>(since_pulse_, 1);
            // MIDI clock: many pulses with some jitter, average them. A real change of the tempo is followed at once
            const float k = s.pulse >= 24 || period_ <= 0.f || std::fabs(p - period_) > 0.3f * period_ ? 1.f : 0.15f;
            period_ += (p - period_) * k;
        }
        else if (period_ <= 0.f) period_ = rate_ * 60.f / (s.bpm * kPpq) * s.pulse; // first pulse: assume the set tempo
        since_pulse_ = 0;
        if (running_) {
            if (armed_) {
                armed_ = false;
                phase_ = limit_ = 0.0;
            }
            // the sequencer is on time or a little late: catch up
            phase_ = limit_;
            limit_ += s.pulse;
            Advance(s, Warp(phase_, s.swing), hits, at, 1);
        }
        run(at, n - at);
    }
    bpm_ = since_pulse_ > timeout || period_ <= 0.f ? 0.f : 60.f * rate_ * s.pulse / (period_ * kPpq);
}

} // namespace app
