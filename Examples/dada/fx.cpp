// WYATT dada - two send effects, compressor and output stage
#include "fx.h"
#include "stmlib/dsp/units.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace dada {

using namespace app;
static constexpr float kFs = 48000.f;

// ---------------------------------------------------------------------------
// Parameters
// ---------------------------------------------------------------------------
const char* const  kDelayNames[kDelaySteps] = { "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2" };
static const float kDelayQuarters[kDelaySteps] = { .125f, 1.f / 6.f, .25f, 1.f / 3.f, .375f, .5f, 2.f / 3.f, .75f, 1.f, 4.f / 3.f, 1.5f, 2.f };
const uint8_t      kFxDefaults[FX_COUNT][3] = { { 50, 50, 50 }, { 64, 40, 60 }, { 40, 60, 70 }, { 45, 60, 0 }, { 60, 40, 80 } };

static const char* const kLabels[FX_COUNT][3] = {
    { "---", "---", "---" }, { "TIME", "FEEDBACK", "TONE" }, { "NOTE", "DECAY", "BRIGHT" }, { "TIME", "TONE", "PRE DLY" }, { "BITS", "RATE", "TONE" } };
const char* FxLabel(int type, int n) { return kLabels[type][n]; }

int FxSteps(int type, int n) { return n != 0 ? 0 : type == FX_DELAY ? kDelaySteps : type == FX_STRING ? kStringNotes : type == FX_CRUSH ? 16 : 0; }
int FxIndex(int steps, int value) { return (value * (steps - 1) + 50) / 100; }
int FxValue(int steps, int index) { return (index * 100 + (steps - 1) / 2) / (steps - 1); }

float FxPosition(int type, int value)
{
    const int steps = FxSteps(type, 0);
    return steps ? (float)FxIndex(steps, value) / (float)(steps - 1) : (float)value * 0.01f;
}

static float string_decay(float b) { return 0.08f * std::exp(b * 5.0f); }    // 0.08 .. 12 s to -60 dB
static float reverb_loop(float a) { return 0.30f + 0.68f * a; }
static float crush_rate(float b) { return kFs * std::exp(-b * 4.1f); }       // 48 kHz .. 800 Hz
static float tone_hz(float c) { return 250.f * std::exp(c * 4.4f); }         // 250 Hz .. 20 kHz
static float lp_coeff(float hz) { return hz > 19000.f ? 1.f : 1.f - std::exp(-6.2831853f * hz / kFs); }

