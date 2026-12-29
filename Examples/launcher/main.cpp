// WYATT launcher
// Shows the firmware files of the SD card at power-up and starts the selected one.
// The launcher is flashed once like a normal firmware, the files are in /firmware on the card.
#include "daisy_wyatt.h"
#include "fw_store.h"
#include "launch.h"
#include "menu_view.h"
#include "tft.h"
#include <algorithm>

using namespace daisy;
using namespace wyatt;

static const char* kVersion = "v 0.3";

static constexpr uint32_t kAutostartMs     = 5000;
static constexpr uint32_t kFrameBufferSize = 153600; // 320 * 240 * 2
static uint8_t DMA_BUFFER_MEM_SECTION frame_buffer[kFrameBufferSize];

static DaisyWyatt hw;
ILI9341UiDriver   tft;

static int         sel       = 0;
static int         first_row = 0;
static bool        autostart = false;
static uint32_t    auto_t0   = 0;
static const char* message   = "";
static bool        is_error  = false;
static const char* loading   = "";

static void wait_display()
{
    while (!tft.IsRender()) hw.DelayMs(1);
}

static void progress(const char* text, int percent)
{
    wait_display();
    view::DrawProgress(loading, text, percent);
    tft.Update();
}

static void set_message(const char* text, bool error)
{
    message  = text;
    is_error = error;
}

static void rescan()
{
    store::Scan();
    sel       = std::max(0, store::LastUsed());
    first_row = 0;
    set_message(store::CardMessage(), store::CardMessage()[0] != 0);
    if (!launch::Supported()) set_message("Needs Daisy bootloader v6", true);
}

static void start(int i)
{
    static char name[fw::kNameLen];
    std::strcpy(name, store::Get(i).name);
    loading = name;
    if (!launch::Supported()) return;

    const char* err = store::Load(i, progress);
    if (err) {
        set_message(err, true);
        return;
    }
    // Without the internal copy the firmware still starts, it just is not selected next time
    store::Remember(i, progress);
    progress("Starting", 100);
    wait_display();
    launch::Start(store::Image(), store::ImageSize());
}

static void draw(uint32_t now)
{
    view::Menu m;
    m.total = store::Count();
    if (sel < first_row) first_row = sel;
    if (sel >= first_row + view::kRows) first_row = sel - view::kRows + 1;
    m.first = first_row;
    m.rows  = std::min(m.total - first_row, view::kRows);
    m.sel   = sel;
    const int last = store::LastUsed();
    for (int i = 0; i < m.rows; i++) {
        const store::Entry& e = store::Get(first_row + i);
        m.row[i] = { e.name, e.size, e.internal, first_row + i == last };
    }
    m.countdown = -1;
    m.bar       = 0;
    if (autostart) {
        const uint32_t left = kAutostartMs - std::min(now - auto_t0, kAutostartMs);
        m.countdown = (int)((left + 999) / 1000);
        m.bar       = (int)(left * 100 / kAutostartMs);
    }
    m.message = message;
    m.error   = is_error;
    view::DrawMenu(m, kVersion);
}

int main(void)
{
    hw.Init(true);
    tft.Init(frame_buffer);

    store::Init(hw.seed.qspi);
    rescan();
    autostart = store::LastUsed() >= 0 && launch::Supported();
    auto_t0   = System::GetNow();

    bool     dirty  = true;
    uint32_t last_t = 0;
    while (true) {
        const uint32_t now = System::GetNow();
        if (now != last_t) { // 1 kHz: debouncing of buttons and encoders
            last_t = now;
            hw.ProcessDigitalControls();

            int  turn = 0;
            bool any  = false;
            for (int i = 0; i < DaisyWyatt::ENC_LAST; i++) {
                const int inc = hw.EncoderInc(i, false);
                if (i == DaisyWyatt::ENC1) turn = inc;
                any |= inc != 0;
            }
            // S_NO1..3 are not connected
            for (int i = DaisyWyatt::S_SHIFT; i < DaisyWyatt::S_LAST; i++) any |= hw.SwitchRisingEdge(i);
            if (any) { // any control stops the countdown
                autostart = false;
                dirty     = true;
            }

            const int n = store::Count();
            if (turn && n) {
                sel = std::clamp(sel + turn, 0, n - 1);
                set_message("", false);
            }
            if (hw.SwitchRisingEdge(DaisyWyatt::S_SHIFT)) {
                rescan();
            }
            else if (n && (hw.SwitchRisingEdge(DaisyWyatt::S_ENC1) || (autostart && now - auto_t0 >= kAutostartMs))) {
                autostart = false;
                start(sel); // only returns after an error
                dirty = true;
            }
        }
        if ((dirty || autostart) && tft.IsRender()) {
            draw(now);
            tft.Update();
            dirty = false;
        }
    }
}
