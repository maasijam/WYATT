// WYATT dada - building blocks of the display
#include "widgets.h"
#include "cv.h"
#include "sample_io.h"
#include "sounds.h"
#include "voice.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace daisy;

namespace app {
namespace ui {

static char txt[48];

// ---------------------------------------------------------------------------
// Boxes, in the style of tft_lib but at any position
// ---------------------------------------------------------------------------
static void label_text(int x, int y, const char* label)
{
    tft.WriteStringAligned(label, Font_7x10, Rectangle(x, y - 1, kBoxW, 26), Alignment::centered, COLOR_WHITE);
}

void ValueBox(int x, int y, const char* label, const char* value, TFT_COLOR color)
{
    tft.DrawRect(x, y, kBoxW, kBoxH, COLOR_WHITE);
    tft.FillRect(Rectangle(x + 1, y + 20, kBoxW - 1, 16), kGrayFill);
    label_text(x, y, label);
    tft.WriteStringAligned(value, Font_7x10, Rectangle(x, y + 21, kBoxW, 15), Alignment::centered, color);
}

void Bar(int x, int y, const char* label, int value)
{
    const int at = std::clamp(value, 0, 100) * 61 / 100;
    tft.DrawRect(x, y, kBoxW, kBoxH, COLOR_WHITE);
    tft.FillRect(Rectangle(x + 1, y + 21, kBoxW - 1, 15), COLOR_YELLOW);
    tft.FillRect(Rectangle(x + 1 + at, y + 22, 6, 14), COLOR_BLACK);
    label_text(x, y, label);
}

void BipolarBar(int x, int y, const char* label, int value, int range)
{
    tft.DrawRect(x, y, kBoxW, kBoxH, COLOR_WHITE);
    label_text(x, y, label);
    tft.FillRect(Rectangle(x + 1, y + 21, kBoxW - 1, 15), kGrayFill);
    // the center line is always visible, the bar starts next to it. Every value except 0 is visible
    const int mid = x + kBoxW / 2;
    const int len = value == 0 ? 0 : std::clamp((std::abs(value) * (kBoxW / 2 - 1) + range / 2) / range, 1, kBoxW / 2 - 1);
    if (value > 0) tft.FillRect(Rectangle(mid + 1, y + 21, len, 15), COLOR_YELLOW);
    else if (value < 0) tft.FillRect(Rectangle(mid - len, y + 21, len, 15), COLOR_YELLOW);
    tft.DrawLine(mid, y + 21, mid, y + 35, COLOR_WHITE);
}

void InfoBox(int x, int y, int w, const char* label, const char* value, TFT_COLOR color)
{
    tft.DrawRect(x, y, w, kBoxH, COLOR_WHITE);
    tft.WriteStringAligned(label, Font_7x10, Rectangle(x, y - 1, w, 26), Alignment::centered, COLOR_WHITE);
    tft.WriteStringAligned(value, Font_7x10, Rectangle(x, y + 20, w, 16), Alignment::centered, color);
}

void Button(int pos, const char* label, bool enabled)
{
    const int x = ColumnX(pos), y = 208;
    if (enabled) tft.FillRect(Rectangle(x, y, kBoxW, 24), kGrayFill);
    else tft.DrawRect(x, y, kBoxW - 1, 23, kGrayFrame);
    tft.WriteStringAligned(label, Font_7x10, Rectangle(x, y, kBoxW, 24), Alignment::centered, enabled ? COLOR_WHITE : kGrayOff);
}

void Pot(int pos, float value, float setting, bool bipolar, const char* label, const char* hint, float waiting)
{
    const int x = ColumnX(pos), y = 204;
    const int knob = (int)(std::clamp(value, 0.f, 1.f) * 61.f + .5f), set = (int)(std::clamp(setting, 0.f, 1.f) * 61.f + .5f);
    tft.DrawRect(x, y, kBoxW, 23, COLOR_WHITE);
    tft.FillRect(Rectangle(x + 1, y + 15, kBoxW - 1, 8), COLOR_YELLOW);
    tft.FillRect(Rectangle(x + 1 + knob, y + 16, 6, 7), COLOR_BLACK);
    if (waiting >= 0.f && set != knob) tft.DrawRect(x + 1 + set, y + 15, 6, 7, COLOR_BLACK);
    if (waiting >= 0.f) tft.FillRect(Rectangle(x + 3 + (int)(std::min(waiting, 1.f) * 61.f + .5f), y + 15, 2, 8), COLOR_RED);
    if (bipolar) tft.DrawLine(x + 34, y + 12, x + 34, y + 14, COLOR_WHITE);
    tft.WriteStringAligned(label, Font_7x10, Rectangle(x, y + 3, kBoxW, 10), Alignment::centered, COLOR_WHITE);
    tft.WriteStringAligned(hint, Font_6x8, Rectangle(x - 3, y + 26, kBoxW + 8, 8), Alignment::centered, COLOR_CYAN);
}

void Meter(int x, int y, int w, int h, float level, bool active)
{
    tft.DrawRect(x, y, w, h, kGrayFrame);
    // -48 .. 0 dB
    const float db  = 20.f * std::log10(level + 1e-6f);
    const int   len = (int)(std::clamp((db + 48.f) / 48.f, 0.f, 1.f) * (float)(w - 1));
    if (len > 0) tft.FillRect(Rectangle(x + 1, y + 1, len, h - 1), !active ? kGrayOff : level >= 0.98f ? COLOR_RED : COLOR_GREEN);
}

void Title(const char* text)
{
    tft.WriteStringAligned(text, Font_7x10, Rectangle(0, 19, 320, 12), Alignment::centered, kGrayText);
}

void RowMarker(int y, bool selected) { tft.FillRect(Rectangle(0, y, 6, kBoxH + 1), selected ? COLOR_YELLOW : kGrayOff); }

// ---------------------------------------------------------------------------
// Slots
// ---------------------------------------------------------------------------
const char* SlotName(int slot)
{
    static char name[kSlots][12];
    char*       out = name[slot];
    const int   snd = SlotVal(slot, SP_MODEL);
    if (snd != SND_SAMPLE) return kSoundNames[snd];
    const char* path = sd::Path(slot);
    if (!path[0]) return sd::Loading(slot) ? "loading" : "NO SAMPLE";
    const char* file = std::strrchr(path, '/');
    file             = file ? file + 1 : path;
    const int len    = std::min<int>(11, (int)std::strlen(file) - 4);
    for (int i = 0; i < len; i++) out[i] = file[i] >= 32 && file[i] < 127 ? file[i] : '?';
    out[std::max(0, len)] = 0;
    return out;
}

// true for a short time after every hit
static bool flash(int slot)
{
    static uint32_t count[kSlots] = {}, since[kSlots] = {};
    static bool     on[kSlots]    = {};
    const uint32_t  now = System::GetNow(), hits = Hits(slot);
    if (hits != count[slot]) {
        count[slot] = hits;
        since[slot] = now;
        on[slot]    = true;
    }
    if (now - since[slot] > 70) on[slot] = false;
    return on[slot];
}

void SlotStrip(int selected)
{
    for (int i = 0; i < kSlots; i++) {
        const int  x = ColumnX(i), y = 11;
        const bool mute = SlotVal(i, SP_MUTE), sel = i == selected;
        if (sel) tft.FillRect(Rectangle(x, y, kBoxW + 1, 14), COLOR_YELLOW);
        else tft.FillRect(Rectangle(x, y + 13, kBoxW + 1, 1), flash(i) && !mute ? COLOR_YELLOW : kGrayOff);
        const char* name = SlotName(i);
        if (mute) snprintf(txt, sizeof(txt), "MUTE");
        else snprintf(txt, sizeof(txt), "%s%s", std::strlen(name) < 9 ? (i == 0 ? "1 " : i == 1 ? "2 " : i == 2 ? "3 " : "4 ") : "", name);
        tft.WriteStringAligned(txt, Font_6x8, Rectangle(x, y, kBoxW + 1, 14), Alignment::centered,
                               sel ? COLOR_BLACK : mute ? kGrayOff : COLOR_WHITE);
    }
}

// ---------------------------------------------------------------------------
// Step grid of the BEAT page
// ---------------------------------------------------------------------------
static constexpr int kGridX = 70, kGridY = 37, kLane = 28, kCellW = 13, kCellH = 22;
static int           cell_x(int s) { return kGridX + s * 15 + s / 4 * 3; }

void StepGrid(int selected, int cursor)
{
    const int shown = seq.Queued() >= 0 ? seq.Queued() : seq.Current(); // the selected pattern can be edited before it starts
    const bool live = shown == seq.Current();
    for (int t = 0; t < kSlots; t++) {
        const Track& tr   = pattern[shown].track[t];
        const int    y    = kGridY + t * kLane;
        const bool   mute = SlotVal(t, SP_MUTE), sel = t == selected;
        const Mask   m    = ComputeMask(tr, t, cv::LiveValue(SlotId(t, SP_DENS)) * 0.01f);
        const int    n    = std::clamp<int>(tr.length, 1, kSteps);

        // name, below: length and speed if they are not 16 x 1/16
        tft.FillRect(Rectangle(0, y, 4, kCellH + 1), sel ? COLOR_YELLOW : kGrayOff);
        tft.WriteString(SlotName(t), 8, y + 2, Font_6x8, mute ? kGrayOff : flash(t) ? COLOR_YELLOW : COLOR_WHITE);
        if (mute) snprintf(txt, sizeof(txt), "MUTE");
        else if (n != kSteps && tr.speed != SPEED_16) snprintf(txt, sizeof(txt), "%d %s", n, kSpeedNames[tr.speed]);
        else if (n != kSteps) snprintf(txt, sizeof(txt), "%d STEPS", n);
        else if (tr.speed != SPEED_16) snprintf(txt, sizeof(txt), "%s", kSpeedNames[tr.speed]);
        else txt[0] = 0;
        tft.WriteString(txt, 8, y + 13, Font_6x8, kGrayText);

        const int play = live && seq.Running() && !seq.Waiting() ? seq.StepOf(t) : -1;
        for (int s = 0; s < n; s++) {
            const Step& st = tr.step[s];
            const int   x  = cell_x(s);
            tft.DrawRect(x, y, kCellW, kCellH, s % 4 == 0 ? COLOR_WHITE : kGrayFrame);
            const bool ghost = m.ghost >> s & 1, on = st.chance > 0;
            if (ghost) tft.FillRect(Rectangle(x + 4, y + kCellH - 6, 6, 4), mute ? kGrayOff : COLOR_ORANGE);
            if (on) {
                const bool      thin   = !(m.on >> s & 1);
                const bool      random = st.chance < 100;
                const TFT_COLOR c      = mute || thin ? kGrayOff : random ? COLOR_CYAN : COLOR_YELLOW;
                // height: accent, for random steps the chance
                const int h = std::max(3, (random ? st.chance : st.accent) * (kCellH - 3) / 100);
                tft.FillRect(Rectangle(x + 2, y + kCellH - 1 - h, kCellW - 3, h), c);
                // a roll is cut into its hits
                for (int r = 1; r < st.roll; r++) tft.FillRect(Rectangle(x + 1 + r * (kCellW - 1) / st.roll, y + 1, 1, kCellH - 1), COLOR_BLACK);
                if (st.cond != C_ALWAYS) {
                    tft.FillRect(Rectangle(x + 4, y + 2, 6, 5), COLOR_BLACK);
                    tft.FillRect(Rectangle(x + 5, y + 3, 4, 3), COLOR_WHITE);
                }
            }
            if (s == play) tft.FillRect(Rectangle(x, y + kCellH + 2, kCellW + 1, 2), COLOR_GREEN);
            if (sel && s == cursor) {
                tft.DrawRect(x, y, kCellW, kCellH, COLOR_WHITE);
                tft.DrawRect(x - 1, y - 1, kCellW + 2, kCellH + 2, COLOR_WHITE);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Graph of the SOUND page: waveform or envelopes
// ---------------------------------------------------------------------------
static void time_text(char* out, size_t n, float s)
{
    const int ms = (int)(s * 1000.f + 0.5f);
    if (ms < 1000) snprintf(out, n, "%d ms", ms);
    else snprintf(out, n, "%d.%02d s", ms / 1000, ms % 1000 / 10);
}

void SoundGraph(int slot, int x, int y, int w, int h)
{
    tft.DrawRect(x, y, w, h, kGrayFrame);
    const bool  sample = SlotVal(slot, SP_MODEL) == SND_SAMPLE;
    const float attack = dada::AttackTime(SlotVal(slot, SP_ATTACK) * 0.01f), hold = dada::HoldTime(SlotVal(slot, SP_HOLD) * 0.01f);
    const float decay  = dada::DecayTime(cv::LiveValue(SlotId(slot, SP_DECAY)) * 0.01f);

    if (sample) {
        const float length = sd::Seconds(slot);
        if (length <= 0.f) {
            const char* hint = sd::Loading(slot) ? "loading ..." : "Push TOP2 again to select a sample";
            tft.WriteStringAligned(hint, Font_7x10, Rectangle(x, y, w, h), Alignment::centered, kGrayText);
            return;
        }
        // whole file, the part from START to START + LENGTH is yellow
        const uint8_t* ov    = sd::Overview(slot);
        const float    start = cv::LiveValue(SlotId(slot, SP_P1)) * 0.0099f, len = cv::LiveValue(SlotId(slot, SP_P2)) * 0.01f;
        const float    end   = start + (1.f - start) * len * len;
        const int      mid   = y + h / 2 + 4, amp = h / 2 - 9;
        for (int i = 0; i < w - 3; i++) {
            const float at = (float)i / (float)(w - 3);
            const int   a  = std::max(1, ov[std::min(sd::kOverview - 1, (int)(at * sd::kOverview))] * amp / 127);
            tft.FillRect(Rectangle(x + 2 + i, mid - a, 1, 2 * a), at >= start && at <= end ? COLOR_YELLOW : kGrayFill);
        }
        const float pos = SamplePosition(slot);
        if (pos >= 0.f) tft.FillRect(Rectangle(x + 2 + (int)(pos * (float)(w - 4)), y + 12, 1, h - 13), COLOR_WHITE);
        char total[16], part[16];
        time_text(total, sizeof(total), length);
        time_text(part, sizeof(part), length * (end - start));
        snprintf(txt, sizeof(txt), "%s of %s", part, total);
        tft.WriteString(txt, x + 4, y + 3, Font_6x8, COLOR_YELLOW);
    }

    // --- envelopes over the same time ---
    const float pdecay = 0.005f * std::exp(SlotVal(slot, SP_PDEC) * 0.01f * 5.545f);
    const float semis  = dada::PitchEnvSemitones(SlotVal(slot, SP_PENV) * 0.01f);
    if (!sample) {
        const float total = std::max(0.05f, attack + hold + decay * 0.8f);
        const int   base = y + h - 3, top = y + 14, mid = (base + top) / 2;
        int         last = base, last_p = mid;
        for (int i = 0; i < w - 5; i++) {
            const float t = total * (float)i / (float)(w - 5);
            const float e = t < attack ? t / attack : t < attack + hold ? 1.f : std::exp(-6.9078f * (t - attack - hold) / decay);
            const int   v = base - (int)(e * (float)(base - top) + 0.5f);
            if (i == 0) last = v;
            tft.FillRect(Rectangle(x + 3 + i, std::min(v, last), 1, std::abs(v - last) + 2), COLOR_YELLOW);
            last = v;
            if (semis != 0.f) {
                const int p = mid - (int)(std::exp(-3.f * t / pdecay) * std::clamp(semis / 24.f, -1.f, 1.f) * (float)(base - top) * 0.5f);
                if (i == 0) last_p = p;
                tft.FillRect(Rectangle(x + 3 + i, std::min(p, last_p), 1, std::abs(p - last_p) + 1), COLOR_CYAN);
                last_p = p;
            }
        }
        char a[16];
        time_text(a, sizeof(a), attack + hold + decay);
        snprintf(txt, sizeof(txt), "VCA %s", a);
        tft.WriteString(txt, x + 4, y + 3, Font_6x8, COLOR_YELLOW);
    }
    if (semis != 0.f) {
        const int t = (int)std::lround(semis * 10.f);
        snprintf(txt, sizeof(txt), "PITCH %c%d.%d st", t < 0 ? '-' : '+', std::abs(t) / 10, std::abs(t) % 10);
        tft.WriteStringAligned(txt, Font_6x8, Rectangle(x + 100, y + 3, w - 104, 8), Alignment::centeredRight, COLOR_CYAN);
    }
}

void Dice(int x, int y, int size, int eyes, TFT_COLOR color)
{
    tft.DrawRect(x, y, size, size, color);
    static const uint16_t pos[7] = { 0, 0b000010000, 0b100000001, 0b100010001, 0b101000101, 0b101010101, 0b101101101 }; // 3 x 3
    const uint16_t p = pos[std::clamp(eyes, 0, 6)];
    for (int i = 0; i < 9; i++)
        if (p >> i & 1) tft.FillRect(Rectangle(x + size * (1 + i % 3) / 4 - 1, y + size * (1 + i / 3) / 4 - 1, 3, 3), color);
}

} // namespace ui
} // namespace app
