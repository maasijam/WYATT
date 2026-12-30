// WYATT dada - CV inputs, calibration and modulation
#include "cv.h"
#include "app.h"
#include "fx.h"
#include "lfo.h"
#include "follower.h"
#include "util/PersistentStorage.h"
#include <cmath>
#include <cstring>
#include <algorithm>
#include <new>

using namespace daisy;

namespace app {
namespace cv {

// shared with other WYATT firmwares: same magic and flash location, the calibration belongs to the module
static constexpr uint32_t kMagic       = 0x53504B31; // "SPK1"
static constexpr uint32_t kFlashOffset = 4096 * 16;  // 64 KB
static constexpr float    kDefPerVolt  = 0.2f;       // +-5 V -> +-1

static Calibration defaults()
{
    Calibration c{};
    c.magic         = kMagic;
    c.voct_per_volt = kDefPerVolt;
    c.voct_zero     = 0.f;
    c.voct_ok       = 0;
    return c;
}

static Calibration cal = defaults();
alignas(PersistentStorage<Calibration>) static uint8_t storage_mem[sizeof(PersistentStorage<Calibration>)];
static PersistentStorage<Calibration>* storage = nullptr;

static volatile float val[3] = { 0, 0, 0 };

void Init()
{
    // No smoothing by libDaisy, otherwise the pitch would still be gliding when the hit starts
    for (int i = 0; i < 3; i++) hw.cv[i].SetCoeff(1.f);

    storage = new (storage_mem) PersistentStorage<Calibration>(hw.seed.qspi);
    storage->Init(defaults(), kFlashOffset);
    Calibration c = storage->GetSettings();
    const bool sane = c.magic == kMagic && std::isfinite(c.voct_per_volt) && std::fabs(c.voct_per_volt) > 0.05f
                      && std::isfinite(c.voct_zero) && std::isfinite(c.offset[0]) && std::isfinite(c.offset[1])
                      && std::isfinite(c.offset[2]);
    cal = sane ? c : defaults();
}

const Calibration& Cal() { return cal; }
float Volts(int i) { return val[i] / cal.voct_per_volt; }

// LFO frequency in Hz from SPEED (0..100) and RANGE
static constexpr float kSyncQuarters[kLfoSyncSteps] = { 16.f, 8.f, 4.f, 2.f, 1.f, .5f, 1.f / 3.f, .25f, 1.f / 6.f, .125f };
int LfoSyncIndex(int speed) { return std::clamp((speed * (kLfoSyncSteps - 1) + 50) / 100, 0, kLfoSyncSteps - 1); }

static float lfo_freq(int speed, int range)
{
    const float s = speed * 0.01f;
    switch (range) {
        case LFO_SLOW: return 0.01f * std::pow(50.f, s);  // 0.01 .. 0.5 Hz
        case LFO_MED:  return 0.1f * std::pow(50.f, s);   // 0.1 .. 5 Hz
        case LFO_FAST: return 1.f * std::pow(50.f, s);    // 1 .. 50 Hz
        case LFO_SYNC: {
            float bpm = seq.Bpm();
            if (bpm <= 0.f) bpm = param[P_BPM];
            return bpm / 60.f / kSyncQuarters[LfoSyncIndex(speed)];
        }
        default: return 1.f;
    }
}

static Lfo                lfo[2];
static dada::Follower follower[2];
static volatile uint8_t   follow_src[2] = { EF_IN_L, EF_IN_R };
static volatile float     src_val[kModSources] = {};
static volatile float     mod[MT_COUNT] = {};

float SourceValue(int s) { return src_val[s]; }
float Mod(int target) { return mod[target]; }
float ModSemitones(int target) { return mod[target] * 60.f; } // 5 V = 5 octaves

// Same scaling as control() in app.cpp
int LiveValue(int id)
{
    static float shown[P_COUNT] = {};
    float        base = param[id], m = 0.f;
    if (id < P_GLOBAL) {
        const int slot = id / SP_STRIDE;
        switch (id % SP_STRIDE) {
            case SP_TUNE: m = (ModSemitones(MT_TUNE_ALL) + ModSemitones(MT_TUNE + slot)) * 100.f; break;
            case SP_DECAY: m = (mod[MT_DECAY_ALL] + mod[MT_DECAY + slot]) * 100.f; break;
            case SP_P1: m = mod[MT_P1 + slot] * 100.f; break;
            case SP_P2: m = mod[MT_P2 + slot] * 100.f; break;
            case SP_LEVEL: m = mod[MT_LEVEL + slot] * 100.f; break;
            case SP_PAN: m = mod[MT_PAN + slot] * 200.f; break;
            case SP_DENS: m = mod[MT_DENS + slot] * 200.f; break;
            default: break;
        }
    }
    else if (id == P_FX1_A || id == P_FX2_A) {
        m    = mod[id == P_FX1_A ? MT_FX1_A : MT_FX2_A] * 100.f;
        base = dada::FxPosition(param[id - 1], param[id]) * 100.f; // exactly on the step
    }
    else if (id == P_FX1_B || id == P_FX2_B) m = mod[id == P_FX1_B ? MT_FX1_B : MT_FX2_B] * 100.f;
    if (m == 0.f) return param[id];

    const ParamDef& d    = Def(id);
    const bool      tune = d.type == T_TUNE;
    float           x    = base + m;
    bool            end  = false;
    if (!tune) {
        end = x <= (float)d.min || x >= (float)d.max;
        x   = std::clamp(x, (float)d.min, (float)d.max);
    }
    // the noise of a CV input should not make the last digit flicker
    if (end || std::fabs(x - shown[id]) > (tune ? 2.5f : 0.75f)) shown[id] = x;
    return (int)std::lround(shown[id]);
}

static volatile bool gate_state[MT_COUNT] = {};
bool ModGate(int target) { return gate_state[target]; }

void InitModulation(float callback_rate)
{
    for (auto& l : lfo) l.Init(callback_rate);
}

// Main loop: follower settings (no exp() in the audio callback)
void Apply()
{
    static int16_t last[6] = { -1, -1, -1, -1, -1, -1 };
    for (int f = 0; f < 2; f++) {
        const int o = f * 3;
        follow_src[f] = (uint8_t)param[P_EF1_SRC + o];
        if (last[o + 1] != param[P_EF1_SPD + o]) {
            last[o + 1] = param[P_EF1_SPD + o];
            follower[f].set_speed(last[o + 1] * 0.01f);
        }
        if (last[o + 2] != param[P_EF1_GAIN + o]) {
            last[o + 2] = param[P_EF1_GAIN + o];
            follower[f].set_amp(last[o + 2] * 0.01f);
        }
    }
}

void ProcessFollowers(const float* in_l, const float* in_r, const float* out_l, const float* out_r, size_t n)
{
    for (int f = 0; f < 2; f++) {
        const float* s = in_l;
        switch (follow_src[f]) {
            case EF_IN_R:  s = in_r; break;
            case EF_OUT_L: s = out_l; break;
            case EF_OUT_R: s = out_r; break;
            default: break;
        }
        for (size_t i = 0; i < n; i++) follower[f].process(s[i]);
    }
}

void Process()
{
    float v[3];
    for (int i = 0; i < 3; i++) {
        v[i]   = hw.GetCvValue(i) - cal.offset[i];
        val[i] = v[i];
    }

    // --- Sources ---
    float src[kModSources];
    src[SRC_CV1] = v[0];
    src[SRC_CV2] = v[1];
    src[SRC_CV3] = v[2];

    // CV1 uses the V/Oct calibration
    {
        const float raw   = hw.GetCvValue(0);
        float       volts = (raw - (cal.voct_ok ? cal.voct_zero : cal.offset[0])) / cal.voct_per_volt;
        // without cable a tiny residue of offset/noise remains -> exactly 0. Only 3 cents, because this is a sound source
        if (std::fabs(volts) < 0.03f / 12.f) volts = 0.f;
        src[SRC_CV1] = volts * 0.2f;
    }

    for (int l = 0; l < 2; l++) {
        const int o = l * 3;
        // an LFO without target or with attenuverter 0 is not computed
        if (param[P_LFO1_TGT + 2 * l] == MT_NONE || param[P_LFO1_ATT + 2 * l] == 0) {
            src[SRC_LFO1 + l] = 0.f;
            continue;
        }
        lfo[l].SetWave(param[P_LFO1_WAVE + o]);
        lfo[l].SetFreq(lfo_freq(param[P_LFO1_SPD + o], param[P_LFO1_RNG + o]));
        src[SRC_LFO1 + l] = lfo[l].Bipolar(); // both directions
    }
    // the envelope followers always run, so that the meters help to set SOURCE and GAIN
    for (int f = 0; f < 2; f++) src[SRC_EF1 + f] = follower[f].value();

    // --- Sum per target (at 100 %: +-5 V or full LFO swing = +-1) ---
    float sum[MT_COUNT] = {};
    for (int s = 0; s < kModSources; s++) {
        const int   tgt  = param[P_CV1_TGT + 2 * s];
        const bool  tune = tgt == MT_TUNE_ALL || (tgt >= MT_TUNE && tgt < MT_TUNE + kSlots);
        const float att = param[P_CV1_ATT + 2 * s] * 0.01f;
        // TUNE: square curve for fine vibrato, 100 % = 1 V per octave
        const float x   = src[s] * (tune ? att * std::fabs(att) : att);
        src_val[s]    = s >= SRC_EF1 ? src[s] : x; // display: followers before, all others after the attenuator
        if (tgt > MT_NONE && tgt < MT_COUNT) {
            sum[tgt] += x;
        }
    }
    for (int t = 0; t < MT_COUNT; t++) {
        mod[t] = std::clamp(sum[t], -1.6f, 1.6f); // +-8 V
    }
    for (int t = MT_RESET; t < MT_COUNT; t++) gate_state[t] = gate_state[t] ? sum[t] > 0.1f : sum[t] > 0.2f;
}

float Measure(int i)
{
    constexpr int kCount = 64;
    float sum = 0.f;
    for (int n = 0; n < kCount; n++) {
        sum += hw.GetCvValue(i);
        System::Delay(2);
    }
    return sum / kCount;
}

static void store(const Calibration& c)
{
    cal = c;
    if (!storage) return;
    storage->GetSettings() = c;
    storage->Save();
}

void SaveOffsets(const float off[3])
{
    Calibration c = cal;
    c.magic = kMagic;
    for (int i = 0; i < 3; i++) c.offset[i] = off[i];
    store(c);
}

bool SaveVoct(const float off[3], float at_1v, float at_3v)
{
    const float per = (at_3v - at_1v) * 0.5f;
    if (!std::isfinite(per) || std::fabs(per) < 0.1f || std::fabs(per) > 0.35f) return false;
    Calibration c = cal;
    c.magic = kMagic;
    for (int i = 0; i < 3; i++) c.offset[i] = off[i];
    c.voct_per_volt = per;
    c.voct_zero     = at_1v - per;
    c.voct_ok       = 1;
    store(c);
    return true;
}

} // namespace cv
} // namespace app
