// WYATT hwtest - pages, buttons, encoders, LED and display
#include "ui.h"
#include "analog.h"
#include "card.h"
#include "memory.h"
#include "midi_test.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

using namespace daisy;

namespace app {
namespace ui {

static constexpr const char* kPageNames[PG_COUNT]
    = { "WYATT hwtest", "CONTROLS", "CV / GATE", "AUDIO", "MIDI", "SD CARD", "MEMORY", "DISPLAY" };

// Page where an item is tested
static constexpr Page kItemPage[IT_COUNT] = { PG_CONTROLS, PG_CONTROLS, PG_CONTROLS, PG_CONTROLS, PG_CV, PG_CV, PG_AUDIO,
                                              PG_AUDIO, PG_MIDI, PG_MIDI, PG_CARD, PG_MEMORY, PG_MEMORY, PG_DISPLAY };

static Page page_ = PG_SUMMARY;
Page        CurrentPage() { return page_; }

// ---------------------------------------------------------------------------
// Buttons and encoders. They are tested on every page
// ---------------------------------------------------------------------------
struct ButtonInfo {
    int         id;
    const char* name;
};
static constexpr ButtonInfo kButtons[] = {
    { W::S_TOP1, "TOP1" }, { W::S_TOP2, "TOP2" }, { W::S_TOP3, "TOP3" }, { W::S_TOP4, "TOP4" },
    { W::S_ENC1, "" }, { W::S_ENC2, "" }, { W::S_ENC3, "" }, { W::S_ENC4, "" },
    { W::S_SHIFT, "SHIFT" }, { W::S_FUNC, "FUNC" }, { W::S_PAGE_UP, "UP" }, { W::S_PAGE_DOWN, "DOWN" }, { W::S_REC, "REC" },
};
static constexpr int kButtonCount = sizeof(kButtons) / sizeof(kButtons[0]);
static constexpr int kFirstPush = 4, kFirstSmall = 8;

static bool pressed_[kButtonCount]  = {}; // since the start
static bool released_[kButtonCount] = {}; // after it was pressed

static int           encoder_[4] = {}, left_[4] = {}, right_[4] = {};
static constexpr int kTurns = 5; // steps in each direction
static bool          encoder_ok(int i) { return left_[i] >= kTurns && right_[i] >= kTurns; }

static constexpr uint32_t kHoldTime  = 2000; // ms
static int                held_      = -1;   // button that is held for the next page
static uint32_t           held_since_ = 0;

static analog::Output output_       = analog::OUT_OFF;
static bool           slow_sine_    = false;
static int            full_screen_  = 0; // 0 = off, else color
static bool           note_on_      = false;
static constexpr TFT_COLOR kFullColors[] = { COLOR_BLACK, COLOR_WHITE, COLOR_RED, COLOR_GREEN, COLOR_BLUE, COLOR_BLACK };
static constexpr int       kFullCount    = sizeof(kFullColors) / sizeof(kFullColors[0]);

static void open_page(int page)
{
    if (note_on_) midi::SendNote(false);
    note_on_     = false;
    full_screen_ = 0;
    slow_sine_   = false;
    output_      = analog::OUT_OFF; // no sound on the other pages
    analog::SetSlowSine(false);
    analog::SetOutput(output_);
    page_ = static_cast<Page>((page + PG_COUNT) % PG_COUNT);
}

// Some things only a person can see or hear
static int item_to_confirm()
{
    switch (page_) {
        case PG_CONTROLS: return IT_LED;
        case PG_AUDIO: return IT_AUDIO_OUT;
        case PG_MIDI: return IT_MIDI_OUT;
        case PG_DISPLAY: return IT_DISPLAY;
        default: return -1;
    }
}

static void function_button()
{
    switch (page_) {
        case PG_SUMMARY: card::SaveReport(); break;
        case PG_CV:
            slow_sine_ = !slow_sine_;
            analog::SetSlowSine(slow_sine_);
            break;
        case PG_AUDIO: analog::StartLoop(); break;
        case PG_MIDI:
            if (!note_on_) midi::StartLoop();
            break;
        case PG_CARD: card::StartTest(); break;
        case PG_MEMORY: memory::StartTest(); break;
        case PG_DISPLAY: full_screen_ = (full_screen_ + 1) % kFullCount; break;
        default: break;
    }
}

void ProcessInput()
{
    hw.ProcessDigitalControls();

    bool all = true;
    for (int i = 0; i < kButtonCount; i++) {
        const int id = kButtons[i].id;
        if (hw.SwitchRisingEdge(id)) pressed_[i] = true;
        if (pressed_[i] && !hw.SwitchState(id)) released_[i] = true;
        all = all && released_[i];
    }
    if (all) SetState(IT_BUTTONS, OK);

    all = true;
    for (int i = 0; i < 4; i++) {
        const int n = hw.EncoderInc(i, false);
        encoder_[i] += n;
        if (n > 0) right_[i] += n;
        if (n < 0) left_[i] -= n;
        all = all && encoder_ok(i);
        if (n != 0 && i == 0 && page_ == PG_AUDIO) {
            output_ = static_cast<analog::Output>(std::clamp((int)output_ + n, 0, (int)analog::OUT_COUNT - 1));
            analog::SetOutput(output_);
        }
    }
    if (all) SetState(IT_ENCODERS, OK);

    const bool shift = hw.SwitchState(W::S_SHIFT);
    const bool func  = hw.SwitchRisingEdge(W::S_FUNC);
    if (shift && hw.SwitchRisingEdge(W::S_PAGE_DOWN)) open_page(page_ + 1);
    else if (shift && hw.SwitchRisingEdge(W::S_PAGE_UP)) open_page(page_ - 1);
    else if (shift && func) {
        const int item = item_to_confirm();
        if (item >= 0) SetState(item, GetState(item) == OK ? FAIL : OK);
    }
    else if (func) function_button();

    if (page_ == PG_MIDI && midi::LoopResult().run != Run::RUNNING) {
        if (hw.SwitchRisingEdge(W::S_REC)) midi::SendNote(note_on_ = true);
    }
    if (note_on_ && !hw.SwitchState(W::S_REC)) midi::SendNote(note_on_ = false);

    // Second way to the next page, in case SHIFT, UP or DOWN is defective
    const uint32_t now = System::GetNow();
    for (int i = 0; i < kButtonCount; i++) {
        const int id = kButtons[i].id;
        if (id != W::S_SHIFT && id != W::S_REC && !shift && hw.SwitchRisingEdge(id)) {
            held_       = i;
            held_since_ = now;
        }
    }
    if (held_ >= 0 && !hw.SwitchState(kButtons[held_].id)) held_ = -1;
    if (held_ >= 0 && now - held_since_ >= kHoldTime) {
        held_ = -1;
        open_page(page_ + 1);
    }
}

static int count(State s)
{
    int n = 0;
    for (int i = 0; i < IT_COUNT; i++) n += GetState(i) == s;
    return n;
}

void UpdateLed()
{
    int color = -1; // off
    if (page_ == PG_CONTROLS) { // red, green, off
        const int t = System::GetNow() / 600 % 3;
        color       = t == 0 ? W::LED_RED : t == 1 ? W::LED_GREEN : -1;
    }
    else if (page_ == PG_CV) color = analog::GateIn().on ? W::LED_GREEN : -1;
    else if (count(FAIL)) color = W::LED_RED;
    else if (count(OK) == IT_COUNT) color = W::LED_GREEN;
    if (color < 0) hw.SetLed(W::LED_RED, false); // switches both off
    else hw.SetLed(static_cast<W::Leds>(color), true);
    hw.UpdateLeds();
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
static constexpr TFT_COLOR kStateColors[3] = { kGrayText, COLOR_LIGHT_GREEN, COLOR_RED };

static void text(int x, int y, TFT_COLOR color, const char* fmt, ...) __attribute__((format(printf, 4, 5)));
static void text(int x, int y, TFT_COLOR color, const char* fmt, ...)
{
    char    line[54];
    va_list va;
    va_start(va, fmt);
    vsnprintf(line, sizeof(line), fmt, va);
    va_end(va);
    tft.WriteString(line, x, y, Font_7x10, color);
}
// printf of the small C library cannot print decimals
struct Number {
    char s[24];
};
static Number number(float v, int decimals, int width = 0)
{
    static constexpr int kScale[] = { 1, 10, 100 };
    const int            n = (int)std::lround(std::clamp(v, -9999.f, 99999.f) * kScale[decimals]), a = std::abs(n);
    char                 digits[24];
    if (decimals) snprintf(digits, sizeof(digits), "%s%d.%0*d", n < 0 ? "-" : "", a / kScale[decimals], decimals, a % kScale[decimals]);
    else snprintf(digits, sizeof(digits), "%d", n);
    Number r;
    snprintf(r.s, sizeof(r.s), "%*s", width, digits);
    return r;
}
static void centered(int x, int y, int w, TFT_COLOR color, const char* s)
{
    tft.WriteStringAligned(s, Font_7x10, Rectangle(x, y, w, 10), Alignment::centered, color);
}
static void state_text(int x, int y, State s) { text(x, y, kStateColors[s], "%s", kStateNames[s]); }
static void state_line(int y, int item)
{
    text(10, y, COLOR_WHITE, "%s", kItemNames[item]);
    state_text(90, y, GetState(item));
}

// Frame with the states open / pressed / tested
static void cell(int x, int y, int w, int h, bool active, bool ok)
{
    if (active) tft.FillRect(Rectangle(x, y, w, h), COLOR_YELLOW);
    else tft.DrawRect(x, y, w - 1, h - 1, ok ? COLOR_LIGHT_GREEN : kGrayFrame);
}
static void button(int i, int x, int y, int w, int h, const char* name)
{
    const bool on = hw.SwitchState(kButtons[i].id);
    cell(x, y, w, h, on, released_[i]);
    centered(x, y + (h - 10) / 2, w, on ? COLOR_BLACK : released_[i] ? COLOR_LIGHT_GREEN : COLOR_WHITE, name);
}

static void footer(const char* line1, const char* line2 = "SHIFT+UP/DOWN: page")
{
    tft.DrawLine(0, 211, 319, 211, kGrayFrame);
    centered(0, 214, 320, COLOR_YELLOW, line1);
    centered(0, 227, 320, kGrayText, line2);
}

static void summary_page()
{
    const int ok = count(OK), failed = count(FAIL);
    text(10, 27, ok == IT_COUNT ? COLOR_LIGHT_GREEN : COLOR_WHITE, "%d of %d OK", ok, (int)IT_COUNT);
    if (failed) text(110, 27, COLOR_RED, "%d ERROR%s", failed, failed > 1 ? "S" : "");
    text(250, 27, kGrayText, "%s", kVersion);
    for (int i = 0; i < IT_COUNT; i++) {
        const int x = i < 7 ? 5 : 163, y = 43 + i % 7 * 20;
        tft.DrawRect(x, y, 151, 16, GetState(i) == OPEN ? kGrayFrame : kStateColors[GetState(i)]);
        text(x + 6, y + 4, COLOR_WHITE, "%s", kItemNames[i]);
        if (GetState(i) == OPEN) text(x + 104, y + 4, kGrayText, "page %d", kItemPage[i] + 1);
        else text(x + 104, y + 4, kStateColors[GetState(i)], "%s", kStateNames[GetState(i)]);
    }
    const char* board = "Daisy Seed";
    switch (hw.seed.CheckBoardVersion()) {
        case DaisySeed::BoardVersion::DAISY_SEED: board = "Daisy Seed (AK4556)"; break;
        case DaisySeed::BoardVersion::DAISY_SEED_1_1: board = "Daisy Seed 1.1 (WM8731)"; break;
        case DaisySeed::BoardVersion::DAISY_SEED_2_DFM: board = "Daisy Seed 2 DFM (PCM3060)"; break;
    }
    if (card::ReportMessage()[0]) centered(0, 189, 320, COLOR_CYAN, card::ReportMessage());
    else {
        char line[54];
        snprintf(line, sizeof(line), "%s, %d MHz", board, (int)(System::GetSysClkFreq() / 1000000));
        centered(0, 189, 320, kGrayText, line);
    }
    footer("FUNC: save the results to the SD card", "SHIFT+UP/DOWN or any button 2 s: page");
}

static void controls_page()
{
    char s[24];
    for (int i = 0; i < 4; i++) {
        const int x = 5 + i * 79, w = 73;
        button(i, x, 25, w, 20, kButtons[i].name);

        // encoder: counter, both directions, push
        const bool push = hw.SwitchState(kButtons[kFirstPush + i].id), pushed = released_[kFirstPush + i];
        cell(x, 51, w, 48, push, pushed && encoder_ok(i));
        snprintf(s, sizeof(s), "ENC%d %d", i + 1, encoder_[i]);
        centered(x, 55, w, push ? COLOR_BLACK : COLOR_WHITE, s);
        const TFT_COLOR open = push ? COLOR_BLACK : kGrayText, done = push ? COLOR_BLACK : COLOR_LIGHT_GREEN;
        text(x + 8, 70, left_[i] >= kTurns ? done : open, "<%d", std::min(left_[i], kTurns));
        text(x + 48, 70, right_[i] >= kTurns ? done : open, "%d>", std::min(right_[i], kTurns));
        centered(x, 85, w, pushed ? done : open, "PUSH");

        // pot: value, range so far, noise
        const analog::Range& r = analog::Pot(i);
        cell(x, 105, w, 48, false, analog::PotOk(i));
        snprintf(s, sizeof(s), "POT%d %d", i + 1, (int)std::lround(r.now * 1000.f));
        centered(x, 109, w, COLOR_WHITE, s);
        const int low = std::clamp((int)(r.low * 65.f), 0, 65), high = std::clamp((int)(r.high * 65.f), 0, 65);
        const int now = std::clamp((int)(r.now * 63.f), 0, 63);
        tft.DrawRect(x + 3, 122, 66, 11, kGrayFrame);
        if (high >= low) tft.FillRect(Rectangle(x + 4 + low, 123, high - low + 1, 10), COLOR_DARK_GREEN);
        tft.FillRect(Rectangle(x + 4 + now, 123, 3, 10), COLOR_YELLOW);
        snprintf(s, sizeof(s), "+-%s", number(r.noise * 500.f, 1).s);
        centered(x, 138, w, kGrayText, s);
    }
    for (int i = kFirstSmall; i < kButtonCount; i++) button(i, 5 + (i - kFirstSmall) * 63, 159, 58, 20, kButtons[i].name);
    text(10, 187, COLOR_WHITE, "LED of REC: red, green, off?");
    state_text(270, 187, GetState(IT_LED));
    text(10, 199, kGrayText, "Encoders: 5 steps each way. Pots: end to end");
    footer("SHIFT+FUNC: LED is OK / ERROR");
}

static void cv_page()
{
    for (int i = 0; i < 3; i++) {
        const analog::Range& r  = analog::Cv(i);
        const int            y  = 27 + i * 38;
        const bool           ok = analog::CvOk(i);
        const auto at = [](float v) { return std::clamp((int)(160.f + v * 29.f), 11, 309); }; // -5 to 5 V
        text(10, y, ok ? COLOR_LIGHT_GREEN : COLOR_WHITE, "CV%d %s V", i + 1, number(r.now, 2, 6).s);
        text(115, y, kGrayText, "swing %s V  noise %d mV", number(std::max(0.f, r.high - r.low), 1).s, (int)std::max(0.f, r.noise * 1000.f));
        tft.DrawRect(10, y + 13, 300, 14, ok ? COLOR_LIGHT_GREEN : kGrayFrame);
        if (r.high >= r.low) tft.FillRect(Rectangle(at(r.low), y + 14, at(r.high) - at(r.low) + 1, 13), COLOR_DARK_GREEN);
        tft.DrawLine(160, y + 14, 160, y + 26, kGrayFrame);
        tft.FillRect(Rectangle(at(r.now) - 1, y + 14, 3, 13), COLOR_YELLOW);
    }
    const analog::Gate g = analog::GateIn();
    cell(10, 143, 60, 20, g.on, GetState(IT_GATE) == OK);
    centered(10, 148, 60, g.on ? COLOR_BLACK : GetState(IT_GATE) == OK ? COLOR_LIGHT_GREEN : COLOR_WHITE, "GATE");
    text(80, 148, COLOR_WHITE, "count %lu, last %d ms", (unsigned long)g.count, (int)g.length_ms);

    text(10, 171, kGrayText, "CV: change every input by 2 V or more");
    text(10, 184, kGrayText, "No CV source? Patch an audio output to CV");
    text(10, 197, COLOR_ORANGE, "GATE: positive gates only, 5 to 10 V");
    footer(slow_sine_ ? "FUNC: test signal at the outputs is ON" : "FUNC: test signal at the outputs is OFF");
}

static void audio_page()
{
    static constexpr const char* kSides[2]                      = { "IN L", "IN R" };
    static constexpr const char* kOutputs[analog::OUT_COUNT] = { "OFF", "LEFT", "RIGHT", "LEFT + RIGHT", "INPUT -> OUTPUT" };
    for (int s = 0; s < 2; s++) {
        const int   y  = 27 + s * 18;
        const float db = analog::Level(s);
        const int   w  = std::clamp((int)((db + 80.f) * 200.f / 80.f), 0, 200);
        text(10, y + 1, analog::InputOk(s) ? COLOR_LIGHT_GREEN : COLOR_WHITE, "%s", kSides[s]);
        tft.DrawRect(45, y, 201, 12, analog::InputOk(s) ? COLOR_LIGHT_GREEN : kGrayFrame);
        tft.FillRect(Rectangle(46, y + 1, w, 11), db > -1.f ? COLOR_RED : COLOR_YELLOW);
        text(255, y + 1, COLOR_WHITE, "%d dB", (int)std::lround(std::max(db, -99.f)));
    }
    text(10, 67, COLOR_WHITE, "ENC1: 1 kHz at");
    text(115, 67, output_ == analog::OUT_OFF ? kGrayText : COLOR_YELLOW, "%s", kOutputs[output_]);

    const analog::Loop& l = analog::LoopResult();
    tft.DrawRect(5, 84, 309, 78, kGrayFrame);
    text(12, 89, COLOR_YELLOW, "Loop test: cables OUT L-IN L, OUT R-IN R");
    if (l.run == Run::RUNNING) text(12, 110, COLOR_CYAN, "measuring ...");
    if (l.run == Run::DONE) {
        text(12, 104, kGrayText, "side   level  other side   noise");
        for (int s = 0; s < 2; s++) {
            text(12, 118 + s * 13, COLOR_WHITE, "%s  %s dB   %s dB  %s dB", s ? "R" : "L", number(l.gain[s], 1, 6).s,
                 number(std::max(l.crosstalk[s], -99.f), 0, 5).s, number(std::max(l.noise[s], -99.f), 0, 4).s);
            state_text(270, 118 + s * 13, l.ok[s] ? OK : FAIL);
        }
        if (l.swapped) text(12, 146, COLOR_ORANGE, "Left and right are swapped");
        else if (!l.ok[0] || !l.ok[1]) text(12, 146, COLOR_ORANGE, "Check the cables");
    }
    state_line(170, IT_AUDIO_IN);
    state_line(184, IT_AUDIO_OUT);
    text(150, 170, kGrayText, "signal over -40 dB");
    text(150, 184, kGrayText, "listen, SHIFT+FUNC");
    footer("FUNC: loop test   SHIFT+FUNC: OUT is OK");
}

static void midi_page()
{
    const midi::Loop& l = midi::LoopResult();
    tft.DrawRect(5, 26, 309, 46, kGrayFrame);
    text(12, 31, COLOR_YELLOW, "Loop test: cable MIDI OUT - MIDI IN");
    if (l.run == Run::RUNNING) text(12, 45, COLOR_CYAN, "%d of %d", l.received, midi::kMessages);
    if (l.run == Run::DONE) {
        text(12, 45, COLOR_WHITE, "%d of %d received, %d wrong", l.received, midi::kMessages, l.wrong);
        if (l.received) text(12, 58, kGrayText, "longest time %s ms", number((float)l.longest_us / 1000.f, 1).s);
        else text(12, 58, COLOR_ORANGE, "Check the cable (TRS type B)");
    }
    text(10, 79, COLOR_WHITE, "Received: %lu", (unsigned long)midi::Count());
    for (int i = 0; i < midi::kLines; i++) text(20, 93 + i * 13, i ? kGrayText : COLOR_CYAN, "%s", midi::Line(i));
    if (note_on_) text(215, 79, COLOR_YELLOW, "NOTE ON sent");
    state_line(170, IT_MIDI_IN);
    state_line(184, IT_MIDI_OUT);
    text(150, 170, kGrayText, "any message");
    text(150, 184, kGrayText, "REC: send note C4");
    footer("FUNC: loop test   SHIFT+FUNC: OUT is OK");
}

static void card_page()
{
    static constexpr const char* kSteps[card::STEPS] = { "Write 25 MHz", "Read  25 MHz", "Read  50 MHz" };
    const card::Info&            c                   = card::CardInfo();
    const card::Result&          r                   = card::TestResult();
    if (c.found) text(10, 30, COLOR_WHITE, "Card: %s GB, %s", number(c.gigabyte, 1).s, c.format);
    else text(10, 30, kGrayText, "No card found");
    for (int i = 0; i < card::STEPS; i++) {
        const int y = 52 + i * 18;
        text(10, y, COLOR_WHITE, "%s", kSteps[i]);
        if (r.outcome[i] == card::PASSED) {
            text(110, y, COLOR_LIGHT_GREEN, "OK");
            text(150, y, COLOR_WHITE, "%s MB/s", number(r.speed[i], 1).s);
        }
        else if (r.outcome[i] == card::ERROR) text(110, y, i == card::READ_FAST ? COLOR_ORANGE : COLOR_RED, "ERROR");
        else if (r.run == Run::RUNNING && r.step == i) text(110, y, COLOR_CYAN, "%d %%", card::Progress());
        else text(110, y, kGrayText, "-");
    }
    if (r.error[0]) text(10, 108, COLOR_ORANGE, "%s", r.error);
    state_line(128, IT_SD);
    text(10, 150, kGrayText, "Writes 1 MB, reads it back and deletes it.");
    text(10, 163, kGrayText, "Your files are not touched.");
    text(10, 176, kGrayText, "The firmwares use 25 MHz, 50 MHz is only");
    text(10, 189, kGrayText, "for information.");
    footer(r.run == Run::RUNNING ? "testing, do not remove the card" : "FUNC: start the test");
}

static void memory_page()
{
    const memory::Result& r = memory::TestResult();
    state_line(32, IT_SDRAM);
    text(150, 32, kGrayText, "64 MB, every word twice");
    tft.DrawRect(10, 48, 300, 14, kGrayFrame);
    tft.FillRect(Rectangle(11, 49, std::clamp(r.progress, 0, 100) * 299 / 100, 13), r.sdram_errors ? COLOR_RED : COLOR_YELLOW);
    if (r.sdram_errors)
        text(10, 68, COLOR_RED, "%lu errors, first at 0x%07lX", (unsigned long)r.sdram_errors, (unsigned long)r.first_error);
    state_line(96, IT_FLASH);
    text(150, 96, kGrayText, "8 MB, 4 KB of it");
    if (r.flash_message[0]) text(10, 112, GetState(IT_FLASH) == OK ? kGrayText : COLOR_RED, "Erase, write, restore: %s", r.flash_message);
    if (r.flash_details[0]) text(10, 125, COLOR_ORANGE, "%s", r.flash_details);
    text(10, 150, kGrayText, "Presets and calibration of the other");
    text(10, 163, kGrayText, "firmwares are not touched.");
    footer(r.run == Run::RUNNING ? "testing ..." : "FUNC: start the test");
}

static void display_page()
{
    if (full_screen_ > 0) {
        tft.Fill(kFullColors[full_screen_]);
        return;
    }
    static constexpr TFT_COLOR   kBars[]  = { COLOR_WHITE, COLOR_YELLOW, COLOR_CYAN, COLOR_GREEN, COLOR_PINK, COLOR_RED, COLOR_BLUE, COLOR_ORANGE };
    static constexpr const char* kNames[] = { "white", "yel", "cyan", "green", "pink", "red", "blue", "orng" };
    static constexpr TFT_COLOR   kGrays[] = { COLOR_BLACK, COLOR_DARK_GRAY, COLOR_GRAY, COLOR_MEDIUM_GRAY, COLOR_LIGHT_GRAY, COLOR_WHITE };
    for (int i = 0; i < 8; i++) {
        tft.FillRect(Rectangle(8 + i * 38, 28, 38, 50), kBars[i]);
        centered(8 + i * 38, 81, 38, kGrayText, kNames[i]);
    }
    for (int i = 0; i < 6; i++) tft.FillRect(Rectangle(10 + i * 50, 98, 50, 24), kGrays[i]);
    tft.WriteString("Font 6x8 ABC abc 0123456789", 10, 128, Font_6x8, COLOR_WHITE);
    text(10, 140, COLOR_WHITE, "Font 7x10 ABC abc 0123456789");
    tft.WriteString("Font 11x18 ABC 0123", 10, 154, Font_11x18, COLOR_WHITE);
    text(10, 180, COLOR_WHITE, "%d pictures per second", (int)tft.Fps());
    state_line(196, IT_DISPLAY);
    footer("FUNC: full colors  SHIFT+FUNC: OK / ERROR");
    tft.DrawRect(0, 0, 319, 239, COLOR_RED); // all four edges have to be visible
}

void Render()
{
    tft.Fill(COLOR_BLACK);
    if (page_ != PG_DISPLAY || full_screen_ == 0) {
        tft.WriteString(kPageNames[page_], 10, 4, Font_9x14, COLOR_YELLOW);
        text(289, 6, kGrayText, "%d/%d", page_ + 1, (int)PG_COUNT);
        tft.DrawLine(0, 20, 319, 20, kGrayFrame);
    }
    switch (page_) {
        case PG_SUMMARY: summary_page(); break;
        case PG_CONTROLS: controls_page(); break;
        case PG_CV: cv_page(); break;
        case PG_AUDIO: audio_page(); break;
        case PG_MIDI: midi_page(); break;
        case PG_CARD: card_page(); break;
        case PG_MEMORY: memory_page(); break;
        case PG_DISPLAY: display_page(); break;
        default: break;
    }
}

} // namespace ui
} // namespace app