void FxText(char* out, size_t len, int type, int n, int value)
{
    const float v = (float)value * 0.01f;
    out[0]        = 0;
    auto khz = [&](float hz) {
        if (hz >= 1000.f) snprintf(out, len, "%d.%d kHz", (int)(hz / 1000.f), (int)(hz / 100.f) % 10);
        else snprintf(out, len, "%d Hz", (int)hz);
    };
    switch (type) {
        case FX_DELAY:
            if (n == 0) snprintf(out, len, "%s", kDelayNames[FxIndex(kDelaySteps, value)]);
            else if (n == 1) snprintf(out, len, "%d %%", value);
            else khz(tone_hz(v));
            break;
        case FX_STRING:
            if (n == 0) {
                static const char* const name[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                const int note = kStringBase + FxIndex(kStringNotes, value);
                snprintf(out, len, "%s%d", name[note % 12], note / 12 - 1);
            }
            else if (n == 1) {
                const int t = (int)(string_decay(v) * 100.f);
                snprintf(out, len, "%d.%02d s", t / 100, t % 100);
            }
            else snprintf(out, len, "%d %%", value);
            break;
        case FX_REVERB:
            if (n == 2) snprintf(out, len, "%d ms", value);
            else snprintf(out, len, "%d %%", value);
            break;
        case FX_CRUSH:
            if (n == 0) snprintf(out, len, "%d BIT", 16 - FxIndex(16, value));
            else khz(n == 1 ? crush_rate(v) : tone_hz(v));
            break;
        default: snprintf(out, len, "---"); break;
    }
}

float SoftClip(float x)
{
    const float a = std::fabs(x);
    if (a <= 0.7f) return x;
    const float y = 0.7f + 0.3f * (1.f - 1.f / (1.f + (a - 0.7f) / 0.3f)); // same slope at 0.7, never above 1
    return x < 0.f ? -y : y;
}

// ---------------------------------------------------------------------------
// Send effect
// ---------------------------------------------------------------------------
void SendFx::Init(Memory* memory)
{
    memory_ = memory;
    std::memset(memory_, 0, sizeof(Memory));
    reverb_.Init(memory_->reverb);
    type_  = FX_OFF;
    write_ = 0;
    clear_ = kDelaySize;
    time_ = time_to_ = 1000.f;
    feedback_ = 0.f;
    lp_       = 1.f;
    gain_     = 1.f;
    Clear();
}

void SendFx::Clear()
{
    for (int c = 0; c < 2; c++) state_[c] = state2_[c] = hold_[c] = 0.f;
    hold_phase_ = 1.f;
    hold_inc_   = 1.f;
    levels_     = 32768.f;
    fade_       = 0.f;
}

void SendFx::SetParams(const FxParams& p, float bpm)
{
    const float a = std::clamp(p.a, 0.f, 1.f), b = std::clamp(p.b, 0.f, 1.f), c = std::clamp(p.c, 0.f, 1.f);
    const bool  changed = p.type != type_;
    if (changed) {
        type_  = p.type;
        clear_ = 0; // the old signal is removed bit by bit, silent meanwhile
        Clear();
        if (type_ == FX_REVERB) reverb_.Init(memory_->reverb);
    }
    switch (type_) {
        case FX_DELAY: {
            const float q = kDelayQuarters[FxIndex(kDelaySteps, (int)(a * 100.f + 0.5f))];
            time_to_      = std::min(q * 60.f / std::max(bpm, 20.f) * kFs, (float)kDelaySize - 64.f);
            feedback_     = b * 1.02f;
            lp_           = lp_coeff(tone_hz(c));
            break;
        }
        case FX_STRING: {
            // Karplus-Strong: a very short delay that is tuned to a note
            const float note = (float)kStringBase + a * (float)(kStringNotes - 1);
            const float freq = 440.f * stmlib::SemitonesToRatio(note - 69.f);
            const float period = kFs / freq;
            lp_       = 0.12f + 0.88f * c * c;
            time_to_  = std::max(4.f, period - (1.f - lp_) / lp_); // the filter delays, too
            feedback_ = std::pow(0.001f, period / kFs / string_decay(b));
            // similar loudness for short and long decays
            gain_ = std::sqrt(1.f - feedback_ * feedback_) * 1.5f + 0.05f;
            break;
        }
        case FX_REVERB:
            reverb_.set_amount(1.f);
            reverb_.set_input_gain(0.2f);
            reverb_.set_diffusion(0.625f);
            reverb_.set_time(reverb_loop(a));
            reverb_.set_lp(0.25f + 0.72f * b * b);
            time_to_ = 1.f + c * 0.1f * kFs;
            break;
        case FX_CRUSH: {
            const int bits = 16 - FxIndex(16, (int)(a * 100.f + 0.5f));
            levels_        = (float)(1 << (bits - 1));
            hold_inc_      = std::min(1.f, crush_rate(b) / kFs);
            lp_            = lp_coeff(tone_hz(c));
            break;
        }
        default: break;
    }
    if (changed) time_ = time_to_;
}

void SendFx::Process(float* l, float* r, size_t size)
{
    float* const io[2] = { l, r };
    constexpr uint32_t mask = kDelaySize - 1;

    if (type_ == FX_OFF || clear_ < kDelaySize) {
        std::fill(l, l + size, 0.f);
        std::fill(r, r + size, 0.f);
        if (clear_ < kDelaySize) { // 8 KB per block
            const uint32_t n = std::min<uint32_t>(1024, kDelaySize - clear_);
            for (auto& d : memory_->delay) std::memset(d + clear_, 0, n * sizeof(float));
            clear_ += n;
        }
        return;
    }

    switch (type_) {
        case FX_DELAY:
        case FX_STRING: {
            const bool  string = type_ == FX_STRING;
            const float slew   = string ? 0.01f : 0.0003f; // a change of the time bends the pitch like a tape
            for (size_t i = 0; i < size; i++) {
                time_ += (time_to_ - time_) * slew;
                const uint32_t n = (uint32_t)time_;
                const float    f = time_ - (float)n;
                for (int c = 0; c < 2; c++) {
                    float*      d  = memory_->delay[c];
                    const float x0 = d[(write_ - n) & mask], x1 = d[(write_ - n - 1) & mask];
                    float       y  = x0 + (x1 - x0) * f;
                    state_[c] += (y - state_[c]) * lp_;
                    if (string) {
                        const float in    = io[c][i] * gain_;
                        d[write_ & mask]  = SoftClip(in + state_[c] * feedback_);
                        io[c][i]          = in + state_[c];
                    }
                    else {
                        // high-pass at 40 Hz, so that long feedback does not get muddy
                        state2_[c] += (state_[c] - state2_[c]) * 0.005f;
                        y                = state_[c] - state2_[c];
                        d[write_ & mask] = SoftClip(io[c][i] + y * feedback_);
                        io[c][i]         = y;
                    }
                }
                write_++;
            }
            break;
        }
        case FX_REVERB: {
            for (size_t i = 0; i < size; i++) {
                time_ += (time_to_ - time_) * 0.0003f;
                const uint32_t n = (uint32_t)time_;
                const float    f = time_ - (float)n;
                for (int c = 0; c < 2; c++) {
                    float* d         = memory_->delay[c];
                    d[write_ & mask] = io[c][i];
                    const float x0 = d[(write_ - n) & mask], x1 = d[(write_ - n - 1) & mask];
                    io[c][i] = std::clamp(x0 + (x1 - x0) * f, -2.f, 2.f);
                }
                write_++;
            }
            reverb_.Process(l, r, size);
            break;
        }
        case FX_CRUSH: {
            const float inv = 1.f / levels_;
            for (size_t i = 0; i < size; i++) {
                hold_phase_ += hold_inc_;
                const bool take = hold_phase_ >= 1.f;
                if (take) hold_phase_ -= 1.f;
                for (int c = 0; c < 2; c++) {
                    if (take) {
                        const float x = std::clamp(io[c][i], -1.f, 1.f);
                        hold_[c]      = levels_ < 2.f ? (x > 0.02f ? 0.5f : x < -0.02f ? -0.5f : 0.f) // 1 bit, with silence
                                                      : std::floor(x * levels_ + 0.5f) * inv;
                    }
                    state_[c] += (hold_[c] - state_[c]) * lp_;
                    io[c][i] = state_[c];
                }
            }
            break;
        }
        default: break;
    }
    if (fade_ < 1.f) { // after a change of the type
        for (size_t i = 0; i < size; i++) {
            fade_ = std::min(1.f, fade_ + 0.002f);
            l[i] *= fade_;
            r[i] *= fade_;
        }
    }
}

// ---------------------------------------------------------------------------
// Compressor
// ---------------------------------------------------------------------------
void Compressor::Init()
{
    envelope_  = 0.f;
    gain_      = 1.f;
    step_      = 0.f;
    reduction_ = 0.f;
    Set(0.f, 0, 0.4f, 0.4f);
}

void Compressor::Set(float threshold_db, int ratio, float attack, float release)
{
    static const float r[6] = { 1.f, 1.5f, 2.f, 4.f, 8.f, 20.f };
    threshold_ = threshold_db;
    slope_     = 1.f - 1.f / r[std::clamp(ratio, 0, 5)];
    // half of the reduction of a signal with full level
    makeup_  = -0.5f * threshold_ * slope_;
    attack_  = 1.f - std::exp(-1.f / (kFs * 0.0002f * std::exp(attack * 5.5f)));  // 0.2 .. 50 ms
    release_ = 1.f - std::exp(-1.f / (kFs * 0.02f * std::exp(release * 3.9f)));   // 20 ms .. 1 s
}

void Compressor::Process(float* l, float* r, size_t size)
{
    if (slope_ <= 0.f && gain_ == 1.f) {
        reduction_ = 0.f;
        return;
    }
    for (size_t i = 0; i < size; i++) {
        const float x = std::max(std::fabs(l[i]), std::fabs(r[i]));
        envelope_ += (x - envelope_) * (x > envelope_ ? attack_ : release_);
        if ((i & 7) == 0) { // the gain follows the smooth envelope
            const float db   = 8.685890f * std::log(envelope_ + 1e-6f);
            const float over = db - threshold_;
            // soft knee, 6 dB
            const float red = over <= -3.f ? 0.f : over >= 3.f ? over * slope_ : slope_ * (over + 3.f) * (over + 3.f) / 12.f;
            reduction_      = red;
            const float to  = std::exp((makeup_ - red) * 0.11512925f);
            step_           = (to - gain_) * 0.125f;
            if (slope_ <= 0.f && std::fabs(to - gain_) < 1e-4f) {
                gain_ = 1.f;
                step_ = 0.f;
            }
        }
        gain_ += step_;
        l[i] *= gain_;
        r[i] *= gain_;
    }
}

} // namespace dada
