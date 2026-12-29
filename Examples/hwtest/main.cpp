// WYATT hwtest
// Hardware test for the WYATT Eurorack module (https://github.com/maasijam/WYATT): buttons, encoders, pots, LED, CV and gate
// inputs, audio, MIDI, SD card, memory and display.
//
// Copyright (c) 2026 maasijam, MIT License
#include "analog.h"
#include "app.h"
#include "card.h"
#include "memory.h"
#include "midi_test.h"
#include "ui.h"

using namespace daisy;

namespace app {

wyatt::DaisyWyatt hw;
ILI9341UiDriver   tft;
const char* const kVersion = "v 2.1";

const char* const kItemNames[IT_COUNT] = { "BUTTONS", "ENCODERS", "POTS", "LED", "CV IN", "GATE IN", "AUDIO IN",
                                           "AUDIO OUT", "MIDI IN", "MIDI OUT", "SD CARD", "SDRAM", "FLASH", "DISPLAY" };
const char* const kStateNames[3]       = { "OPEN", "OK", "ERROR" };

static State states_[IT_COUNT] = {};
State        GetState(int item) { return states_[item]; }
void         SetState(int item, State state) { states_[item] = state; }

} // namespace app

#ifndef TEST
alignas(4) static uint8_t DMA_BUFFER_MEM_SECTION frame_buffer[ILI9341UiDriver::kBufferSize];

int main(void)
{
    using namespace app;
    hw.Init(true);
    hw.SetAudioBlockSize(48); // 1 ms, see analog.cpp
    hw.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
    tft.Init(frame_buffer);

    analog::Start();
    midi::Start();
    ui::Render();
    tft.Update();
    card::Mount(); // after the first picture, a missing card takes a moment

    while (true) {
        ui::ProcessInput();
        midi::Process();
        analog::Process();
        card::Process();
        memory::Process();
        ui::UpdateLed();
        if (tft.IsRender()) {
            ui::Render();
            tft.Update();
        }
        hw.DelayMs(1);
    }
}
#endif
