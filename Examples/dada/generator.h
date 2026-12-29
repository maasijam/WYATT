// WYATT dada - random patterns: grooves, Euclidean rhythms, random steps
#pragma once

#include <stdint.h>
#include "pattern.h"

namespace app {

// Random numbers for everything outside the audio code
uint32_t Rnd();
int      RndInt(int min, int max); // both included
float    RndFloat();               // 0..1
bool     RndChance(float p);
void     RndSeed(uint32_t seed);

// How common a step is for a part in all grooves, 0..255. Used by DENSITY
int StepWeight(int role, int step);

struct DiceOptions {
    int  amount[kSlots]; // share of the steps that are replaced, 0..100
    int  style;          // Style
    int  extras;         // rolls, chances, conditions, micro timing: 0..100
    bool lengths;        // also the lengths of the tracks
};
void DicePattern(Pattern& p, const DiceOptions& o);

} // namespace app
