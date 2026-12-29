// WYATT dada - pattern data: eight patterns with four tracks of up to 16 steps
#pragma once

#include <stdint.h>
#include "params.h"

namespace app {

static constexpr int kSteps    = 16;
static constexpr int kPatterns = 8;

// Conditions like in the sequencer of the performer (westlicht)
enum Condition : uint8_t {
    C_ALWAYS, C_FILL, C_NOT_FILL, C_PRE, C_NOT_PRE, C_FIRST, C_NOT_FIRST,
    C_1_2, C_2_2, C_1_3, C_2_3, C_3_3, C_1_4, C_2_4, C_3_4, C_4_4,
    C_COUNT
};
extern const char* const kConditionNames[C_COUNT];

static constexpr int kMaxRoll = 4, kMaxNudge = 40, kMaxStepTune = 24;

struct Step {
    uint8_t chance; // 0 = off, 100 = on, between: random
    uint8_t accent; // 1..100
    uint8_t roll;   // hits per step, 1..4
    uint8_t cond;   // Condition
    int8_t  nudge;  // percent of the step length, -40..40
    int8_t  tune;   // semitones, -24..24
};

enum Speed : uint8_t { SPEED_4, SPEED_8, SPEED_8T, SPEED_16, SPEED_16T, SPEED_32, SPEED_COUNT };
extern const char* const kSpeedNames[SPEED_COUNT];
static constexpr int     kPpq = 96; // ticks per quarter note
extern const uint8_t     kSpeedTicks[SPEED_COUNT];

struct Track {
    uint8_t length; // 1..16
    uint8_t speed;  // Speed
    uint8_t reserved[2];
    Step    step[kSteps];
};

struct Pattern {
    Track track[kSlots];
};

extern Pattern pattern[kPatterns];

inline Step DefaultStep() { return { 0, 75, 1, C_ALWAYS, 0, 0 }; }
void        ClearTrack(Track& t); // length 16, 1/16
void        ClearPattern(Pattern& p);
void        RotateTrack(Track& t, int steps); // within its length
void        SanitizePattern(Pattern& p);      // e.g. from a preset

// DENSITY: what a track sounds like, without changing it
//   below 0: steps are left out, the least important first. Above 0: quiet hits fill the gaps, the most common steps of
//   the grooves first
struct Mask {
    uint16_t on;    // steps of the pattern that remain
    uint16_t ghost; // additional steps
};
Mask ComputeMask(const Track& t, int role, float density); // density -1..1

} // namespace app
