// WYATT dada - clock and sequencer
//
// Runs in the audio callback with the resolution of one sample. Each track has its own length and speed. The position is
// always computed from the start of the pattern: changing a length or speed never lets the tracks drift apart.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "pattern.h"

namespace app {

struct Hit {
    bool  on;
    int   at;       // sample in the block
    float velocity; // 0..1
    float tune;     // semitones
};

class Sequencer {
public:
    struct Settings {
        float bpm;       // internal clock
        bool  external;  // the clock comes from Pulse()
        int   pulse;     // ticks per pulse
        float swing;     // 0.5 .. 0.75
        int   chain;     // patterns in a row: 1, 2, 4, 8
        int   resync;    // bars until all tracks start again, 0 = never
        int   auto_dice; // bars, 0 = off
        bool  fill;
        float density[kSlots]; // -1..1
        bool  mute[kSlots];
    };

    void Init(float sample_rate);

    void Start();    // from the first step
    void Continue();
    void Stop();
    void Reset();    // back to the first step, keeps running
    void Pulse(int at);     // external clock, sample in the next block
    void Restart(int at);   // like Reset(), sample in the next block

    void SelectPattern(int p); // when running: at the next bar
    // Computes the hits of the next block
    void Process(const Settings& s, Hit hits[kSlots], size_t size);

    bool  Running() const { return running_; }
    bool  Waiting() const { return running_ && armed_; } // for the first external clock
    int   Current() const { return pattern_; }
    int   Queued() const { return queued_; }             // -1 = none
    int   StepOf(int track) const { return step_[track]; } // -1 = stopped
    float Beat() const { return beat_; }                 // 0..1 within the quarter note
    float Bpm() const { return bpm_; }                   // measured or set, 0 = no external clock yet
    uint32_t Bars() const { return bars_; }
    bool  TakeDice();                                    // AUTO RND: true once when it is time

private:
    struct Event {
        double time;
        float  velocity, tune;
        bool   used;
    };
    static constexpr int kEvents = 12;

    void   Rewind();
    void   StartSegment(double at, int p);
    void   Schedule(const Settings& s, double until);
    void   ScheduleStep(int t, const Settings& s, double time, long index);
    int    TicksOf(int t) const;
    void   Advance(const Settings& s, double to, Hit hits[kSlots], int from, int count);
    double Warp(double p, float swing) const;
    uint32_t Random();

    float  rate_;
    bool   running_, armed_;
    double phase_;       // position in ticks, without swing
    double time_;        // position in ticks, with swing
    double limit_;       // external clock: position of the next pulse
    double origin_;      // start of the current pattern
    int    pattern_;     // that sounds
    volatile int queued_;
    // for the scheduling, which is ahead by half a step
    struct Lane {
        double origin;   // start of its pattern
        int    pattern;
        double last;     // time of the last scheduled step, -1 = none
        bool   result;   // of the last step with a condition or chance, for PRE
    } lane_[kSlots];
    double   change_at_;   // time of the next change, < 0 = none
    int      change_to_;
    uint32_t cycles_[kSlots][kPatterns]; // completed runs before the current one
    Event    event_[kSlots][kEvents];

    float    period_;      // samples per pulse
    uint32_t since_pulse_; // samples
    float    bpm_, beat_;
    volatile int step_[kSlots];
    uint32_t bars_;
    long     bar_index_;
    int      dice_bars_;
    volatile bool dice_;
    int      pulse_at_, restart_at_; // -1 = none
    uint32_t rnd_;
};

} // namespace app
