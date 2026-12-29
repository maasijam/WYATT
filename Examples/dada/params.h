// WYATT dada - parameter definitions
//
// Every slot has the same block of parameters (SlotParam), the global ones follow (ParamId).
// Patterns are not parameters, see pattern.h.
#pragma once

#include <stdint.h>

namespace app {

static constexpr int kSlots = 4;

// Parameters of a slot. Id: SlotId(slot, SlotParam)
enum SlotParam : uint8_t {
    // SOUND page
    SP_MODEL, SP_P1, SP_P2, SP_P3,
    SP_TUNE, SP_PENV, SP_PDEC, SP_CHOKE,
    SP_ATTACK, SP_HOLD, SP_DECAY, SP_COLOR,
    // MIX page
    SP_LEVEL, SP_PAN, SP_FX1, SP_FX2,
    // Pots, SHIFT + encoder push
    SP_DENS, SP_MUTE,
    // RANDOM page: what a dice roll changes
    SP_RND_PAT, SP_RND_SND, SP_RND_MIX,
    SP_COUNT,
    SP_STRIDE = 24 // reserve, so that presets stay valid when something is added
};
constexpr int SlotId(int slot, int sp) { return slot * SP_STRIDE + sp; }

enum ParamId : int16_t {
    P_GLOBAL = kSlots * SP_STRIDE,
    // FX page
    P_FX1_TYPE = P_GLOBAL, P_FX1_A, P_FX1_B, P_FX1_C,
    P_FX2_TYPE, P_FX2_A, P_FX2_B, P_FX2_C,
    P_COMP_THR, P_COMP_RATIO, P_COMP_ATK, P_COMP_REL,
    P_OUT_LVL,
    // RANDOM page
    P_STYLE, P_EXTRAS, P_RND_LEN, P_RND_FX,
    // SETUP page
    P_BPM, P_CLOCK, P_CLKDIV, P_SWING,
    P_CHAIN, P_POLY, P_AUTO, P_SENDS,
    P_POTS, P_POTS_SH,
    // MOD page: gate, modulation sources: target + attenuverter, always in pairs (see ModSource)
    P_GATE,
    P_CV1_TGT,  P_CV1_ATT,
    P_CV2_TGT,  P_CV2_ATT,
    P_CV3_TGT,  P_CV3_ATT,
    P_LFO1_TGT, P_LFO1_ATT,
    P_LFO2_TGT, P_LFO2_ATT,
    P_EF1_TGT,  P_EF1_ATT,
    P_EF2_TGT,  P_EF2_ATT,
    // LFO page
    P_LFO1_WAVE, P_LFO1_SPD, P_LFO1_RNG,
    P_LFO2_WAVE, P_LFO2_SPD, P_LFO2_RNG,
    P_EF1_SRC, P_EF1_SPD, P_EF1_GAIN,
    P_EF2_SRC, P_EF2_SPD, P_EF2_GAIN,
    // from here on only append new parameters at the end (preset format)
    P_COUNT
};
static constexpr int kGlobals = P_COUNT - P_GLOBAL;

enum ParamType : uint8_t {
    T_PERCENT,  // 0..100, bar
    T_BIPOLAR,  // -100..100, bar from the center
    T_TUNE,     // cents, shown in semitones
    T_NUMBER,   // number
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

// What the sound of a slot may become when the dice are rolled
enum RndSound : uint8_t { RS_OFF, RS_TWEAK, RS_DSP, RS_SAMPLE, RS_ANY, RS_COUNT };
enum Style : uint8_t { STYLE_ANY, STYLE_GROOVE, STYLE_EUCLID, STYLE_RANDOM, STYLE_COUNT };
enum FxType : uint8_t { FX_OFF, FX_DELAY, FX_STRING, FX_REVERB, FX_CRUSH, FX_COUNT };
enum ClockSource : uint8_t { CLK_INT, CLK_GATE, CLK_MIDI };
enum SendMode : uint8_t { SEND_POST, SEND_PRE };
enum GateMode : uint8_t { GATE_OFF, GATE_RANDOM, GATE_RESET, GATE_RUN, GATE_FILL, GATE_TRIG1, GATE_TRIG2, GATE_TRIG3, GATE_TRIG4, GATE_COUNT };

// Functions of the pots, always one pot per slot
enum PotMode : uint8_t { PM_DENS, PM_LEVEL, PM_TUNE, PM_DECAY, PM_P1, PM_PAN, PM_FX1, PM_FX2, PM_COUNT };
extern const uint8_t kPotParam[PM_COUNT]; // SlotParam

// Modulation targets. "x4": four in a row, one per slot
enum ModTarget : uint8_t {
    MT_NONE,
    MT_TUNE_ALL, MT_DECAY_ALL,
    MT_TUNE,                      // x4
    MT_DECAY  = MT_TUNE + kSlots, // x4
    MT_P1     = MT_DECAY + kSlots,
    MT_P2     = MT_P1 + kSlots,
    MT_LEVEL  = MT_P2 + kSlots,
    MT_PAN    = MT_LEVEL + kSlots,
    MT_DENS   = MT_PAN + kSlots,
    MT_FX1_A  = MT_DENS + kSlots,
    MT_FX1_B, MT_FX2_A, MT_FX2_B,
    MT_RESET, MT_RANDOM, MT_FILL, // gates: on above 1 V
    MT_TRIG,                      // x4, gates
    MT_COUNT = MT_TRIG + kSlots
};
static constexpr int kModSources = 7;
enum ModSource : uint8_t { SRC_CV1, SRC_CV2, SRC_CV3, SRC_LFO1, SRC_LFO2, SRC_EF1, SRC_EF2 };
enum LfoRange : uint8_t { LFO_SLOW, LFO_MED, LFO_FAST, LFO_SYNC };
static constexpr int kLfoSyncSteps = 10;
enum EfSource : uint8_t { EF_IN_L, EF_IN_R, EF_OUT_L, EF_OUT_R, EF_COUNT };

extern int16_t param[P_COUNT];
inline int16_t& SlotVal(int slot, int sp) { return param[SlotId(slot, sp)]; }

const ParamDef& Def(int id);          // definition, the same for all slots
int16_t         DefaultValue(int id); // depends on the slot
int16_t         ClampParam(int id, int value);

} // namespace app
