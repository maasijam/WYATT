// WYATT dada - list of the sounds: names, what the three parameters do, defaults
#pragma once

#include <stdint.h>
#include "params.h"

namespace app {

// The number is stored in presets: only append
enum Sound : uint8_t {
    SND_SAMPLE,
    SND_BD808, SND_BD909, SND_SD808, SND_SD909, SND_HH808, SND_HHRING, // Plaits: drums
    SND_PK_BD, SND_PK_SD, SND_PK_HH, SND_PK_FM,                        // Peaks
    SND_FM, SND_MODAL, SND_STRING, SND_PARTICLE, SND_NOISE,            // Plaits: engines that make good percussion
    kSounds
};

extern const char* const kSoundNames[kSounds]; // up to 9 characters
const char* SoundTitle(int sound);             // full name
const char* SoundLabel(int sound, int n);      // label of parameter 1..3 (n = 0..2)

// Default values of SP_MODEL .. SP_COLOR
const int16_t* SoundPreset(int sound);
// Sets a sound and its default values (level, pan and sends stay)
void SetSound(int slot, int sound);

// Part of a drum kit, for the dice and for DENSITY
enum Role : uint8_t { ROLE_BD, ROLE_SD, ROLE_HH, ROLE_PERC, kRoles };
// Sounds that fit to a part
const uint8_t* RoleSounds(int role, int* count);

} // namespace app
