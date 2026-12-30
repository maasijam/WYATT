// WYATT grainstorm - glue between hardware, engine and UI
#pragma once

#include "daisy_wyatt.h"
#include "Tft/ili9341_ui_driver.hpp"
#include "common/tft_lib.h"
#include "grain_engine.h"
#include "params.h"

namespace app {

extern wyatt::DaisyWyatt   hw;
extern ILI9341UiDriver     tft;
extern tftlib::Tft_lib     tft_lib;
extern gs::Engine          engine;
extern daisy::CpuLoadMeter cpu_meter;

// Pots: Pot1 = Pitch, Pot2 = Length, Pot3 = Position, Pot4 = Density
enum PotId : uint8_t { POT_PITCH, POT_LENGTH, POT_POSITION, POT_DENSITY, POT_COUNT };

// Pot values from preset / MIDI: valid until the pot is moved
void  SetPotOverride(int pot, float value);
bool  PotOverridden(int pot);
float PotValue(int pot);   // effective value without modulation

// Single events from buttons and MIDI, executed in the audio callback
void RequestRec();
void RequestGrain();

// Clock at the gate input (CLK) in BPM, 0 = no clock
float ClockBpm();

// Block peaks for the level meters (input after IN LVL)
struct Levels { float in, out_l, out_r; };
Levels GetLevels();

void InitEngine();
void AudioCallback(daisy::AudioHandle::InputBuffer  in,
                   daisy::AudioHandle::OutputBuffer out,
                   size_t                           size);

} // namespace app
