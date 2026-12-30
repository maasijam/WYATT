// WYATT grainstorm
// Granular synth / effect for the WYATT Eurorack module (https://github.com/maasijam/WYATT),
// ported from Grainwaves (https://github.com/TurpinL/Grainwaves).
#include "app.h"
#include "cv.h"
#include "midi_map.h"
#include "preset.h"
#include "sample_io.h"
#include "ui.h"

using namespace daisy;
using namespace app;

static const char* kVersion = "v 0.42";

static constexpr uint32_t kFrameBufferSize = 153600; // 320 * 240 * 2
static uint8_t DMA_BUFFER_MEM_SECTION frame_buffer[kFrameBufferSize];

int main(void)
{
    hw.Init(true);
    hw.SetAudioBlockSize(48); // 1 kHz: gate, LFOs, modulation
    hw.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);

    tft.Init(frame_buffer);
    tft_lib.Init(&tft);
    if (tft.IsRender()) {
        tft.Fill(COLOR_BLACK);
        tft_lib.RenderSplash("grainstorm", kVersion);
        tft.Update();
    }

    InitEngine();
    cv::Init();
    cv::InitModulation(hw.AudioSampleRate() / 48.f);
    cv::Apply();
    midi::Init();
    preset::Init();
    sd::Init();

    hw.StartAdc();
    hw.StartAudio(AudioCallback);
    midi::StartReceive();
    hw.DelayMs(500);    // splash, pots settle
    preset::LoadLast(); // values stay until a pot is moved

    while (true) {
        ui::ProcessInput();
        midi::Process();
        cv::Apply();
        sd::Process(12);
        preset::Process();
        ui::UpdateLeds();
        if (tft.IsRender()) {
            ui::Render();
            tft.Update();
        }
        hw.DelayMs(1);
    }
}
