// WYATT grainstorm - engine control, audio callback and pots
#include "app.h"
#include "cv.h"
#include "sample_io.h"
#include <algorithm>
#include <cmath>

using namespace daisy;

namespace app {

// -----------------------------------------------------------------------------
// Global objects
// -----------------------------------------------------------------------------
wyatt::DaisyWyatt hw;
ILI9341UiDriver   tft;
tftlib::Tft_lib   tft_lib;
gs::Engine        engine;
CpuLoadMeter      cpu_meter;

static float DSY_SDRAM_BSS             recording[gs::kBufferSize]; // 5 s
static daisysp::ReverbSc DSY_SDRAM_BSS reverb;

// -----------------------------------------------------------------------------
// Pots with preset / MIDI value
// -----------------------------------------------------------------------------
struct PotOverride {
    volatile bool active;
    float         knob;  // pot position when the value was set
    float         value;
};
static PotOverride ovr[POT_COUNT] = {};

static float knob(int pot)
{
    static const int kKnob[POT_COUNT] = { wyatt::DaisyWyatt::KNOB_1, wyatt::DaisyWyatt::KNOB_2,
                                          wyatt::DaisyWyatt::KNOB_3, wyatt::DaisyWyatt::KNOB_4 };
    return hw.GetKnobValue(kKnob[pot]);
}

void SetPotOverride(int pot, float value)
{
    if (pot < 0 || pot >= POT_COUNT) return;
    ovr[pot].value = std::clamp(value, 0.f, 1.f);
    if (!ovr[pot].active) ovr[pot].knob = knob(pot);
    ovr[pot].active = true;
}

bool PotOverridden(int pot) { return ovr[pot].active; }

float PotValue(int pot)
{
    const float k = knob(pot);
    if (ovr[pot].active && std::fabs(k - ovr[pot].knob) > 0.02f) ovr[pot].active = false; // pot moved
    return ovr[pot].active ? ovr[pot].value : k;
}

// -----------------------------------------------------------------------------
// Events, clock, levels
// -----------------------------------------------------------------------------
static volatile bool req_rec = false, req_grain = false;
void RequestRec() { req_rec = true; }
void RequestGrain() { req_grain = true; }

static uint32_t       clk_count  = 0xFFFFFFFF; // samples since the last clock
static float          clk_period = 0.f;
static volatile float clk_bpm    = 0.f;
float ClockBpm() { return clk_bpm; }

static volatile float peak_in = 0.f, peak_l = 0.f, peak_r = 0.f;
Levels GetLevels() { return { peak_in, peak_l, peak_r }; }

static float peak(const float* s, size_t n)
{
    float p = 0.f;
    for (size_t i = 0; i < n; i++) p = std::max(p, std::fabs(s[i]));
    return p;
}

// -----------------------------------------------------------------------------
// Init
// -----------------------------------------------------------------------------
void InitEngine()
{
    for (uint8_t i = 0; i < P_COUNT; i++) param[i] = kParams[i].def;
    engine.Init(recording, &reverb, hw.AudioSampleRate());
    cpu_meter.Init(hw.AudioSampleRate(), hw.AudioBlockSize());
}

// -----------------------------------------------------------------------------
// Audio
// -----------------------------------------------------------------------------
static uint32_t           settle = 0;
static constexpr uint32_t kSettleBlocks = 200; // 0.2 s: ignore gate and buttons until the inputs have settled

static gs::Control control(int id, int target) { return { param[id] / 100.f, cv::Mod(target) }; }
static gs::Control pot_control(int pot, int target) { return { PotValue(pot), cv::Mod(target) }; }

void AudioCallback(AudioHandle::InputBuffer in, AudioHandle::OutputBuffer out, size_t size)
{
    cpu_meter.OnBlockStart();
    hw.ProcessAnalogControls();

    // --- Gate input ---
    static bool gate_prev = false;
    const bool  gate      = hw.Gate();
    const bool  edge      = gate && !gate_prev;
    gate_prev             = gate;
    const int gm          = param[P_GATE];

    // clock measurement (for LFO SYNC and the display)
    const uint32_t timeout = (uint32_t)(3.5f * hw.AudioSampleRate());
    if (clk_count < 0xFFFF0000u) clk_count += (uint32_t)size;
    if (gm == GATE_CLK && edge) {
        if (clk_count < timeout) clk_period = clk_period > 0.f ? 0.75f * clk_period + 0.25f * clk_count : (float)clk_count;
        else clk_period = 0.f;
        clk_count = 0;
    }
    if (gm != GATE_CLK || clk_count > timeout) clk_period = 0.f;
    clk_bpm = clk_period > 0.f ? 60.f * hw.AudioSampleRate() / clk_period : 0.f;

    if (settle < kSettleBlocks) {
        settle++;
        req_rec = req_grain = false;
    }
    else {
        const bool rec   = req_rec || (edge && gm == GATE_REC);
        const bool grain = req_grain || (edge && gm == GATE_GRAIN);
        req_rec = req_grain = false;
        if (rec && !sd::Loading()) engine.ToggleRecord();
        if (rec) sd::ForgetSource(); // the buffer no longer matches a file
        if (grain) engine.SpawnGrain();
    }

    // --- Pots + encoders + modulation -> engine ---
    cv::Process();
    gs::Params p;
    p.pitch    = pot_control(POT_PITCH, MT_PITCH);
    p.length   = pot_control(POT_LENGTH, MT_LENGTH);
    p.position = pot_control(POT_POSITION, MT_POSITION);
    p.density  = pot_control(POT_DENSITY, MT_DENSITY);
    p.count    = control(P_COUNT_PTS, MT_COUNT_PTS);
    p.splay    = control(P_SPLAY, MT_SPLAY);
    p.jitter   = control(P_JITTER, MT_JITTER);
    p.scan     = control(P_SCAN, MT_SCAN);
    p.rnd_pan  = control(P_RND_PAN, MT_RND_PAN);
    p.rnd_oct  = control(P_RND_OCT, MT_RND_OCT);
    p.reverb   = control(P_REVERB, MT_REVERB);
    p.rv_time  = control(P_RV_TIME, MT_RV_TIME);
    p.rv_damp  = control(P_RV_DAMP, MT_RV_DAMP);
    p.rv_hpf   = control(P_RV_HPF, MT_RV_HPF);
    p.in_lvl   = control(P_IN_LVL, MT_NONE);
    p.out_lvl  = control(P_OUT_LVL, MT_NONE);
    p.window   = param[P_WINDOW];
    engine.SetParams(p);
    engine.Process(in[0], out[0], out[1], size); // mono in, stereo out

    cv::ProcessFollowers(in[0], in[1], out[0], out[1], size);
    peak_in = peak(in[0], size) * p.in_lvl.base;
    peak_l  = peak(out[0], size);
    peak_r  = peak(out[1], size);

    cpu_meter.OnBlockEnd();
}

} // namespace app
