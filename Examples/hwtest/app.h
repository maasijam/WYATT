// WYATT hwtest - things that all parts use
#pragma once

#include "daisy_wyatt.h"
#include "Tft/ili9341_ui_driver.hpp"
#include "grays.h"

extern FontDef Font_9x14; // oled_font_9x14.c (X11 9x15 Fixed, Public Domain)

namespace app {

using W = wyatt::DaisyWyatt;

extern wyatt::DaisyWyatt hw;
extern ILI9341UiDriver   tft;
extern const char* const kVersion;

// What is tested
enum Item
{
    IT_BUTTONS, IT_ENCODERS, IT_POTS, IT_LED, IT_CV, IT_GATE, IT_AUDIO_IN,
    IT_AUDIO_OUT, IT_MIDI_IN, IT_MIDI_OUT, IT_SD, IT_SDRAM, IT_FLASH, IT_DISPLAY,
    IT_COUNT
};

enum State : uint8_t { OPEN, OK, FAIL };

extern const char* const kItemNames[IT_COUNT];
extern const char* const kStateNames[3];

State GetState(int item);
void  SetState(int item, State state);

// State of a test that runs in small steps, so that the display and the buttons keep working
enum class Run : uint8_t { IDLE, RUNNING, DONE };

} // namespace app
