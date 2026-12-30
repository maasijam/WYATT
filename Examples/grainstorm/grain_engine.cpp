// WYATT grainstorm - granular engine
#include "grain_engine.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

using namespace daisysp;

namespace gs {

static constexpr uint32_t kXfade          = 100; // samples, start and end of a recording
static constexpr uint32_t kMinFade        = 480; // samples, shortest fade of a grain
static constexpr int      kCountRangeKnob = 5;
static constexpr int      kCountRangeMod  = 5;
static constexpr float    kRecordGain     = 1.75f;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static inline float range(float x, float min, float max) { return min + x * (max - min); }
static inline float lerp(float a, float b, float t) { return a + t * (b - a); }
static inline float random_range(float min, float max) { return min + rand() * kRandFrac * (max - min); }
static inline float envelope(float t) { return t * t * (3.0f - 2.0f * t); }

static inline float wrap(float x, float size) { return (x >= 0 ? 0.f : size) + fmodf(x, size); }
static inline int   wrap(int x, int size)
{
    x %= size;
    return x < 0 ? x + size : x;
}

// dead zone around 0, reduces the range by its size
static float dead_zone(float x, float size)
{
    const float half = size * 0.5f;
    if (x > half) return x - half;
    if (x < -half) return x + half;
    return 0.f;
}

// quadratic curve around the center of a knob, falling: 1 .. 0 .. -1
static float center_curve(float knob)
{
    const float x = range(knob, 1, -1);
    return x * std::fabs(x);
}

static float random_octave(float amount)
{
    // the higher the amount, the more octaves to choose from
    static const float kUp[2]     = { 0.f, 1.f };
    static const float kUpDown[3] = { 0.f, 1.f, -1.f };
    static const float kUp2[3]    = { 0.f, 1.f, 2.f };
    static const float kAll[5]    = { 0.f, 1.f, -1.f, 2.f, -2.f };
    if (amount < 0.05f) return 0.f;
    if (amount < 0.25f) return kUp[rand() % 2];
    if (amount < 0.5f) return kUpDown[rand() % 3];
    if (amount < 0.75f) return kUp2[rand() % 3];
    return kAll[rand() % 5];
}

// ---------------------------------------------------------------------------
// Init
// ---------------------------------------------------------------------------
void Engine::Init(float* buffer, ReverbSc* reverb, float sample_rate)
{
    buffer_ = buffer;
    reverb_ = reverb;
    for (int i = 0; i < kMaxGrains; i++) free_.PushBack((uint8_t)i);
    Clear();
    reverb_->Init(sample_rate);
    for (Svf* f : { &hpf_l_, &hpf_r_ }) {
        f->Init(sample_rate);
        f->SetFreq(400.f);
        f->SetRes(0.f);
        f->SetDrive(0.f);
    }
}

void Engine::Clear()
{
    std::fill(buffer_, buffer_ + kBufferSize, 0.f);
    std::fill(wave_lo_, wave_lo_ + kWaveBars, 0.f);
    std::fill(wave_hi_, wave_hi_ + kWaveBars, 0.f);
}

// ---------------------------------------------------------------------------
// Parameters
// ---------------------------------------------------------------------------
void Engine::SetParams(const Params& p)
{
    params_    = p;
    in_level_  = p.in_lvl.Value();
    out_level_ = p.out_lvl.Value();

    // POSITION: speed of the spawn points, center = stop
    scan_speed_ = dead_zone(p.position.mod + center_curve(p.position.base), 0.02f);
    // SPLAY: distance between the first and the last spawn point, center = 0
    splay_ = dead_zone(p.splay.mod + center_curve(p.splay.base) * 0.5f, 0.1f) * kBufferSize;
    // COUNT: 2 .. 7 spawn points (up to 12 with modulation)
    spawn_count_ = std::max(2.f + 0.7f + range(p.count.base, 0, kCountRangeKnob) + range(p.count.mod, 0, kCountRangeMod), 2.7f);

    // PITCH: +-2 octaves with a dead zone in the center, modulation +-5 octaves (CV: 1 V/Oct at 100 %)
    pitch_         = dead_zone(range(p.pitch.base, -2.1f, 2.1f), 0.1f) + p.pitch.mod * 5;
    pitch_display_ = pitch_;
    pitch_ += random_octave(p.rnd_oct.Value());

    // LENGTH: center = 10 ms, right = 3 s, left = 3 s reverse
    const float len = fclamp(p.length.mod + p.length.base * 2 - 1, -1.f, 1.f);
    grain_length_   = (int)range((float)std::pow((double)std::fabs(len), 2), kMinGrain, kMaxGrain);
    if (len < 0) grain_length_ = -grain_length_;

    // DENSITY: number of simultaneous grains, 0 = none
    const float    density = p.density.Value();
    const float    grains  = range((float)std::pow((double)density, 2), 0.5f, kMaxGrains);
    const uint32_t spacing = (uint32_t)(std::abs(grain_length_) / grains);
    spawn_auto_ = density > 0.001;
    spawn_time_ = spacing * (1 + next_jitter_ * p.jitter.Value());

    grain_pan_ = 0.5f + (random_range(-0.5f, 0.5f) * p.rnd_pan.Value());

    reverb_mix_ = std::max(0.f, p.reverb.base + p.reverb.mod);
    reverb_mix_ = fmap(reverb_mix_, 0.f, 0.99f);
    const float hpf = fmap(p.rv_hpf.Value(), 20.f, 5000.f);
    hpf_l_.SetFreq(hpf);
    hpf_r_.SetFreq(hpf);
    reverb_->SetFeedback(fmap(p.rv_time.Value(), 0.4f, 0.99f));
    reverb_->SetLpFreq(fmap(p.rv_damp.Value(), 100.f, 24000.f, Mapping::LOG));
}

// ---------------------------------------------------------------------------
// Grains
// ---------------------------------------------------------------------------
uint32_t Engine::SpawnPosition(int index) const
{
    int       pos   = (int)spawn_offset_;
    const int count = (int)spawn_count_;
    if (index >= count - 1) pos = (int)(pos + splay_);
    else if (index != 0) pos = (int)(pos + index * (splay_ / (spawn_count_ - 2)));
    return (uint32_t)wrap((float)pos, (float)kBufferSize);
}

uint32_t Engine::GrainPosition(int i) const
{
    const Grain& g = grains_[i];
    return (uint32_t)wrap((int)(g.spawn_position + g.step * g.speed), (int)kBufferSize);
}

int Engine::ActiveGrains() const
{
    int n = 0;
    for (const Grain& g : grains_) n += g.Alive();
    return n;
}

void Engine::Spawn()
{
    Grain& g         = grains_[free_.PopBack()];
    g.length         = std::abs(grain_length_);
    g.step           = 0;
    g.pan            = grain_pan_;
    g.spawn_position = (int)SpawnPosition(next_point_);
    g.speed          = (float)std::pow(2.0, (double)pitch_);
    if (grain_length_ <= 0) g.speed = -g.speed; // reverse

    next_jitter_ = random_range(-1.f, 1.f);
    next_point_  = wrap(next_point_ + 1, (int)spawn_count_);
}

float Engine::Sample(int index) const { return buffer_[wrap(index, (int)kBufferSize)]; }

void Engine::ProcessGrains(float dry, float& out_l, float& out_r)
{
    float wet_l = 0.f, wet_r = 0.f;

    for (int j = 0; j < kMaxGrains; j++) {
        Grain& g = grains_[j];
        if (!g.Alive()) continue;

        // whole and fractional position; reverse grains continue at the end of the buffer
        const float offset = g.step * g.speed;
        const float whole  = std::floor(offset);
        const float frac   = offset - whole;
        const int   index  = g.spawn_position + (int)whole;
        const float sample = Sample(index) * (1 - frac) + Sample(index + 1) * frac;

        // Window: fade in / out between 10 ms (WINDOW 100) and half the grain (WINDOW 0),
        // grains below 20 ms always fade over half their length
        const uint32_t half     = (uint32_t)(g.length / 2);
        const uint32_t min_fade = std::min(kMinFade, half);
        const uint32_t fade     = (half - min_fade) * (uint32_t)(100 - params_.window) / 100 + min_fade;
        const uint32_t from_end = (uint32_t)std::abs(g.length - g.step);
        float vol = 0.5f;
        if ((uint32_t)g.step <= fade) vol = (g.step / float(fade)) * 0.5f;
        if (from_end <= fade) vol = ((int)from_end / float(fade)) * 0.5f;
        const float signal = sample * envelope(vol);

        wet_l += (1.f - g.pan) * signal;
        wet_r += g.pan * signal;

        g.step++;
        if (!g.Alive()) free_.PushBack((uint8_t)j);
    }

    float rev_l, rev_r;
    reverb_->Process(wet_l, wet_r, &rev_l, &rev_r);
    hpf_l_.Process(rev_l);
    hpf_r_.Process(rev_r);
    out_l = (wet_l + (hpf_l_.High() * reverb_mix_) + (dry * in_level_)) * out_level_;
    out_r = (wet_r + (hpf_r_.High() * reverb_mix_) + (dry * in_level_)) * out_level_;
}

// ---------------------------------------------------------------------------
// Recording
// ---------------------------------------------------------------------------
void Engine::ToggleRecord()
{
    if (!recording_) {
        recording_  = true;
        xfade_step_ = 0;
    }
    else stopping_ = true;
}

void Engine::RecordSample(float sample)
{
    // crossfade with the old content at the start and the end, against clicks
    float& dst = buffer_[write_head_];
    if (stopping_ || xfade_step_ < kXfade) dst = lerp(dst, sample, (xfade_step_ + 1) / ((float)kXfade + 1.f));
    else dst = sample;

    if (stopping_) {
        if (xfade_step_ > 0) xfade_step_--;
        if (xfade_step_ == 0) recording_ = stopping_ = false;
    }
    else if (xfade_step_ < kXfade) xfade_step_++;
}

// min and max per display bar
void Engine::RecordForDisplay(uint32_t index, float sample)
{
    const uint32_t bar = std::min<uint32_t>(kWaveBars - 1, index / (kBufferSize / kWaveBars));
    if (index == 0 || bar != last_bar_) wave_lo_[bar] = wave_hi_[bar] = sample;
    wave_lo_[bar] = std::min(wave_lo_[bar], sample);
    wave_hi_[bar] = std::max(wave_hi_[bar], sample);
    last_bar_     = bar;
}

void Engine::Write(uint32_t index, float sample)
{
    if (index >= kBufferSize) return;
    buffer_[index] = sample;
    RecordForDisplay(index, sample);
}

// ---------------------------------------------------------------------------
// Audio
// ---------------------------------------------------------------------------
void Engine::Process(const float* in, float* out_l, float* out_r, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        const float dry = in[i];
        if (recording_) {
            const float s = dry * in_level_ * kRecordGain;
            RecordSample(s);
            RecordForDisplay(write_head_, s);
        }
        // the write head runs even when nothing is recorded
        write_head_ = write_head_ + 1 >= kBufferSize ? 0 : write_head_ + 1;

        since_spawn_++;
        const bool timer = spawn_auto_ && since_spawn_ >= spawn_time_;
        if ((timer || manual_spawn_) && !free_.IsEmpty()) {
            Spawn();
            if (timer) since_spawn_ = 0;
            manual_spawn_ = false;
        }

        ProcessGrains(dry, out_l[i], out_r[i]);

        // POSITION moves the spawn points; in its center SCAN sets the position
        if (scan_speed_ != 0) spawn_offset_ += scan_speed_;
        else spawn_offset_ = range(params_.scan.Value(), 0.f, kBufferSize);
        spawn_offset_ = wrap(spawn_offset_, (float)kBufferSize);
    }
}

} // namespace gs
