// WYATT grainstorm - parameter definitions (encoder parameters)
#pragma once

#include <stdint.h>

namespace app {

enum ParamId : uint8_t {
    // GRAIN
    P_COUNT_PTS, P_SPLAY, P_JITTER, P_SCAN,
    P_RND_PAN, P_RND_OCT, P_WINDOW, P_REVERB,
    // MOD: gate, modulation sources: target + attenuator, always in pairs (see kModSources)
    P_GATE,
    P_CV1_TGT,  P_CV1_ATT,
    P_CV2_TGT,  P_CV2_ATT,
    P_CV3_TGT,  P_CV3_ATT,
    P_LFO1_TGT, P_LFO1_ATT,
    P_LFO2_TGT, P_LFO2_ATT,
    P_EF1_TGT,  P_EF1_ATT,
    P_EF2_TGT,  P_EF2_ATT,
    // LFO: LFOs and envelope followers
    P_LFO1_WAVE, P_LFO1_SPD, P_LFO1_RNG,
    P_LFO2_WAVE, P_LFO2_SPD, P_LFO2_RNG,
    P_EF1_SRC, P_EF1_SPD, P_EF1_GAIN,
    P_EF2_SRC, P_EF2_SPD, P_EF2_GAIN,
    // SOUND
    P_RV_TIME, P_RV_DAMP, P_RV_HPF,
    P_IN_LVL, P_OUT_LVL,
    // from here on only append new parameters at the end (preset format)
    P_COUNT
};

enum ParamType : uint8_t {
    T_PERCENT,  // 0..100, bar display
    T_WINDOW,   // 0..100, shape of the grain window
    T_ENUM      // text labels
};

struct ParamDef {
    const char*        label;
    int16_t            min;
    int16_t            max;
    int16_t            def;
    ParamType          type;
    const char* const* labels;
};

// Modulation targets (CV1-3, LFO1/2, EF1/2)
enum ModTarget : uint8_t {
    MT_NONE,
    MT_PITCH, MT_LENGTH, MT_POSITION, MT_DENSITY,
    MT_COUNT_PTS, MT_SPLAY, MT_JITTER, MT_SCAN,
    MT_RND_PAN, MT_RND_OCT, MT_REVERB,
    MT_RV_TIME, MT_RV_DAMP, MT_RV_HPF,
    MT_COUNT
};
static constexpr int kModSources = 7; // CV1, CV2, CV3, LFO1, LFO2, EF1, EF2
enum ModSource : uint8_t { SRC_CV1, SRC_CV2, SRC_CV3, SRC_LFO1, SRC_LFO2, SRC_EF1, SRC_EF2 };
enum LfoRange : uint8_t { LFO_SLOW, LFO_MED, LFO_FAST, LFO_SYNC };
static constexpr int kLfoSyncSteps = 10;

// Function of the gate input. OFF is the last one, so that the values in older presets stay valid
enum GateMode : uint8_t { GATE_REC, GATE_GRAIN, GATE_CLK, GATE_OFF, GATE_COUNT };

// Envelope follower sources
enum EfSource : uint8_t { EF_IN_L, EF_IN_R, EF_OUT_L, EF_OUT_R, EF_COUNT };

extern const ParamDef kParams[P_COUNT];
extern int16_t        param[P_COUNT];

int16_t ClampParam(uint8_t id, int value);
int     TargetOf(uint8_t id); // modulation target that belongs to a parameter, MT_NONE = none

} // namespace app
