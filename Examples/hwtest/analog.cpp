// WYATT hwtest - audio, pots, CV inputs and gate, everything that runs in the audio callback
#include "analog.h"
#include <algorithm>
#include <cmath>

using namespace daisy;

namespace app {
namespace analog {

static constexpr float kRate       = 48000.f;
static constexpr int   kBlock      = 48; // 1 ms
static constexpr float kTwoPi      = 6.2831853f;
static constexpr float kVolts      = 5.f; // CV value 1 = 5 V
static constexpr float kPotEnd     = 0.03f;
static constexpr float kMinSwing   = 2.f;    // V
static constexpr float kInputLevel = 0.01f;  // -40 dBFS
static constexpr int   kInputTime  = 200;    // ms above this level

// ---------------------------------------------------------------------------
// Pots and CV inputs
// ---------------------------------------------------------------------------
struct Channel {
    Range range;
    float window_low, window_high;

    void Reset() { range = { 0.f, 1000.f, -1000.f, 0.f }, window_low = 1000.f, window_high = -1000.f; }
    void Add(float v)
    {
        range.now   = v;
        range.low   = std::min(range.low, v);
        range.high  = std::max(range.high, v);
        window_low  = std::min(window_low, v);
        window_high = std::max(window_high, v);
    }
    void CloseWindow()
    {
        range.noise = window_high - window_low;
        window_low  = 1000.f;
        window_high = -1000.f;
    }
};

static Channel pots_[4], cvs_[3];
static int     window_ = 0, warm_up_ = 0;

const Range& Pot(int i) { return pots_[i].range; }
const Range& Cv(int i) { return cvs_[i].range; }
bool         PotOk(int i) { return pots_[i].range.low < kPotEnd && pots_[i].range.high > 1.f - kPotEnd; }
bool         CvOk(int i) { return cvs_[i].range.high - cvs_[i].range.low >= kMinSwing; }

static void read_controls()
{
    hw.ProcessAnalogControls();
    if (warm_up_ < 100) { // the first values are not valid yet
        warm_up_++;
        return;
    }
    for (int i = 0; i < 4; i++) pots_[i].Add(hw.GetKnobValue(i));
    for (int i = 0; i < 3; i++) cvs_[i].Add(hw.GetCvValue(i) * kVolts);
    if (++window_ >= 500) {
        window_ = 0;
        for (auto& c : pots_) c.CloseWindow();
        for (auto& c : cvs_) c.CloseWindow();
    }
}

// ---------------------------------------------------------------------------
// Gate
// ---------------------------------------------------------------------------
static volatile bool     gate_on_    = false;
static volatile uint32_t gate_count_ = 0, gate_ends_ = 0, gate_ms_ = 0, gate_length_ = 0;

static void read_gate()
{
    const bool on = hw.Gate();
    if (on && !gate_on_) {
        gate_count_ = gate_count_ + 1;
        gate_ms_    = 0;
    }
    if (on) gate_ms_ = gate_ms_ + 1;
    if (!on && gate_on_) {
        gate_length_ = gate_ms_;
        gate_ends_   = gate_ends_ + 1;
    }
    gate_on_ = on;
}

Gate GateIn() { return { gate_on_, gate_count_, (float)gate_length_ }; }

// ---------------------------------------------------------------------------
// Audio
// ---------------------------------------------------------------------------
static volatile Output output_    = OUT_OFF;
static volatile bool   slow_sine_ = false;
static float           phase_ = 0.f, slow_phase_ = 0.f, slow_gain_ = 0.f, tone_gain_[2] = {}, thru_gain_ = 0.f;
static volatile float  peak_[2] = {};
static volatile int    input_ms_[2] = {};

void SetOutput(Output o) { output_ = o; }
void SetSlowSine(bool on) { slow_sine_ = on; }

static float db(float x) { return 20.f * std::log10(std::max(x, 1e-6f)); }
float        Level(int side) { return db(peak_[side]); }
bool         InputOk(int side) { return input_ms_[side] >= kInputTime; }

// Loopback: silence, tone left, tone right. Every phase waits until the signal is stable and measures then
enum Phase { SILENCE, TONE_LEFT, TONE_RIGHT, PHASES };
static constexpr float kLoopLevel  = 0.5f;
static constexpr float kToneFreq   = 1000.f; // whole periods per block
static constexpr int   kSettle     = 200;    // blocks
static constexpr int   kMeasure    = 200;
static constexpr float kMinGain    = -15.f; // dB, about -3 dB is normal
static constexpr float kSideMargin = 20.f;  // dB between the right and the wrong side

static volatile bool loop_on_ = false;
static volatile bool loop_ready_ = false;
static int           loop_phase_ = 0, loop_block_ = 0;
static float         sum_sin_[2], sum_cos_[2], sum_square_[2];
static float         amplitude_[PHASES][2], noise_[2];
static Loop          loop_ = {};

void StartLoop()
{
    if (loop_on_) return;
    loop_phase_ = loop_block_ = 0;
    loop_ready_ = false;
    loop_       = {};
    loop_.run   = Run::RUNNING;
    loop_on_    = true;
}
const Loop& LoopResult() { return loop_; }

static void end_of_block()
{
    if (loop_block_ == kSettle - 1)
        for (int s = 0; s < 2; s++) sum_sin_[s] = sum_cos_[s] = sum_square_[s] = 0.f;
    if (++loop_block_ < kSettle + kMeasure) return;
    const float n = kMeasure * kBlock;
    for (int s = 0; s < 2; s++) {
        amplitude_[loop_phase_][s] = 2.f / n * std::sqrt(sum_sin_[s] * sum_sin_[s] + sum_cos_[s] * sum_cos_[s]);
        if (loop_phase_ == SILENCE) noise_[s] = std::sqrt(sum_square_[s] / n);
    }
    loop_block_ = 0;
    if (++loop_phase_ < PHASES) return;
    loop_on_    = false;
    loop_ready_ = true;
}

static void evaluate_loop()
{
    float to[2][2]; // [output][input]
    for (int o = 0; o < 2; o++)
        for (int i = 0; i < 2; i++) to[o][i] = db(amplitude_[TONE_LEFT + o][i] / kLoopLevel);
    for (int s = 0; s < 2; s++) {
        loop_.gain[s]      = to[s][s];
        loop_.crosstalk[s] = to[s][1 - s];
        loop_.noise[s]     = db(noise_[s]);
        loop_.ok[s]        = to[s][s] > kMinGain && to[s][s] - to[s][1 - s] > kSideMargin && to[s][s] - to[1 - s][s] > kSideMargin;
    }
    loop_.swapped = to[0][1] > kMinGain && to[1][0] > kMinGain && !loop_.ok[0] && !loop_.ok[1];
    loop_.run     = Run::DONE;
    const State r = loop_.ok[0] && loop_.ok[1] ? OK : FAIL;
    SetState(IT_AUDIO_IN, r);
    input_ms_[0] = input_ms_[1] = 0; // new signals at the inputs can still turn an error into OK
    SetState(IT_AUDIO_OUT, r);
}

static void Callback(AudioHandle::InputBuffer in, AudioHandle::OutputBuffer out, size_t size)
{
    read_controls();
    read_gate();

    const bool   loop = loop_on_;
    const Output o    = output_;
    float        target[2];
    if (loop) {
        target[0] = loop_phase_ == TONE_LEFT ? kLoopLevel : 0.f;
        target[1] = loop_phase_ == TONE_RIGHT ? kLoopLevel : 0.f;
    }
    else {
        target[0] = o == OUT_LEFT || o == OUT_BOTH ? 0.25f : 0.f;
        target[1] = o == OUT_RIGHT || o == OUT_BOTH ? 0.25f : 0.f;
    }
    const float thru = !loop && o == OUT_THRU ? 1.f : 0.f;
    const float slow = !loop && slow_sine_ ? 0.5f : 0.f;

    float peak[2] = {};
    for (size_t i = 0; i < size; i++) {
        const float s = std::sin(phase_), c = std::cos(phase_);
        phase_ += kTwoPi * kToneFreq / kRate;
        if (phase_ >= kTwoPi) phase_ -= kTwoPi;
        slow_phase_ += kTwoPi * 5.f / kRate;
        if (slow_phase_ >= kTwoPi) slow_phase_ -= kTwoPi;
        slow_gain_ += (slow - slow_gain_) * 0.002f; // fades, so that nothing clicks
        thru_gain_ += (thru - thru_gain_) * 0.002f;
        const float lfo = slow_gain_ > 1e-4f ? std::sin(slow_phase_) * slow_gain_ : 0.f;
        for (int k = 0; k < 2; k++) {
            const float x = in[k][i];
            peak[k]       = std::max(peak[k], std::fabs(x));
            sum_sin_[k] += x * s;
            sum_cos_[k] += x * c;
            sum_square_[k] += x * x;
            tone_gain_[k] += (target[k] - tone_gain_[k]) * 0.002f;
            out[k][i] = std::clamp(s * tone_gain_[k] + lfo + x * thru_gain_, -1.f, 1.f);
        }
    }
    for (int k = 0; k < 2; k++) {
        peak_[k] = std::max(peak[k], peak_[k] * 0.99f);
        if (loop) continue; // decides on its own
        if (peak[k] >= kInputLevel) input_ms_[k] = std::min(input_ms_[k] + 1, kInputTime);
        else if (input_ms_[k] < kInputTime) input_ms_[k] = 0;
    }
    if (loop) end_of_block();
}

void Start()
{
    for (auto& c : pots_) c.Reset();
    for (auto& c : cvs_) c.Reset();
    // no smoothing, the noise should be visible
    for (auto& k : hw.knob) k.SetCoeff(1.f);
    for (auto& c : hw.cv) c.SetCoeff(1.f);
    hw.StartAdc();
    hw.StartAudio(Callback);
}

void Process()
{
    if (loop_ready_) {
        loop_ready_ = false;
        evaluate_loop();
    }
    if (PotOk(0) && PotOk(1) && PotOk(2) && PotOk(3)) SetState(IT_POTS, OK);
    if (CvOk(0) && CvOk(1) && CvOk(2)) SetState(IT_CV, OK);
    if (gate_count_ >= 2 && gate_ends_ >= 2) SetState(IT_GATE, OK);
    if (InputOk(0) && InputOk(1) && loop_.run != Run::RUNNING) SetState(IT_AUDIO_IN, OK);
}

} // namespace analog
} // namespace app
