// WYATT grainstorm - presets in QSPI flash (10 named slots)
//
// A preset holds all encoder parameters (all pages), the pot values (valid until the pot is moved),
// the MIDI mapping and the sample. A new recording is written to the SD card when the preset is saved.
#pragma once

#include <stdint.h>

namespace app {
namespace preset {

static constexpr int kSlots   = 10;
static constexpr int kNameLen = 12;

enum class State : uint8_t { Idle, Saving, Loading };

void Init();                    // also takes over the settings of version 0.21

bool        Used(int slot);
const char* Name(int slot);
const char* SampleFile(int slot); // file name without folder, "-" = none

bool StartSave(int slot, const char* name);
bool StartLoad(int slot);
bool LoadLast();                // at power-up: the preset loaded or saved last
void Delete(int slot);
void Process();                 // main loop

State       state();
const char* message();
bool        message_is_error();
int         current();          // last loaded / saved preset, -1 = none

} // namespace preset
} // namespace app
