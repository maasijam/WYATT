// WYATT dada - parameter tables
#include "params.h"
#include "sounds.h"

namespace app {

template <typename T, int N> static constexpr int count(T (&)[N]) { return N; }

static const char* const kOnOff[]        = { "OFF", "ON" };
static const char* const kChokeLabels[]  = { "OFF", "GROUP A", "GROUP B" };
static const char* const kRndSnd[]       = { "OFF", "TWEAK", "DSP", "SAMPLE", "ANY" };
static const char* const kFxLabels[]     = { "OFF", "DELAY", "STRING", "REVERB", "CRUSH" };
static const char* const kRatioLabels[]  = { "1:1", "1.5:1", "2:1", "4:1", "8:1", "20:1" };
static const char* const kStyleLabels[]  = { "ANY", "GROOVE", "EUCLID", "RANDOM" };
static const char* const kClockLabels[]  = { "INT", "GATE", "MIDI" };
static const char* const kClkDivLabels[] = { "1/4", "1/8", "1/16", "24 PPQ" };
static const char* const kChainLabels[]  = { "OFF", "2 PAT", "4 PAT", "8 PAT" };
static const char* const kBarLabels[]    = { "OFF", "1 BAR", "2 BARS", "4 BARS", "8 BARS" };
static const char* const kSendLabels[]   = { "POST", "PRE" };
static const char* const kPotLabels[]    = { "DENSITY", "LEVEL", "TUNE", "DECAY", "PARAM 1", "PAN", "FX1 SEND", "FX2 SEND" };
static const char* const kGateLabels[]   = { "OFF", "RANDOM", "RESET", "RUN", "FILL", "TRIG 1", "TRIG 2", "TRIG 3", "TRIG 4" };
#define X4(s) "1 " s, "2 " s, "3 " s, "4 " s
static const char* const kTgtLabels[] = { "---", "TUNE ALL", "DECAY ALL", X4("TUNE"), X4("DECAY"), X4("PARAM 1"),
                                          X4("PARAM 2"), X4("LEVEL"), X4("PAN"), X4("DENSITY"), "FX1 A", "FX1 B",
                                          "FX2 A", "FX2 B", "RESET", "RANDOM", "FILL", X4("TRIG") };
#undef X4
static const char* const kLfoWaveLabels[]  = { "SINE", "TRI", "SAW", "RAMP", "SQR", "S&H", "SMOOTH" };
static const char* const kLfoRangeLabels[] = { "SLOW", "MED", "FAST", "SYNC" };
static const char* const kEfSrcLabels[]    = { "IN L", "IN R", "OUT L", "OUT R" };
static_assert(count(kRndSnd) == RS_COUNT, "random sound labels");
static_assert(count(kFxLabels) == FX_COUNT, "fx labels");
static_assert(count(kStyleLabels) == STYLE_COUNT, "style labels");
static_assert(count(kPotLabels) == PM_COUNT, "pot labels");
static_assert(count(kGateLabels) == GATE_COUNT, "gate labels");
static_assert(count(kTgtLabels) == MT_COUNT, "target labels");

const uint8_t kPotParam[PM_COUNT] = { SP_DENS, SP_LEVEL, SP_TUNE, SP_DECAY, SP_P1, SP_PAN, SP_FX1, SP_FX2 };

static const ParamDef kSlotDefs[] = {
    { "SOUND",      0, kSounds - 1, SND_BD808, T_ENUM, kSoundNames },
    { "PARAM 1",    0,  100,  50, T_PERCENT, nullptr }, // labels, defaults: see sounds.cpp
    { "PARAM 2",    0,  100,  50, T_PERCENT, nullptr },
    { "PARAM 3",    0,  100,   0, T_PERCENT, nullptr },
    { "TUNE",   -1200, 1200,   0, T_TUNE,    nullptr },
    { "PITCH ENV", -100, 100,  0, T_BIPOLAR, nullptr },
    { "P.DECAY",    0,  100,  30, T_PERCENT, nullptr },
    { "CHOKE",      0,    2,   0, T_ENUM,    kChokeLabels },
    { "ATTACK",     0,  100,   0, T_PERCENT, nullptr },
    { "HOLD",       0,  100,   0, T_PERCENT, nullptr },
    { "DECAY",      0,  100,  50, T_PERCENT, nullptr },
    { "COLOR",      0,  100, 100, T_PERCENT, nullptr },
    { "LEVEL",      0,  100,  75, T_PERCENT, nullptr },
    { "PAN",     -100,  100,   0, T_BIPOLAR, nullptr },
    { "FX1",        0,  100,   0, T_PERCENT, nullptr },
    { "FX2",        0,  100,   0, T_PERCENT, nullptr },
    { "DENSITY", -100,  100,   0, T_BIPOLAR, nullptr },
    { "MUTE",       0,    1,   0, T_ENUM,    kOnOff },
    { "PATTERN",    0,  100, 100, T_PERCENT, nullptr },
    { "SOUND",      0, RS_COUNT - 1, RS_ANY, T_ENUM, kRndSnd },
    { "PAN+FX",     0,    1,   1, T_ENUM,    kOnOff },
};
static_assert(count(kSlotDefs) == SP_COUNT, "slot parameter table");
static const ParamDef kUnused = { "", 0, 0, 0, T_NUMBER, nullptr };

static const ParamDef kGlobalDefs[] = {
    { "FX1",        0, FX_COUNT - 1, FX_DELAY, T_ENUM, kFxLabels },
    { "A",          0,  100,  64, T_PERCENT, nullptr }, // labels: see FxLabel(). Defaults like kFxDefaults
    { "B",          0,  100,  40, T_PERCENT, nullptr },
    { "C",          0,  100,  60, T_PERCENT, nullptr },
    { "FX2",        0, FX_COUNT - 1, FX_REVERB, T_ENUM, kFxLabels },
    { "A",          0,  100,  45, T_PERCENT, nullptr },
    { "B",          0,  100,  60, T_PERCENT, nullptr },
    { "C",          0,  100,   0, T_PERCENT, nullptr },
    { "THRESH",   -40,    0, -12, T_NUMBER,  nullptr },
    { "RATIO",      0,    5,   3, T_ENUM,    kRatioLabels },
    { "ATTACK",     0,  100,  40, T_PERCENT, nullptr },
    { "RELEASE",    0,  100,  40, T_PERCENT, nullptr },
    { "OUT LVL",    0,  100,  80, T_PERCENT, nullptr },
    { "STYLE",      0, STYLE_COUNT - 1, STYLE_ANY, T_ENUM, kStyleLabels },
    { "EXTRAS",     0,  100,  30, T_PERCENT, nullptr },
    { "LENGTH",     0,    1,   0, T_ENUM,    kOnOff },
    { "FX",         0,    1,   0, T_ENUM,    kOnOff },
    { "BPM",       30,  300, 120, T_NUMBER,  nullptr },
    { "CLOCK",      0,    2, CLK_INT, T_ENUM, kClockLabels },
    { "CLOCK IN",   0,    3,   2, T_ENUM,    kClkDivLabels },
    { "SWING",     50,   75,  50, T_NUMBER,  nullptr },
    { "CHAIN",      0,    3,   0, T_ENUM,    kChainLabels },
    { "RESYNC",     0,    4,   0, T_ENUM,    kBarLabels },
    { "AUTO RND",   0,    4,   0, T_ENUM,    kBarLabels },
    { "SENDS",      0,    1, SEND_POST, T_ENUM, kSendLabels },
    { "POTS",       0, PM_COUNT - 1, PM_DENS, T_ENUM, kPotLabels },
    { "SH+POTS",    0, PM_COUNT - 1, PM_LEVEL, T_ENUM, kPotLabels },
    { "GATE IN",    0, GATE_COUNT - 1, GATE_OFF, T_ENUM, kGateLabels },
#define SOURCE(name) { name, 0, MT_COUNT - 1, MT_NONE, T_ENUM, kTgtLabels }, { name " ATT", -100, 100, 0, T_BIPOLAR, nullptr }
    SOURCE("CV1"), SOURCE("CV2"), SOURCE("CV3"), SOURCE("LFO1"), SOURCE("LFO2"), SOURCE("EF1"), SOURCE("EF2"),
#undef SOURCE
    { "WAVE",       0,    6,   0, T_ENUM,    kLfoWaveLabels },
    { "SPEED",      0,  100,  40, T_PERCENT, nullptr },
    { "RANGE",      0,    3,   1, T_ENUM,    kLfoRangeLabels },
    { "WAVE",       0,    6,   1, T_ENUM,    kLfoWaveLabels },
    { "SPEED",      0,  100,  40, T_PERCENT, nullptr },
    { "RANGE",      0,    3,   0, T_ENUM,    kLfoRangeLabels },
    { "SOURCE",     0, EF_COUNT - 1, EF_IN_L, T_ENUM, kEfSrcLabels },
    { "SPEED",      0,  100,  30, T_PERCENT, nullptr },
    { "GAIN",       0,  100,  50, T_PERCENT, nullptr },
    { "SOURCE",     0, EF_COUNT - 1, EF_IN_R, T_ENUM, kEfSrcLabels },
    { "SPEED",      0,  100,  30, T_PERCENT, nullptr },
    { "GAIN",       0,  100,  50, T_PERCENT, nullptr },
};
static_assert(count(kGlobalDefs) == kGlobals, "global parameter table");

int16_t param[P_COUNT];

const ParamDef& Def(int id)
{
    if (id >= P_GLOBAL) return kGlobalDefs[id - P_GLOBAL];
    const int sp = id % SP_STRIDE;
    return sp < SP_COUNT ? kSlotDefs[sp] : kUnused;
}

int16_t DefaultValue(int id)
{
    if (id >= P_GLOBAL) return Def(id).def;
    static const uint8_t kModel[kSlots] = { SND_BD808, SND_SD909, SND_HH808, SND_FM };
    static const int8_t  kPan[kSlots]   = { 0, 0, 20, -25 };
    static const uint8_t kFx2[kSlots]   = { 0, 15, 5, 30 };
    const int slot = id / SP_STRIDE, sp = id % SP_STRIDE;
    switch (sp) {
        case SP_MODEL: return kModel[slot];
        case SP_PAN: return kPan[slot];
        case SP_FX2: return kFx2[slot];
        default: break;
    }
    // sound parameters: default of the sound the slot is set to
    const int16_t* p = SoundPreset(ClampParam(SlotId(slot, SP_MODEL), SlotVal(slot, SP_MODEL)));
    if (sp <= SP_COLOR && sp != SP_CHOKE) return p[sp];
    return Def(id).def;
}

int16_t ClampParam(int id, int value)
{
    const auto& d = Def(id);
    if (value < d.min) value = d.min;
    if (value > d.max) value = d.max;
    return static_cast<int16_t>(value);
}

} // namespace app
