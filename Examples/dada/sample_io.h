// WYATT dada - percussion samples from the SD card, folder /percsamples
//
// WAV with 16/24/32 bit or 32 bit float, mono or stereo (mixed to mono), any sample rate, up to 12 seconds.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "params.h"

namespace app {
namespace sd {

static constexpr const char* kDir     = "/percsamples";
static constexpr int         kPathLen = 64;   // file name including one subfolder
static constexpr int         kMaxFiles = 1000;

bool Init();
void Rescan();

int         Count();
const char* File(int i);              // "kicks/kick 01.wav"
int         Find(const char* path);   // -1 = not there

// Loads a file for a slot, in the background. A newer request replaces an older one
void Load(int slot, const char* path);
bool Loading(int slot);
bool Busy();
const char* Path(int slot);           // file of the slot, "" = none
void Clear(int slot);

// Waveform for the display: peak 0..127 of each part
static constexpr int kOverview = 128;
const uint8_t* Overview(int slot);
float          Seconds(int slot);

// Main loop: works at most budget_ms per call
void Process(uint32_t budget_ms);

const char* message();
bool        message_is_error();

} // namespace sd
} // namespace app
