// WYATT grainstorm - parameter table
#include "params.h"

namespace app {

static const char* const kGateLabels[]     = { "REC", "GRAIN", "CLK", "OFF" };
static const char* const kTgtLabels[]      = { "---", "PITCH", "LENGTH", "POSITION", "DENSITY", "COUNT", "SPLAY", "JITTER",
                                               "SCAN", "RND PAN", "RND OCT", "REVERB", "RV TIME", "RV DAMP", "RV HPF" };
static const char* const kLfoWaveLabels[]  = { "SINE", "TRI", "SAW", "RAMP", "SQR", "S&H", "SMOOTH" };
static const char* const kLfoRangeLabels[] = { "SLOW", "MED", "FAST", "SYNC" };
static const char* const kEfSrcLabels[]    = { "IN L", "IN R", "OUT L", "OUT R" };
static_assert(sizeof(kGateLabels) / sizeof(kGateLabels[0]) == GATE_COUNT, "gate labels");
static_assert(sizeof(kTgtLabels) / sizeof(kTgtLabels[0]) == MT_COUNT, "target labels");

const ParamDef kParams[P_COUNT] = {
    { "COUNT",     0,  100, 100, T_PERCENT, nullptr },
    { "SPLAY",     0,  100,  50, T_PERCENT, nullptr },
    { "JITTER",    0,  100,   0, T_PERCENT, nullptr },
    { "SCAN",      0,  100,   0, T_PERCENT, nullptr },
    { "RND PAN",   0,  100, 100, T_PERCENT, nullptr },
    { "RND OCT",   0,  100,   0, T_PERCENT, nullptr },
    { "WINDOW",    0,  100,   0, T_WINDOW,  nullptr },
    { "REVERB",    0,  100,   0, T_PERCENT, nullptr },
    { "GATE IN",   0, GATE_COUNT - 1, GATE_OFF, T_ENUM, kGateLabels },
    { "CV1",       0, MT_COUNT - 1, MT_NONE, T_ENUM, kTgtLabels },
    { "CV1 ATT",   0,  100,   0, T_PERCENT, nullptr },
    { "CV2",       0, MT_COUNT - 1, MT_NONE, T_ENUM, kTgtLabels },
    { "CV2 ATT",   0,  100,   0, T_PERCENT, nullptr },
    { "CV3",       0, MT_COUNT - 1, MT_NONE, T_ENUM, kTgtLabels },
    { "CV3 ATT",   0,  100,   0, T_PERCENT, nullptr },
    { "LFO1",      0, MT_COUNT - 1, MT_NONE, T_ENUM, kTgtLabels },
    { "LFO1 ATT",  0,  100,   0, T_PERCENT, nullptr },
    { "LFO2",      0, MT_COUNT - 1, MT_NONE, T_ENUM, kTgtLabels },
    { "LFO2 ATT",  0,  100,   0, T_PERCENT, nullptr },
    { "EF1",       0, MT_COUNT - 1, MT_NONE, T_ENUM, kTgtLabels },
    { "EF1 ATT",   0,  100,   0, T_PERCENT, nullptr },
    { "EF2",       0, MT_COUNT - 1, MT_NONE, T_ENUM, kTgtLabels },
    { "EF2 ATT",   0,  100,   0, T_PERCENT, nullptr },
    { "WAVE",      0,    6,   0, T_ENUM,    kLfoWaveLabels },
    { "SPEED",     0,  100,  40, T_PERCENT, nullptr },
    { "RANGE",     0,    3,   1, T_ENUM,    kLfoRangeLabels },
    { "WAVE",      0,    6,   1, T_ENUM,    kLfoWaveLabels },
    { "SPEED",     0,  100,  40, T_PERCENT, nullptr },
    { "RANGE",     0,    3,   0, T_ENUM,    kLfoRangeLabels },
    { "SOURCE",    0, EF_COUNT - 1, EF_IN_L, T_ENUM, kEfSrcLabels },
    { "SPEED",     0,  100,  30, T_PERCENT, nullptr },
    { "GAIN",      0,  100,  50, T_PERCENT, nullptr },
    { "SOURCE",    0, EF_COUNT - 1, EF_OUT_L, T_ENUM, kEfSrcLabels },
    { "SPEED",     0,  100,  30, T_PERCENT, nullptr },
    { "GAIN",      0,  100,  50, T_PERCENT, nullptr },
    { "TIME",      0,  100,  85, T_PERCENT, nullptr },
    { "DAMP",      0,  100,  70, T_PERCENT, nullptr },
    { "HPF",       0,  100,  15, T_PERCENT, nullptr },
    { "IN LVL",    0,  100, 100, T_PERCENT, nullptr },
    { "OUT LVL",   0,  100, 100, T_PERCENT, nullptr },
};

int16_t param[P_COUNT];

int16_t ClampParam(uint8_t id, int value)
{
    auto& d = kParams[id];
    if (value < d.min) value = d.min;
    if (value > d.max) value = d.max;
    return static_cast<int16_t>(value);
}

int TargetOf(uint8_t id)
{
    switch (id) {
        case P_COUNT_PTS: return MT_COUNT_PTS;
        case P_SPLAY:     return MT_SPLAY;
        case P_JITTER:    return MT_JITTER;
        case P_SCAN:      return MT_SCAN;
        case P_RND_PAN:   return MT_RND_PAN;
        case P_RND_OCT:   return MT_RND_OCT;
        case P_REVERB:    return MT_REVERB;
        case P_RV_TIME:   return MT_RV_TIME;
        case P_RV_DAMP:   return MT_RV_DAMP;
        case P_RV_HPF:    return MT_RV_HPF;
        default:          return MT_NONE;
    }
}

} // namespace app
