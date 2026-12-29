// WYATT dada - presets in QSPI flash (10 named slots)
//
// A preset holds all parameters, the eight patterns, the names of the sample files and the MIDI mapping.
#pragma once

#include <stdint.h>

namespace app {
namespace preset {

static constexpr int kSlots   = 10;
static constexpr int kNameLen = 12;

void Init();
void StartKit(); // a simple beat, as long as there is no preset

bool        Used(int slot);
const char* Name(int slot);
int         Bpm(int slot);
int         Samples(int slot); // number of slots with a sample

bool Save(int slot, const char* name);
bool Load(int slot);
bool LoadLast();                // at power-up: the preset loaded or saved last
void Delete(int slot);

const char* message();
bool        message_is_error();
int         current();          // last loaded / saved preset, -1 = none

} // namespace preset
} // namespace app
