// WYATT grainstorm - pages, buttons/encoders and TFT output
//
// TOP1  GRAIN   : waveform with grains, grain parameters, pots
//       SOUND   : reverb, input and output level
// TOP2  SAMPLES : load / save on the SD card, clear the buffer
// TOP3  MOD     : gate input, targets for CV1-3, LFO1/2, EF1/2, calibration
//       LFO     : settings of LFO1/2 and envelope follower 1/2
// TOP4  PRESETS : 10 presets in QSPI flash
//       MIDI    : CC mapping / MIDI learn
//       HELP    : explanation of the buttons
// Every further push of a TOP button opens its next page, SHIFT makes no difference.
//
// REC = record on / off, FUNC = one grain.
#include "ui.h"
#include "app.h"
#include "grays.h"
#include "cv.h"
#include "midi_map.h"
#include "preset.h"
#include "sample_io.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

extern FontDef Font_9x14; // oled_font_9x14.c (X11 9x15 Fixed, Public Domain)

using namespace daisy;
using wyatt::DaisyWyatt;

namespace app {
namespace ui {

static constexpr int8_t NO = -1;
static constexpr int    kMaxRows = 4;
enum Page { PG_GRAIN, PG_SOUND, PG_SAMPLES, PG_MOD, PG_LFO, PG_PRESETS, PG_MIDI, PG_HELP, kPages };
static constexpr int kFirstPage[5]        = { PG_GRAIN, PG_SAMPLES, PG_MOD, PG_PRESETS, kPages }; // pages of TOP1-4
static constexpr int kRowsPerPage[kPages] = { 2, 3, 1, 4, 4, 1, 1, 1 };

// Encoder layout: [page][row][encoder]. PRESETS, MIDI, SAMPLES and HELP are handled separately
static const int8_t kLayout[kPages][kMaxRows][4] = {
    { // GRAIN
        { P_COUNT_PTS, P_SPLAY, P_JITTER, P_SCAN },
        { P_RND_PAN, P_RND_OCT, P_WINDOW, P_REVERB },
        { NO, NO, NO, NO }, { NO, NO, NO, NO } },
    { // SOUND
        { P_RV_TIME, P_RV_DAMP, P_RV_HPF, P_REVERB },
        { P_IN_LVL, NO, NO, NO },
        { P_OUT_LVL, NO, NO, NO },
        { NO, NO, NO, NO } },
    { { NO, NO, NO, NO }, { NO, NO, NO, NO }, { NO, NO, NO, NO }, { NO, NO, NO, NO } }, // SAMPLES
    { // MOD
        { P_GATE, P_CV1_TGT, P_CV1_ATT, NO }, // ENC4 push = calibration
        { P_CV2_TGT, P_CV2_ATT, P_CV3_TGT, P_CV3_ATT },
        { P_LFO1_TGT, P_LFO1_ATT, P_LFO2_TGT, P_LFO2_ATT },
        { P_EF1_TGT, P_EF1_ATT, P_EF2_TGT, P_EF2_ATT } },
    { // LFO / ENVELOPE FOLLOWER
        { P_LFO1_WAVE, P_LFO1_SPD, P_LFO1_RNG, NO },
        { P_LFO2_WAVE, P_LFO2_SPD, P_LFO2_RNG, NO },
        { P_EF1_SRC, P_EF1_SPD, P_EF1_GAIN, NO },
        { P_EF2_SRC, P_EF2_SPD, P_EF2_GAIN, NO } },
    { { NO, NO, NO, NO }, { NO, NO, NO, NO }, { NO, NO, NO, NO }, { NO, NO, NO, NO } }, // PRESETS
    { { NO, NO, NO, NO }, { NO, NO, NO, NO }, { NO, NO, NO, NO }, { NO, NO, NO, NO } }, // MIDI
    { { NO, NO, NO, NO }, { NO, NO, NO, NO }, { NO, NO, NO, NO }, { NO, NO, NO, NO } }, // HELP
};

static int  page = PG_GRAIN;
static int  rows[kPages] = {};
static char txt[64];

// ---------------------------------------------------------------------------
// MIDI page
// ---------------------------------------------------------------------------
static int midi_sel = 0;
static int cc_pending = -2; // CC selected with ENC3 but not yet activated: -1 = none (--), -2 = nothing pending

static void process_midi_page(const int inc[4], const bool push[4], bool shift)
{
    const int prev = midi_sel;
    midi_sel = std::clamp(midi_sel + inc[0] * (shift ? 5 : 1), 0, midi::kCount - 1);
    if (midi_sel != prev && midi::Learning() >= 0) midi::StartLearn(midi_sel);
    if (push[1]) {
        if (midi::Learning() >= 0) midi::StopLearn();
        else midi::StartLearn(midi_sel);
    }
    // CC by hand: turning ENC3 only pre-selects (blinking), the ENC3 push activates it
    if (midi_sel != prev || midi::Learning() >= 0) cc_pending = -2;
    const uint8_t cur_cc = midi::Current().cc[midi_sel];
    const int     cur    = (cur_cc == midi::kNone || midi::IsNote(cur_cc)) ? -1 : cur_cc;
    if (inc[2] != 0) {
        const int base = cc_pending >= -1 ? cc_pending : cur;
        cc_pending     = std::clamp(base + inc[2] * (shift ? 10 : 1), -1, 119);
    }
    if (push[2] && cc_pending >= -1) midi::SetCc(midi_sel, cc_pending < 0 ? midi::kNone : (uint8_t)cc_pending);
    if (push[2] || (cc_pending == cur && !midi::IsNote(cur_cc))) cc_pending = -2;
    if (inc[3] != 0) midi::SetChannel((uint8_t)std::clamp((int)midi::Current().channel + inc[3], 0, 16));
    if (push[3]) midi::ResetDefaults(shift ? -1 : midi_sel);
}

// ---------------------------------------------------------------------------
// Presets
// ---------------------------------------------------------------------------
static int  preset_sel = 0;
static bool name_edit  = false;

// Name editor for presets and samples: ENC1 = position, ENC2 = character
struct NameEditor {
    const char* chars; // allowed characters, the first one is the space
    int         len;
    int         cur;
    char        buf[std::max(preset::kNameLen, sd::kNameLen) + 1];

