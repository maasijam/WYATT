// WYATT grainstorm - granular engine
//
// Ported from Grainwaves (https://github.com/TurpinL/Grainwaves). Sound of grainstorm 0.21 with three fixes (see README):
// 5 s mono buffer, up to 20 grains, reverb with high pass.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include "daisysp.h"
#include "util/Stack.h"

namespace gs {

static constexpr int      kSampleRate    = 48000;
static constexpr uint32_t kBufferSize    = kSampleRate * 5; // samples
static constexpr int      kMinGrain      = 480;             // 10 ms
static constexpr int      kMaxGrain      = kSampleRate * 3; // 3 s
static constexpr int      kMaxGrains     = 20;
static constexpr int      kMaxSpawnPoints = 12;
static constexpr int      kWaveBars      = 80;              // bars of the waveform display

// A control value and its modulation. They stay separate because PITCH, LENGTH, POSITION, SPLAY
// and COUNT add the modulation after their own curve.
struct Control {
    float base = 0.f; // 0..1
    float mod  = 0.f; // -1..1
    float Value() const { return daisysp::fclamp(base + mod, 0.f, 1.f); }
};

struct Params {
    Control pitch, length, position, density;
    Control count, splay, jitter, scan;
    Control rnd_pan, rnd_oct, reverb;
    Control rv_time, rv_damp, rv_hpf;
    Control in_lvl, out_lvl;
    int     window = 0; // 0 = soft .. 100 = hard edges
};

struct Grain {
    int   length         = 0;
    int   spawn_position = 0;
    int   step           = 1; // step > length: not playing
    float pan            = 0.f; // 0 = left, 1 = right
    float speed          = 0.f;
    bool  Alive() const { return step <= length; }
};

class Engine {
public:
    // buffer: kBufferSize samples, reverb: both in SDRAM
    void Init(float* buffer, daisysp::ReverbSc* reverb, float sample_rate);

    // --- audio callback ---
    void SetParams(const Params& p);
    void Process(const float* in, float* out_l, float* out_r, size_t n);
    void SpawnGrain() { manual_spawn_ = true; } // one additional grain (gate, FUNC)
    void ToggleRecord();

    // --- main loop ---
    bool  Recording() const { return recording_; }
    void  Clear();                               // empty the buffer
    void  Write(uint32_t index, float sample);   // load a sample into the buffer
    float Read(uint32_t index) const { return buffer_[index]; }

    // --- display ---
    float        PitchOctaves() const { return pitch_display_; } // without random octaves
    uint32_t     WriteHead() const { return write_head_; }
    float        WaveLow(int bar) const { return wave_lo_[bar]; } // min and max of the audio a bar covers
    float        WaveHigh(int bar) const { return wave_hi_[bar]; }
    int          SpawnPoints() const { return (int)spawn_count_; }
    uint32_t     SpawnPosition(int index) const;
    const Grain& GetGrain(int i) const { return grains_[i]; }
    uint32_t     GrainPosition(int i) const; // current position in the buffer
    int          ActiveGrains() const;

private:
    void  RecordSample(float sample);
    void  RecordForDisplay(uint32_t index, float sample);
    void  Spawn();
    void  ProcessGrains(float dry, float& out_l, float& out_r);
    float Sample(int index) const;

    float*             buffer_ = nullptr;
    daisysp::ReverbSc* reverb_ = nullptr;
    daisysp::Svf       hpf_l_, hpf_r_;
    float              wave_lo_[kWaveBars] = {}, wave_hi_[kWaveBars] = {};
    uint32_t           last_bar_ = 0;

    Grain                             grains_[kMaxGrains];
    daisy::Stack<uint8_t, kMaxGrains> free_;

    // recording: the write head always runs
    volatile uint32_t write_head_ = 0;
    volatile bool     recording_  = false;
    bool              stopping_   = false;
    uint32_t          xfade_step_ = 0;

    // from SetParams()
    Params params_;
    float  in_level_ = 1.f, out_level_ = 1.f;
    float  pitch_ = 0.f, pitch_display_ = 0.f;
    int    grain_length_ = kMinGrain; // negative = reverse
    float  grain_pan_    = 0.5f;
    float  spawn_time_   = 0.f;       // samples until the next grain
    bool   spawn_auto_   = false;     // false with DENSITY at 0
    float  scan_speed_   = 0.f;
    float  splay_        = 0.f;       // samples
    float  spawn_count_  = 2.7f;
    float  reverb_mix_   = 0.f;

    float         spawn_offset_ = 0.f; // position of the first spawn point
    float         next_jitter_  = 0.f;
    int           next_point_   = 0;
    uint32_t      since_spawn_  = 0;
    volatile bool manual_spawn_ = false;
};

} // namespace gs
