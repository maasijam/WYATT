// WYATT dada - glue between hardware, sequencer, voices, effects and UI
#pragma once

#include "daisy_wyatt.h"
#include "Tft/ili9341_ui_driver.hpp"
#include "common/tft_lib.h"
#include "params.h"
#include "sequencer.h"

namespace app {

extern wyatt::DaisyWyatt   hw;
extern ILI9341UiDriver     tft;
extern tftlib::Tft_lib     tft_lib;
extern daisy::CpuLoadMeter cpu_meter;
extern Sequencer           seq; // only read outside of app.cpp, everything else through the functions below

static constexpr float kControlRate = 1000.f; // CVs, LFOs, pots: every second block

// Panel, MIDI and gates. They take effect at the start of the next audio block
void TogglePlay();
void SetPlay(bool on, bool from_start);
void ResetPosition();
void SelectPattern(int p);
void SetFill(int source, bool on);        // 0 = panel, 1 = MIDI
bool FillActive();
void Trigger(int slot, float velocity);   // by hand or MIDI

void RequestDice();                       // rolls the dice in the main loop
bool TakeDiceRequest();

void SetSlotSample(int slot, const int16_t* data, uint32_t frames, float rate); // returns when the audio code has taken it over

// For the display
struct Levels { float l, r; };
Levels   GetLevels();
float    SlotLevel(int slot);             // peak with decay
uint32_t Hits(int slot);                  // counts the hits
float    SamplePosition(int slot);        // 0..1, -1 = not playing
float    Reduction();                     // compressor, dB

float KnobPosition(int pot);              // 0..1

void InitEngine();
void StartAudio();

} // namespace app