    void Start(const char* name)
    {
        snprintf(buf, sizeof(buf), "%-*.*s", len, len, name);
        cur = 0;
    }
    void Process(int inc_pos, int inc_char)
    {
        cur = std::clamp(cur + inc_pos, 0, len - 1);
        if (inc_char == 0) return;
        const int   n = (int)std::strlen(chars);
        const char* p = std::strchr(chars, buf[cur]);
        buf[cur]      = chars[(((p ? (int)(p - chars) : 0) + inc_char) % n + n) % n];
    }
    // without spaces at the end, for samples (files) also at the start
    void Get(char* out, bool trim_start) const
    {
        const char* b = buf;
        while (trim_start && *b == ' ') b++;
        std::strcpy(out, b);
        for (int i = (int)std::strlen(out) - 1; i >= 0 && out[i] == ' '; i--) out[i] = 0;
    }
};
static NameEditor preset_name = { " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.#+&", preset::kNameLen, 0, "" };
static NameEditor sample_name = { " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_#+&", sd::kNameLen, 0, "" };

static void start_name_edit()
{
    if (preset::Used(preset_sel)) std::snprintf(txt, sizeof(txt), "%s", preset::Name(preset_sel));
    else snprintf(txt, sizeof(txt), "PRESET %02u", (unsigned)(preset_sel + 1) % 100u);
    preset_name.Start(txt);
    name_edit = true;
}

static void process_presets(const int inc[4], const bool push[4], bool shift)
{
    const bool busy = preset::state() != preset::State::Idle || sd::Busy();
    if (name_edit) {
        preset_name.Process(inc[0], inc[1]);
        if (push[2] && !busy) {
            char trimmed[sizeof(preset_name.buf)];
            preset_name.Get(trimmed, false);
            preset::StartSave(preset_sel, trimmed);
            name_edit = false;
        }
        if (push[3]) name_edit = false;
        return;
    }
    preset_sel = std::clamp(preset_sel + inc[0], 0, preset::kSlots - 1);
    if (busy) return;
    if (push[0]) preset::StartLoad(preset_sel);
    if (push[1]) start_name_edit();
    if (push[3] && shift && preset::Used(preset_sel)) preset::Delete(preset_sel);
}

// ---------------------------------------------------------------------------
// Calibration (MOD page)
// ---------------------------------------------------------------------------
enum CalStep : uint8_t { CAL_OFF, CAL_ZERO, CAL_1V, CAL_3V, CAL_DONE, CAL_FAIL };
static CalStep cal_step = CAL_OFF;
static float   cal_off[3];
static float   cal_1v;

static void process_calibration(const bool push[4], bool tab_changed)
{
    if (tab_changed || push[3]) { cal_step = CAL_OFF; return; } // ENC4 = cancel / done
    switch (cal_step) {
        case CAL_ZERO:
            if (push[0]) {
                for (int i = 0; i < 3; i++) cal_off[i] = cv::Measure(i);
                cal_step = CAL_1V;
            }
            break;
        case CAL_1V:
            if (push[0]) { cal_1v = cv::Measure(0); cal_step = CAL_3V; }
            if (push[1]) { cv::SaveOffsets(cal_off); cal_step = CAL_DONE; } // zero points only
            break;
        case CAL_3V:
            if (push[0]) cal_step = cv::SaveVoct(cal_off, cal_1v, cv::Measure(0)) ? CAL_DONE : CAL_FAIL;
            break;
        case CAL_FAIL:
            if (push[0]) cal_step = CAL_1V;
            break;
        case CAL_DONE:
            if (push[0]) cal_step = CAL_OFF;
            break;
        default: break;
    }
}

// ---------------------------------------------------------------------------
// Help: font 9x14 (ASCII only)
// ---------------------------------------------------------------------------
struct HelpLine { const char* key; const char* text; };
// key == nullptr: heading (text in cyan)
static const HelpLine kHelp[] = {
    { nullptr, "BUTTONS" },
    { "REC", "record on / off" },
    { "FUNC", "play one grain" },
    { nullptr, "POTS" },
    { "POT 1", "pitch (center = 1:1)" },
    { "POT 2", "length, left: reverse" },
    { "POT 3", "position speed" },
    { "", "center: stop, SCAN" },
    { "POT 4", "density, left: none" },
    { nullptr, "PAGES" },
    { "TOP1", "Grain" },
    { "", "again: reverb, levels" },
    { "TOP2", "Samples" },
    { "TOP3", "Modulation" },
    { "", "again: LFO / EF" },
    { "TOP4", "Presets" },
    { "", "again: MIDI, help" },
    { "UP / DOWN", "select row" },
    { nullptr, "ENCODERS" },
    { "turn", "change value" },
    { "SH+turn", "steps of 10" },
    { "push", "default value" },
    { "GATE IN", "turn: select (blinks)" },
    { "", "push: activate" },
    { "MOD", "row 1, push ENC4:" },
    { "", "calibrate CV inputs" },
    { nullptr, "PRESETS" },
    { "ENC1", "select, push: load" },
    { "ENC2 push", "save / name" },
    { "SH+ENC4", "push: delete" },
    { nullptr, "SAMPLES" },
    { "ENC1", "select, push: load" },
    { "ENC2 push", "save with a name" },
    { "ENC3 push", "rescan the list" },
    { "ENC4 push", "clear the buffer" },
    { "", "unsaved: push twice" },
    { nullptr, "MIDI" },
    { "ENC1", "select entry" },
    { "ENC2 push", "MIDI learn" },
    { "ENC3", "CC by hand: turn =" },
    { "", "select (blinks)," },
    { "", "push = activate" },
    { "ENC4", "MIDI channel" },
    { "ENC4 push", "default CC" },
    { "SH+ENC4", "push: all default" },
};
static constexpr int kHelpLines   = (int)(sizeof(kHelp) / sizeof(kHelp[0]));
static constexpr int kHelpVisible = 12;
static int           help_top     = 0;

static void help_scroll(int inc)
{
    help_top = std::clamp(help_top + inc, 0, std::max(0, kHelpLines - kHelpVisible));
}

// ---------------------------------------------------------------------------
// Samples
// ---------------------------------------------------------------------------
static int      file_sel   = 0;
static uint32_t clear_time = 0; // first push of CLEAR BUFFER with an unsaved recording, 0 = none

static bool unsaved() { return sd::HasAudio() && !sd::SourcePath()[0]; }
static bool clear_pending() { return clear_time && System::GetNow() - clear_time < 3000 && unsaved(); }

// Window for saving: name, progress, result
enum class SaveWin : uint8_t { Off, Name, Saving, Saved, Failed };
static SaveWin  save_win  = SaveWin::Off;
static bool     save_hint = false; // SAVE was refused, the reason is in sd::message()
static uint32_t save_time = 0;
static char     save_msg[48];

static void open_save_window()
{
    char name[sd::kNameLen + 1];
    sd::DefaultName(name, sizeof(name));
    sample_name.Start(name);
    save_win  = SaveWin::Name;
    save_hint = false;
}

// on every page, so that the result is not lost
static void update_save_window()
{
    if (save_win == SaveWin::Name && page != PG_SAMPLES) save_win = SaveWin::Off; // = cancel
    if (save_win == SaveWin::Saving && !sd::Busy()) {
        save_win = sd::SaveOk() ? SaveWin::Saved : SaveWin::Failed;
        snprintf(save_msg, sizeof(save_msg), "%s", sd::SaveOk() ? sd::SavedName() : sd::message());
        save_time = System::GetNow();
        const auto& files = sd::Files();
        for (int i = 0; i < (int)files.size(); i++)
            if (sd::SaveOk() && files[i] == sd::SavedName()) file_sel = i; // select the new file
    }
    if (save_win == SaveWin::Saved && System::GetNow() - save_time > 2500) save_win = SaveWin::Off;
}

static void process_save_window(const int inc[4], const bool push[4])
{
    const bool any = push[0] || push[1] || push[2] || push[3];
    switch (save_win) {
        case SaveWin::Name: {
            sample_name.Process(inc[0], inc[1]);
            if (push[3]) save_win = SaveWin::Off;
            else if (push[2] && !sd::Busy() && preset::state() == preset::State::Idle) {
                char name[sizeof(sample_name.buf)];
                sample_name.Get(name, true);
                if (!name[0]) break;
                save_hint = !sd::StartSave(name);
                if (!save_hint) save_win = SaveWin::Saving;
            }
            break;
        }
        case SaveWin::Saved:
            if (any) save_win = SaveWin::Off;
            break;
        case SaveWin::Failed: // the name is kept for another try
            if (push[2]) {
                save_win  = SaveWin::Name;
                save_hint = false;
            }
            else if (push[3]) save_win = SaveWin::Off;
            break;
        default: break;
    }
}

static void process_samples(const int inc[4], const bool push[4], bool shift)
{
    if (save_win != SaveWin::Off) {
        process_save_window(inc, push);
        return;
    }
    const int count = (int)sd::Files().size();
    file_sel = std::clamp(file_sel + inc[0] * (shift ? 5 : 1), 0, std::max(0, count - 1));
    if (!push[0] && !push[1] && !push[2] && !push[3]) return;
    const bool confirmed = clear_pending();
    clear_time = 0; // every other push cancels the question
    if (sd::Busy() || preset::state() != preset::State::Idle) return;
    if (push[0]) sd::StartLoad(file_sel);
    else if (push[1]) {
        if (sd::state() == sd::State::Idle && sd::HasAudio() && !engine.Recording()) open_save_window();
    }
    else if (push[2]) sd::Rescan();
    else if (engine.Recording() || !sd::HasAudio()) return;
    else if (unsaved() && !confirmed) clear_time = std::max<uint32_t>(1, System::GetNow());
    else sd::ClearBuffer();
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
static bool shift_held() { return hw.SwitchState(DaisyWyatt::S_SHIFT); }

static void select_page()
{
    static constexpr int kTop[4] = { DaisyWyatt::S_TOP1, DaisyWyatt::S_TOP2, DaisyWyatt::S_TOP3, DaisyWyatt::S_TOP4 };
    for (int i = 0; i < 4; i++) {
        if (!hw.SwitchRisingEdge(kTop[i])) continue;
        const int first = kFirstPage[i], count = kFirstPage[i + 1] - first, at = page - first;
        // from another button always to its first page
        page = at < 0 || at >= count ? first : first + (at + 1) % count;
    }
}

static int gate_pending = -1; // GATE IN selected but not yet activated, -1 = none

static void edit_param(int8_t id, int inc, bool shift)
{
    if (id < 0 || inc == 0) return;
    if (kParams[id].type != T_ENUM && shift) inc *= 10;
    param[id] = ClampParam(id, param[id] + inc);
}

void ProcessInput()
{
    hw.ProcessDigitalControls();
    const bool shift = shift_held();

    // Pages
    int&      tab      = page;
    const int prev_tab = tab;
    select_page();
    if (tab != PG_PRESETS) name_edit = false;
    update_save_window();
    if (prev_tab == PG_MIDI && tab != PG_MIDI) {
        cc_pending = -2;
        midi::StopLearn();
        midi::SaveIfChanged();
    }

    int&       row  = rows[tab];
    const bool up   = hw.SwitchRisingEdge(DaisyWyatt::S_PAGE_UP);
    const bool down = hw.SwitchRisingEdge(DaisyWyatt::S_PAGE_DOWN);
    if (tab == PG_HELP) help_scroll((down - up) * kHelpVisible);
    else if (up) row = row > 0 ? row - 1 : kRowsPerPage[tab] - 1;
    else if (down) row = row < kRowsPerPage[tab] - 1 ? row + 1 : 0;

    // on every page
    if (hw.SwitchRisingEdge(DaisyWyatt::S_REC)) RequestRec();
    if (hw.SwitchRisingEdge(DaisyWyatt::S_FUNC)) RequestGrain();

    int inc[4];
    for (int i = 0; i < 4; i++) inc[i] = hw.EncoderInc(i, false);
    const bool push[4] = {
        hw.SwitchRisingEdge(DaisyWyatt::S_ENC1),
        hw.SwitchRisingEdge(DaisyWyatt::S_ENC2),
        hw.SwitchRisingEdge(DaisyWyatt::S_ENC3),
        hw.SwitchRisingEdge(DaisyWyatt::S_ENC4),
    };

    // GATE IN: turning only pre-selects (blinking), the encoder push activates it
    if (tab != PG_MOD || row != 0 || tab != prev_tab) gate_pending = -1;

    // --- Page content ---
    if (cal_step != CAL_OFF) {
        process_calibration(push, tab != prev_tab);
        return;
    }
    switch (tab) {
        case PG_PRESETS: process_presets(inc, push, shift); return;
        case PG_MIDI: process_midi_page(inc, push, shift); return;
        case PG_SAMPLES: process_samples(inc, push, shift); return;
        case PG_HELP: help_scroll(inc[0] + inc[1] + inc[2] + inc[3]); return;
        default: break;
    }

    for (int i = 0; i < 4; i++) {
        const int8_t id = kLayout[tab][row][i];
        if (id == P_GATE) {
            if (inc[i] != 0) gate_pending = ClampParam(P_GATE, (gate_pending >= 0 ? gate_pending : param[P_GATE]) + inc[i]);
            if (push[i] && gate_pending >= 0) param[P_GATE] = (int16_t)gate_pending;
            if (gate_pending == param[P_GATE]) gate_pending = -1;
            continue;
        }
        edit_param(id, inc[i], shift);
        if (push[i] && id >= 0) param[id] = kParams[id].def; // encoder push = default
    }
    if (tab == PG_MOD && row == 0 && push[3]) cal_step = CAL_ZERO;
}

void UpdateLeds()
{
    hw.SetLed(DaisyWyatt::LED_RED, engine.Recording());
    hw.UpdateLeds();
}

// ---------------------------------------------------------------------------
// Rendering: helpers
// ---------------------------------------------------------------------------
static void area_ind(int row, int row_offset)
{
    const int y = 20 + (row + row_offset) * 45;
    tft.FillRect(Rectangle(0, y, 6, 37), rows[page] == row ? COLOR_YELLOW : kGrayOff);
}

// Bars at TOP1-4: the button of the current page is divided into its pages
static void tab_bar()
{
    static constexpr int kX[4] = { 0, 82, 164, 245 };
    for (int i = 0; i < 4; i++) {
        const int first = kFirstPage[i], count = kFirstPage[i + 1] - first;
        if (page < first || page >= first + count) {
            tft.FillRect(Rectangle(kX[i], 0, 75, 6), kGrayOff);
            continue;
        }
        const int w = (75 - 3 * (count - 1)) / count;
        for (int k = 0; k < count; k++)
            tft.FillRect(Rectangle(kX[i] + k * (w + 3), 0, w, 6), page == first + k ? COLOR_YELLOW : kGrayOff);
    }
}

static void title(const char* t)
{
    tft.WriteStringAligned(t, Font_7x10, Rectangle(0, 19, 320, 12), Alignment::centered, kGrayText); // same gap below TOP1-4 as the rows (y 20)
}

// second = second line of the label
static void bottom_button(int pos, const char* label, bool enabled, const char* second = nullptr)
{
    int x = 20 + pos * 75, y = 208;
    if (enabled) tft.FillRect(Rectangle(x, y, 68, 24), kGrayFill);
    else tft.DrawRect(x, y, 67, 23, kGrayFrame);
    const TFT_COLOR color = enabled ? COLOR_WHITE : kGrayOff;
    if (!second) {
        tft.WriteStringAligned(label, Font_7x10, Rectangle(x, y, 68, 24), Alignment::centered, color);
        return;
    }
    tft.WriteStringAligned(label, Font_7x10, Rectangle(x, y + 2, 68, 10), Alignment::centered, color);
    tft.WriteStringAligned(second, Font_7x10, Rectangle(x, y + 12, 68, 10), Alignment::centered, color);
}

static void info_box(int pos, int row, int width, const char* label, const char* value, TFT_COLOR vcol)
{
    const int x = 20 + pos * 75, y = 20 + row * 45;
    tft.DrawRect(x, y, width, 36, COLOR_WHITE);
    tft.WriteStringAligned(label, Font_7x10, Rectangle(x, y - 1, width, 26), Alignment::centered, COLOR_WHITE);
    tft.WriteStringAligned(value, Font_7x10, Rectangle(x, y + 20, width, 16), Alignment::centered, vcol);
}

// signed tenths without printf float
static void fmt_tenths(char* out, size_t n, float v, const char* unit)
{
    int t = (int)std::lround(v * 10.f);
    snprintf(out, n, "%c%d.%d%s", t < 0 ? '-' : '+', std::abs(t) / 10, std::abs(t) % 10, unit);
}

// value incl. modulation in percent
static int live_value(int8_t id)
{
    return std::clamp((int)std::lround(param[id] + cv::Mod(TargetOf(id)) * 100.f), 0, 100);
}

static void render_param(int pos, int row, int row_offset, int8_t id)
{
    if (id < 0) return;
    auto& d = kParams[id];
    if ((id == P_LFO1_SPD && param[P_LFO1_RNG] == LFO_SYNC) || (id == P_LFO2_SPD && param[P_LFO2_RNG] == LFO_SYNC)) {
        static const char* const kSync[kLfoSyncSteps] = { "4 BAR", "2 BAR", "1 BAR", "1/2", "1/4",
                                                          "1/8", "1/8T", "1/16", "1/16T", "1/32" };
        tft_lib.RenderParamChar(pos, row, row_offset, cv::LfoSyncIndex(param[id]), d.label, const_cast<const char**>(kSync));
        return;
    }
    switch (d.type) {
        case T_PERCENT: tft_lib.RenderParam(pos, row, row_offset, live_value(id), d.label); break;
        case T_WINDOW: tft_lib.RenderWindow(pos, row, row_offset, param[id], d.label); break;
        case T_ENUM: tft_lib.RenderParamChar(pos, row, row_offset, param[id], d.label, const_cast<const char**>(d.labels)); break;
    }
}

static void render_rows(int tab, int n, int row_offset)
{
    for (int r = 0; r < n; r++) {
        for (int i = 0; i < 4; i++) render_param(i, r, row_offset, kLayout[tab][r][i]);
        area_ind(r, row_offset);
    }
}

// ---------------------------------------------------------------------------
// GRAIN: waveform, spawn points and grains
// ---------------------------------------------------------------------------
static constexpr int kWaveY = 5, kWaveH = 106, kWaveW = 320;
static constexpr int kBarPitch = kWaveW / gs::kWaveBars, kBarW = 2;

static int column(uint32_t position) { return (int)((float)position / gs::kBufferSize * kWaveW); }

// Coarse bars with the min and max of the audio. The loudest one always fills the display:
// this only changes the picture, not the sound
static void render_waveform()
{
    constexpr int   mid  = kWaveY + kWaveH / 2;
    constexpr float half = (float)(kWaveH / 2 - 1);
    tft.DrawLine(0, mid, kWaveW - 1, mid, kGrayFrame);

    float peak = 0.f;
    for (int b = 0; b < gs::kWaveBars; b++) peak = std::max(peak, std::max(engine.WaveHigh(b), -engine.WaveLow(b)));
    static float gain   = 1.f;
    const float  target = 0.9f / std::max(peak, 0.02f);
    gain = target < gain ? target : gain + (target - gain) * 0.2f; // louder: at once, so that nothing is cut off

    for (int b = 0; b < gs::kWaveBars; b++) {
        const float lo = engine.WaveLow(b), hi = engine.WaveHigh(b);
        if (lo == 0.f && hi == 0.f) continue; // empty
        const int y1 = mid - (int)(std::clamp(hi * gain, -1.f, 1.f) * half);
        const int y2 = mid - (int)(std::clamp(lo * gain, -1.f, 1.f) * half);
        tft.FillRect(Rectangle(b * kBarPitch, y1, kBarW, y2 - y1 + 1), kGrayText);
    }
}

static void render_write_head()
{
    // yellow = pitch at a full octave
    const float    oct    = engine.PitchOctaves();
    const float    whole  = std::round(oct);
    const bool     octave = std::fabs(whole) <= 2.f && std::fabs(oct - whole) < 0.015f;
    const uint8_t  color  = engine.Recording() ? COLOR_RED : octave ? COLOR_YELLOW : COLOR_BLUE;
    const int      x      = std::min(column(engine.WriteHead()), kWaveW - 1);
    const int      w = 9, h = 12, y = kWaveY + kWaveH / 2 - 5;
    const int      x0 = std::max(0, x - w / 2), x1 = std::min(kWaveW, x + w / 2 + 1);
    tft.FillRect(Rectangle(x0, y, x1 - x0, h), color);
    tft.DrawLine(x, kWaveY + 12, x, kWaveY + kWaveH - 13, color);
}

static void render_grains()
{
    for (int i = 0; i < engine.SpawnPoints(); i++) {
        const int x = std::min(column(engine.SpawnPosition(i)), kWaveW - 1);
        tft.DrawLine(x, kWaveY + 8, x, kWaveY + kWaveH - 9, COLOR_BLUE);
    }
    for (int i = 0; i < gs::kMaxGrains; i++) {
        const gs::Grain g = engine.GetGrain(i);
        if (!g.Alive()) continue;
        const int x = column(engine.GrainPosition(i));
        const int y = kWaveY + (int)(g.pan * kWaveH);
        tft.DrawPixel(x % kWaveW, y, COLOR_ORANGE);
        tft.DrawPixel((x + 1) % kWaveW, y, COLOR_CYAN);
        tft.DrawPixel((x + 2) % kWaveW, y, COLOR_DARK_GREEN);
    }
}

static void render_pots()
{
    static const char* const kLabel[POT_COUNT]  = { "PITCH", "LENGTH", "POSITION", "DENSITY" };
    static const uint8_t     kTarget[POT_COUNT] = { MT_PITCH, MT_LENGTH, MT_POSITION, MT_DENSITY };
    for (int p = 0; p < POT_COUNT; p++) {
        const float v = std::clamp(PotValue(p) + cv::Mod(kTarget[p]), 0.f, 1.f);
        tft_lib.RenderPotParam(p, (int)(v * 100.f + .5f), kLabel[p]);
    }
}

static void render_grain_page()
{
    render_waveform();
    render_write_head();
    render_grains();

    // state over the waveform, only when there is something to report
    if (sd::Busy()) {
        if ((System::GetNow() / 250) & 1) tft.WriteString("SD ...", 4, 12, Font_7x10, COLOR_RED);
    }
    else if (engine.Recording()) tft.WriteString("REC", 4, 12, Font_7x10, COLOR_RED);
    const float bpm = ClockBpm();
    if (bpm > 0.f) {
        snprintf(txt, sizeof(txt), "CLK %d", (int)(bpm + .5f));
        tft.WriteStringAligned(txt, Font_7x10, Rectangle(214, 12, 102, 10), Alignment::centeredRight, kGrayText);
    }

    render_rows(PG_GRAIN, 2, 2);
    render_pots();
}

// ---------------------------------------------------------------------------
// LFO / envelope follower
// ---------------------------------------------------------------------------
static void source_meter(int row, int src, bool bipolar, const char* label)
{
    // "OFF" and a gray bar: no target or attenuator 0 on the MOD page, i.e. nothing is modulated
    const bool active = param[P_CV1_TGT + 2 * src] != MT_NONE && param[P_CV1_ATT + 2 * src] != 0;
    const TFT_COLOR bar = active ? COLOR_ORANGE : kGrayOff;
    char name[12];
    snprintf(name, sizeof(name), "%s%s", label, active ? "" : " OFF");
    const int x = 20 + 3 * 75, y = 20 + row * 45, w = 68;
    tft.DrawRect(x, y, w, 36, kGrayFrame);
    tft.WriteStringAligned(name, Font_7x10, Rectangle(x, y - 1, w, 22), Alignment::centered,
                           active ? COLOR_WHITE : kGrayOff);
    const float v  = std::clamp(cv::SourceValue(src), -1.f, 1.f);
    const int   by = y + 22, bh = 9;
    tft.DrawRect(x + 4, by, w - 8, bh, kGrayFrame);
    if (bipolar) {
        const int mid = x + w / 2, len = (int)(v * (w / 2 - 5));
        if (len > 0) tft.FillRect(Rectangle(mid, by + 1, len, bh - 2), bar);
        else if (len < 0) tft.FillRect(Rectangle(mid + len, by + 1, -len, bh - 2), bar);
        tft.DrawLine(mid, by - 1, mid, by + bh, COLOR_WHITE);
    }
    else {
        const int len = (int)(std::max(0.f, v) * (w - 10));
        if (len > 0) tft.FillRect(Rectangle(x + 5, by + 1, len, bh - 2), bar);
    }
}

static void render_lfo()
{
    render_rows(PG_LFO, 4, 0);
    source_meter(0, SRC_LFO1, true, "LFO1");
    source_meter(1, SRC_LFO2, true, "LFO2");
    source_meter(2, SRC_EF1, false, "EF1");
    source_meter(3, SRC_EF2, false, "EF2");
    tft.WriteString("Targets: TOP3 again", 20, 204, Font_7x10, kGrayText);
    snprintf(txt, sizeof(txt), "CPU %d%%  MAX %d%%", (int)(cpu_meter.GetAvgCpuLoad() * 100.f),
             (int)(cpu_meter.GetMaxCpuLoad() * 100.f));
    tft.WriteString(txt, 20, 222, Font_7x10, kGrayText);
}

// ---------------------------------------------------------------------------
// MOD
// ---------------------------------------------------------------------------
static void render_cv_monitor()
{
    const int y = 199;
    for (int i = 0; i < 3; i++) {
        const int   x     = 20 + i * 100, w = 92;
        const float volts = std::clamp(cv::Volts(i), -5.f, 5.f);
        char v[16];
        fmt_tenths(v, sizeof(v), volts, "V");
        snprintf(txt, sizeof(txt), "CV%d %s", i + 1, v);
        tft.WriteString(txt, x, y, Font_7x10, kGrayText);
        tft.DrawRect(x, y + 13, w, 9, kGrayFrame);
        const int mid = x + w / 2;
        const int len = (int)(volts / 5.f * (w / 2 - 1));
        if (len > 0) tft.FillRect(Rectangle(mid, y + 14, len, 7), COLOR_YELLOW);
        else if (len < 0) tft.FillRect(Rectangle(mid + len, y + 14, -len, 7), COLOR_YELLOW);
        tft.DrawLine(mid, y + 12, mid, y + 23, COLOR_WHITE);
    }
}

static void render_source(int pos, int row, int src, const char* name)
{
    tft_lib.RenderCvSelector(pos, row, 0, param[P_CV1_TGT + 2 * src], param[P_CV1_ATT + 2 * src], name,
                             const_cast<const char**>(kParams[P_CV1_TGT].labels));
}

static void render_mod()
{
    // Row 1: gate, CV1, calibration
    if (gate_pending >= 0 && !((System::GetNow() / 250) & 1)) {
        // pre-selected GATE IN function blinks until the encoder push activates it
        static const char* blank[1] = { "" };
        tft_lib.RenderParamChar(0, 0, 0, 0, kParams[P_GATE].label, blank);
    }
    else
        tft_lib.RenderParamChar(0, 0, 0, gate_pending >= 0 ? gate_pending : param[P_GATE], kParams[P_GATE].label,
                                const_cast<const char**>(kParams[P_GATE].labels));
    render_source(1, 0, SRC_CV1, "CV1");
    const bool ok = cv::Cal().voct_ok;
    info_box(3, 0, 68, ok ? "CALIB." : "CALIB.?", "ENC4", ok ? COLOR_GREEN : COLOR_RED);

    // Rows 2-4: target + attenuator per source
    render_source(0, 1, SRC_CV2, "CV2");
    render_source(2, 1, SRC_CV3, "CV3");
    render_source(0, 2, SRC_LFO1, "LFO1");
    render_source(2, 2, SRC_LFO2, "LFO2");
    render_source(0, 3, SRC_EF1, "EF1");
    render_source(2, 3, SRC_EF2, "EF2");
    for (int r = 0; r < 4; r++) area_ind(r, 0);

    render_cv_monitor();
}

static void render_calibration()
{
    title("CV CALIBRATION");
    const char* l1 = "";
    const char* l2 = "";
    const char* b1 = "MEASURE";
    const char* b2 = nullptr;
    const char* b4 = "CANCEL";
    TFT_COLOR   c1 = COLOR_WHITE;
    switch (cal_step) {
        case CAL_ZERO: l1 = "1/3  Unplug all cables from CV1-3."; l2 = "Then push ENC1."; break;
        case CAL_1V:
            l1 = "2/3  Apply exactly 1.00 V to CV1.";
            l2 = "ENC1 = measure, ENC2 = save without V/Oct";
            b2 = "NO V/OCT";
            break;
        case CAL_3V: l1 = "3/3  Apply exactly 3.00 V to CV1."; l2 = "Then push ENC1."; break;
        case CAL_DONE:
            l1 = "Calibration saved."; l2 = ""; c1 = COLOR_GREEN; b1 = "DONE"; b4 = "DONE";
            break;
        case CAL_FAIL:
            l1 = "Implausible readings."; l2 = "Check voltages. ENC1 = retry from 1 V";
            c1 = COLOR_RED; b1 = "RETRY";
            break;
        default: break;
    }
    tft.WriteStringAligned(l1, Font_7x10, Rectangle(0, 50, 320, 14), Alignment::centered, c1);
    tft.WriteStringAligned(l2, Font_7x10, Rectangle(0, 70, 320, 14), Alignment::centered, kGrayText);

    char v[16];
    fmt_tenths(v, sizeof(v), cv::Volts(0), " V");
    snprintf(txt, sizeof(txt), "CV1 now: %s", v);
    tft.WriteStringAligned(txt, Font_7x10, Rectangle(0, 110, 320, 14), Alignment::centered, COLOR_YELLOW);
    if (cal_step == CAL_DONE && cv::Cal().voct_ok) {
        int mv = (int)std::lround(std::fabs(cv::Cal().voct_per_volt) * 10000.f);
        snprintf(txt, sizeof(txt), "1 V = 0.%04d", mv);
        tft.WriteStringAligned(txt, Font_7x10, Rectangle(0, 130, 320, 14), Alignment::centered, kGrayText);
    }

    bottom_button(0, b1, true);
    if (b2) bottom_button(1, b2, true);
    bottom_button(3, b4, true);
}

// ---------------------------------------------------------------------------
// PRESETS
// ---------------------------------------------------------------------------
static void render_name_editor(const NameEditor& e)
{
    const int cw = 11, x0 = 160 - e.len * cw / 2, y = 80;
    tft.DrawRect(x0 - 6, y - 8, e.len * cw + 12, 34, kGrayFrame);
    for (int i = 0; i < e.len; i++) {
        char c[2] = { e.buf[i], 0 };
        const bool cur = i == e.cur;
        if (cur) tft.FillRect(Rectangle(x0 + i * cw, y - 2, cw, 20), COLOR_YELLOW);
        tft.WriteString(c, x0 + i * cw, y, Font_11x18, cur ? COLOR_BLACK : COLOR_WHITE);
    }
}

static void render_name_edit()
{
    snprintf(txt, sizeof(txt), "NAME PRESET %02d", preset_sel + 1);
    title(txt);
    render_name_editor(preset_name);
    tft.WriteStringAligned("ENC1 = position, ENC2 = character", Font_7x10, Rectangle(0, 130, 320, 14),
                           Alignment::centered, kGrayText);
    if (preset::Used(preset_sel))
        tft.WriteStringAligned("Slot is used and will be overwritten", Font_7x10, Rectangle(0, 150, 320, 14),
                               Alignment::centered, COLOR_ORANGE);
    bottom_button(0, "POSITION", false);
    bottom_button(1, "CHAR", false);
    bottom_button(2, "SAVE", true);
    bottom_button(3, "CANCEL", true);
}

static void render_presets(bool shift)
{
    if (name_edit) { render_name_edit(); return; }
    // box ends 4 px above the buttons (y 208), heading left-aligned above the box
    const int x = 20, w = 292, lh = 17, lines = preset::kSlots, y0 = 208 - 4 - (lines * lh + 2);
    tft.WriteString("PRESETS", x, y0 - 12, Font_7x10, COLOR_WHITE);
    tft.WriteStringAligned(preset::message(), Font_7x10, Rectangle(x + 70, y0 - 12, w - 70, 10), Alignment::centeredRight,
                           preset::message_is_error() ? COLOR_RED : kGrayText);
    tft.DrawRect(x, y0, w, lines * lh + 2, kGrayFrame);
    for (int i = 0; i < lines; i++) {
        const int  y    = y0 + 1 + i * lh;
        const bool sel  = i == preset_sel;
        const bool used = preset::Used(i);
        if (sel) tft.FillRect(Rectangle(x + 1, y, w - 2, lh), COLOR_YELLOW);
        snprintf(txt, sizeof(txt), "%02d  %s", i + 1, used ? preset::Name(i) : "- empty -");
        const TFT_COLOR c = sel ? COLOR_BLACK : used ? COLOR_WHITE : kGrayOff;
        tft.WriteStringAligned(txt, Font_9x14, Rectangle(x + 6, y + 1, w - 12, lh), Alignment::centeredLeft, c);
        if (i == preset::current())
            tft.WriteStringAligned("loaded", Font_7x10, Rectangle(x + 6, y, w - 12, lh), Alignment::centeredRight,
                                   sel ? COLOR_BLACK : COLOR_GREEN);
        else if (used) {
            snprintf(txt, sizeof(txt), "%.16s", preset::SampleFile(i));
            tft.WriteStringAligned(txt, Font_7x10, Rectangle(x + 6, y, w - 12, lh), Alignment::centeredRight,
                                   sel ? COLOR_BLACK : kGrayText);
        }
    }
    const bool idle = preset::state() == preset::State::Idle && !sd::Busy();
    bottom_button(0, "LOAD", idle && preset::Used(preset_sel));
    bottom_button(1, "SAVE", idle);
    bottom_button(3, shift ? "DELETE" : "SH+DELETE", idle && preset::Used(preset_sel));
}

// ---------------------------------------------------------------------------
// SOUND, MIDI, SAMPLES, HELP
// ---------------------------------------------------------------------------
static void render_sound()
{
    static constexpr float kMeterGain = 6.f;
    for (int i = 0; i < 4; i++) render_param(i, 0, 0, kLayout[PG_SOUND][0][i]);
    const Levels l = GetLevels();
    tft_lib.RenderAudioMeter(0, 1, 0, param[P_IN_LVL], l.in * kMeterGain, l.in * kMeterGain, kParams[P_IN_LVL].label);
    tft_lib.RenderAudioMeter(0, 2, 0, param[P_OUT_LVL], l.out_l * kMeterGain, l.out_r * kMeterGain, kParams[P_OUT_LVL].label);
    for (int r = 0; r < 3; r++) area_ind(r, 0);
}

static void render_midi()
{
    const auto& m = midi::Current();
    if (m.channel == 0) snprintf(txt, sizeof(txt), "CHANNEL: OMNI");
    else snprintf(txt, sizeof(txt), "CHANNEL: %u", (unsigned)m.channel);
    // box ends 4 px above the buttons (y 208), heading (channel / last message) directly above the box
    const int lines = 8, lh = 19, x = 20, w = 292, y0 = 208 - 4 - (lines * lh + 2);
    tft.WriteString(txt, x, y0 - 13, Font_7x10, COLOR_WHITE);
    const bool recent = System::GetNow() - midi::LastMessageTime() < 1500 && midi::LastMessage()[0];
    tft.WriteStringAligned(midi::LastMessage(), Font_7x10, Rectangle(150, y0 - 13, 162, 10), Alignment::centeredRight,
                           recent ? COLOR_CYAN : kGrayText);
    tft.DrawRect(x, y0, w, lines * lh + 2, kGrayFrame);
    const int first = std::clamp(midi_sel - lines / 2, 0, midi::kCount - lines);
    for (int l = 0; l < lines; l++) {
        const int  i   = first + l;
        const int  y   = y0 + 1 + l * lh;
        const bool sel = i == midi_sel;
        const bool lrn = midi::Learning() == i;
        if (sel) tft.FillRect(Rectangle(x + 1, y, w - 2, lh), lrn ? COLOR_CYAN : COLOR_YELLOW);
        const TFT_COLOR c = sel ? COLOR_BLACK : COLOR_WHITE;
        tft.WriteStringAligned(midi::PageTag(i), Font_7x10, Rectangle(x + 6, y, 24, lh), Alignment::centeredLeft,
                               sel ? COLOR_BLACK : kGrayOff);
        tft.WriteStringAligned(midi::Name(i), Font_9x14, Rectangle(x + 30, y + 1, 120, lh), Alignment::centeredLeft, c);
        if (lrn) snprintf(txt, sizeof(txt), "LEARNING ...");
        else if (m.cc[i] == midi::kNone) snprintf(txt, sizeof(txt), "CC --");
        else if (midi::IsNote(m.cc[i])) {
            char nn[8];
            midi::NoteName(m.cc[i] & 0x7F, nn, sizeof(nn));
            snprintf(txt, sizeof(txt), "* NOTE %s", nn);
        }
        else snprintf(txt, sizeof(txt), "%sCC %u", m.cc[i] == midi::DefaultCc(i) ? "" : "* ", (unsigned)m.cc[i]);
        if (sel && !lrn && cc_pending >= -1) {
            // pre-selected CC blinks until the ENC3 push activates it
            if (cc_pending < 0) snprintf(txt, sizeof(txt), "CC --");
            else snprintf(txt, sizeof(txt), "%sCC %d", cc_pending == midi::DefaultCc(i) ? "" : "* ", cc_pending);
            if (!((System::GetNow() / 250) & 1)) txt[0] = 0;
        }
        tft.WriteStringAligned(txt, Font_9x14, Rectangle(x + 140, y + 1, w - 146, lh), Alignment::centeredRight, c);
    }
    tft.WriteStringAligned("* = differs from default", Font_7x10, Rectangle(x, y0 - 30, w, 10),
                           Alignment::centeredLeft, kGrayText);

    const bool shift = shift_held();
    bottom_button(0, "SELECT", false);
    bottom_button(1, midi::Learning() >= 0 ? "CANCEL" : "LEARN", true);
    bottom_button(2, cc_pending >= -1 ? "SET CC" : "CC +/-", cc_pending >= -1);
    bottom_button(3, shift ? "ALL DEF" : "DEFAULT", true);
}

static void render_save_window()
{
    auto line = [](const char* t, int y, TFT_COLOR c) {
        tft.WriteStringAligned(t, Font_7x10, Rectangle(0, y, 320, 14), Alignment::centered, c);
    };
    tft.DrawRect(20, 36, 292, 160, kGrayFrame);
    if (save_win == SaveWin::Name) {
        title("SAVE SAMPLE");
        render_name_editor(sample_name);
        line("ENC1 = position, ENC2 = character", 124, kGrayText);
        char name[sizeof(sample_name.buf)];
        char file_name[32];
        sample_name.Get(name, true);
        sd::FileNameFor(name, file_name, sizeof(file_name));
        const bool used = std::strlen(file_name) != std::strlen(name) + 4; // a number was added
        if (used) line("This name already exists", 148, COLOR_ORANGE);
        if (name[0]) snprintf(txt, sizeof(txt), "Will be saved as %s", file_name);
        else snprintf(txt, sizeof(txt), "Please enter a name");
        if (save_hint) line(sd::message(), 164, COLOR_RED);
        else line(txt, 164, used ? COLOR_ORANGE : kGrayText);
        bottom_button(0, "POSITION", false);
        bottom_button(1, "CHAR", false);
        bottom_button(2, "SAVE", name[0] != 0);
        bottom_button(3, "CANCEL", true);
        return;
    }
    if (save_win == SaveWin::Saving) {
        line("Saving ...", 80, COLOR_WHITE);
        tft.WriteStringAligned(sd::SavedName(), Font_9x14, Rectangle(0, 100, 320, 16), Alignment::centered, COLOR_WHITE);
        tft.DrawRect(60, 130, 200, 12, COLOR_WHITE);
        tft.FillRect(Rectangle(61, 131, std::max(1, (int)(sd::progress() * 198)), 10), COLOR_YELLOW);
        return;
    }
    const bool ok = save_win == SaveWin::Saved;
    tft.WriteStringAligned(ok ? "SAVED" : "NOT SAVED", Font_11x18, Rectangle(0, 80, 320, 20), Alignment::centered,
                           ok ? COLOR_GREEN : COLOR_RED);
    tft.WriteStringAligned(save_msg, ok ? Font_9x14 : Font_7x10, Rectangle(0, 112, 320, 16), Alignment::centered, COLOR_WHITE);
    if (ok) bottom_button(3, "OK", true);
    else {
        bottom_button(2, "RETRY", true);
        bottom_button(3, "CLOSE", true);
    }
}

static void render_samples()
{
    if (save_win != SaveWin::Off) { render_save_window(); return; }
    const auto& files = sd::Files();
    const int   count = (int)files.size();
    file_sel = std::clamp(file_sel, 0, std::max(0, count - 1));

    // List
    const int lines = 7, lh = 19, y0 = 20, x = 20, w = 292;
    tft.DrawRect(x, y0, w, lines * lh + 2, kGrayFrame);
    if (sd::state() == sd::State::NoCard)
        tft.WriteStringAligned("No SD card", Font_7x10, Rectangle(x, y0, w, lines * lh), Alignment::centered, COLOR_RED);
    else if (count == 0)
        tft.WriteStringAligned("No WAV files in /samples", Font_7x10, Rectangle(x, y0, w, lines * lh),
                               Alignment::centered, kGrayText);
    const int first = std::clamp(file_sel - lines / 2, 0, std::max(0, count - lines));
    for (int l = 0; l < lines && first + l < count; l++) {
        const int  y   = y0 + 1 + l * lh;
        const bool sel = first + l == file_sel;
        if (sel) tft.FillRect(Rectangle(x + 1, y, w - 2, lh), COLOR_YELLOW);
        snprintf(txt, sizeof(txt), "%.31s", files[first + l].c_str());
        tft.WriteStringAligned(txt, Font_9x14, Rectangle(x + 6, y + 1, w - 12, lh), Alignment::centeredLeft,
                               sel ? COLOR_BLACK : COLOR_WHITE);
    }

    // Status
    const int sy = y0 + lines * lh + 2;
    const bool ask = clear_pending();
    if (ask) tft.WriteString("Recording not saved. Push again to clear", x, sy + 4, Font_7x10, COLOR_RED);
    else tft.WriteString(sd::message(), x, sy + 4, Font_7x10, sd::message_is_error() ? COLOR_RED : kGrayText);
    if (sd::Busy()) {
        tft.DrawRect(x, sy + 17, w, 10, COLOR_WHITE);
        tft.FillRect(Rectangle(x + 1, sy + 18, std::max(1, (int)(sd::progress() * (w - 2))), 8),
                     sd::Loading() ? COLOR_GREEN : COLOR_RED);
    }
    const char* path = sd::SourcePath();
    const char* name = std::strrchr(path, '/');
    snprintf(txt, sizeof(txt), "Buffer: %.24s", name ? name + 1 : sd::HasAudio() ? "new recording" : "empty");
    tft.WriteString(txt, x, sy + 32, Font_7x10, kGrayText);
    if (count > 0) {
        snprintf(txt, sizeof(txt), "%d/%d", file_sel + 1, count);
        tft.WriteStringAligned(txt, Font_7x10, Rectangle(x, sy + 32, w, 10), Alignment::centeredRight, kGrayText);
    }

    const bool idle = sd::state() == sd::State::Idle;
    bottom_button(0, "LOAD", idle && count > 0);
    bottom_button(1, "SAVE", idle && sd::HasAudio() && !engine.Recording());
    bottom_button(2, "RESCAN", !sd::Busy());
    bottom_button(3, ask ? "REALLY" : "CLEAR", !sd::Busy() && !engine.Recording() && sd::HasAudio(), ask ? "CLEAR ?" : "BUFFER");
}

static void render_help()
{
    title("HELP  (ENC / UP / DOWN = scroll)");
    const int x = 10, y0 = 34, lh = 16, key_w = 11 * 9;
    for (int i = 0; i < kHelpVisible && help_top + i < kHelpLines; i++) {
        const HelpLine& l = kHelp[help_top + i];
        const int       y = y0 + i * lh;
        if (!l.key) {
            tft.WriteString(l.text, x, y + 1, Font_9x14, COLOR_CYAN);
            continue;
        }
        tft.WriteString(l.key, x, y + 1, Font_9x14, COLOR_YELLOW);
        tft.WriteString(l.text, x + key_w, y + 1, Font_9x14, COLOR_WHITE);
    }
    // scroll bar
    const int bx = 314, by = y0, bh = kHelpVisible * lh;
    tft.FillRect(Rectangle(bx, by, 3, bh), kGrayFill);
    const int th = std::max(8, bh * kHelpVisible / kHelpLines);
    const int ty = by + (bh - th) * help_top / std::max(1, kHelpLines - kHelpVisible);
    tft.FillRect(Rectangle(bx, ty, 3, th), kGrayText);
}

void Render()
{
    tft.Fill(COLOR_BLACK);
    tab_bar();
    const bool shift = shift_held();
    switch (page) {
        case PG_GRAIN: render_grain_page(); break;
        case PG_LFO: render_lfo(); break;
        case PG_MOD: if (cal_step != CAL_OFF) render_calibration(); else render_mod(); break;
        case PG_PRESETS: render_presets(shift); break;
        case PG_SOUND: render_sound(); break;
        case PG_MIDI: render_midi(); break;
        case PG_SAMPLES: render_samples(); break;
        case PG_HELP: render_help(); break;
        default: break;
    }
}

} // namespace ui
} // namespace app
