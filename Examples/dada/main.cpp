// WYATT dada
// Drum machine with four slots (samples, drum sounds of Mutable Instruments Plaits and Peaks), step sequencer and random
// generator for the WYATT Eurorack module (https://github.com/maasijam/WYATT).
//
// MIT License, see LICENSE. Third-party code: THIRD_PARTY_LICENSES.md
#include "app.h"
#include "cv.h"
#include "midi_map.h"
#include "preset.h"
#include "sample_io.h"
#include "ui.h"
#include "voice.h"

using namespace daisy;
using namespace app;

static const char* kVersion = "v 0.7";

static constexpr uint32_t kFrameBufferSize = 153600; // 320 * 240 * 2
alignas(4) static uint8_t DMA_BUFFER_MEM_SECTION frame_buffer[kFrameBufferSize];

int main(void)
{
    hw.Init(true);
    hw.SetAudioBlockSize(dada::kBlock);
    hw.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);

    tft.Init(frame_buffer);
    tft_lib.Init(&tft);
    if (tft.IsRender()) {
        tft.Fill(COLOR_BLACK);
        tft_lib.RenderSplash("dada", kVersion);
        tft.Update();
    }

    InitEngine();
    cv::Init();
    cv::InitModulation(kControlRate);
    cv::Apply();
    midi::Init();
    sd::Init();
    preset::Init();

    hw.StartAdc();
    for (int i = 0; i < 300; i++) { // splash; read the pots, so that their position is known
        hw.ProcessAnalogControls();
        hw.DelayMs(1);
    }
    if (!preset::LoadLast()) preset::StartKit();
    app::StartAudio();
    midi::StartReceive();

    while (true) {
        ui::ProcessInput();
        midi::Process();
        cv::Apply();
        ui::UpdateLeds();
        if (tft.IsRender()) {
            ui::Render();
            tft.Update();
        }
        sd::Process(4);
        hw.DelayMs(1);
    }
}
