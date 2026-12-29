// WYATT dada - pages, buttons/encoders and TFT output
//
// TOP1        BEAT / TRACKS      : steps; length, speed and rotation of the tracks, copy and paste
// TOP2        SOUND / SAMPLES    : parameters of a slot; files on the SD card
// TOP3        MIX / FX           : level, pan, sends; effects and compressor
// TOP4        RANDOM / PRESETS   : what the dice may change; 10 presets in QSPI flash
// SHIFT+TOP1  SETUP              : tempo, clock, chain, pots
// SHIFT+TOP2  MIDI               : mapping / MIDI learn
// SHIFT+TOP3  MOD / LFO          : targets of gate, CV, LFO and envelope followers
// SHIFT+TOP4  HELP
// Pushing the same TOP button again switches to the second page.
//
// Everywhere: column, encoder and pot 1 to 4 = slot 1 to 4. REC = play, FUNC = dice.
#include "ui.h"
#include "app.h"
#include "cv.h"
#include "dice.h"
#include "fx.h"
#include "midi_map.h"
#include "preset.h"
#include "sample_io.h"
#include "sounds.h"
#include "voice.h"
#include "widgets.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace daisy;
using wyatt::DaisyWyatt;

namespace app {
namespace ui {

static constexpr int16_t NO = -1;
enum Page { PG_BEAT, PG_TRACKS, PG_SOUND, PG_SAMPLES, PG_MIX, PG_FX, PG_RANDOM, PG_PRESETS, PG_SETUP, PG_MIDI, PG_MOD, PG_LFO, PG_HELP, kPages };
static constexpr int kRowsPerPage[kPages] = { 1, 4, 3, 1, 4, 4, 4, 1, 3, 1, 4, 4, 1 };

static int  page = PG_BEAT;
static int  rows[kPages] = {};
static int  slot   = 0; // selected slot, the same on all pages
static int  cursor = 0; // step on the BEAT page
static char txt[64];

static bool shift_held() { return hw.SwitchState(DaisyWyatt::S_SHIFT); }
// The pattern shown and edited: a selected one can be edited before it starts
static int      shown_pattern() { return seq.Queued() >= 0 ? seq.Queued() : seq.Current(); }
static Pattern& pat() { return pattern[shown_pattern()]; }

// Parameter below encoder i in a row. Pages with other contents return NO
static int16_t layout(int pg, int row, int i)
{
    static const int8_t sound[3][4] = { { SP_MODEL, SP_P1, SP_P2, SP_P3 }, { SP_TUNE, SP_PENV, SP_PDEC, SP_CHOKE },
                                        { SP_ATTACK, SP_HOLD, SP_DECAY, SP_COLOR } };
    static const int8_t mix[4] = { SP_LEVEL, SP_PAN, SP_FX1, SP_FX2 };
    static const int8_t rnd[3] = { SP_RND_PAT, SP_RND_SND, SP_RND_MIX };
    switch (pg) {
        case PG_SOUND: return SlotId(slot, sound[row][i]);
        case PG_MIX: return SlotId(i, mix[row]);
        case PG_RANDOM: return row < 3 ? SlotId(i, rnd[row]) : P_STYLE + i;
        case PG_FX: return row < 3 ? P_FX1_TYPE + row * 4 + i : i == 0 ? P_OUT_LVL : NO;
        case PG_SETUP: return row < 2 ? P_BPM + row * 4 + i : i < 2 ? P_POTS + i : NO;
        case PG_LFO: return i < 3 ? P_LFO1_WAVE + row * 3 + i : NO;
        case PG_MOD:
            if (row == 0) return i == 0 ? P_GATE : i < 3 ? P_CV1_TGT + i - 1 : NO;
            return P_CV2_TGT + (row - 1) * 4 + i;
        default: return NO;
    }
}

// While a parameter with a bar is turned, its value replaces the label
static constexpr uint32_t kValueTime  = 1000; // ms after the last step
static int                value_shown = -1;
static uint32_t           value_since = 0;
static void show_value(int id)
{
    value_shown = id;
    value_since = System::GetNow();
}

static void audition(int s) // sounds can be heard while the sequencer is stopped
{
    if (!seq.Running()) Trigger(s, 0.8f);
}

// ---------------------------------------------------------------------------
// Editing
// ---------------------------------------------------------------------------
static bool is_slot(int id, int sp) { return id >= 0 && id < P_GLOBAL && id % SP_STRIDE == sp; }
static bool is_switch(int id) { return is_slot(id, SP_P3) && SlotVal(id / SP_STRIDE, SP_MODEL) == SND_SAMPLE; } // REVERSE

// parameter A, B, C of an effect: number of its steps, 0 = continuous
static int fx_steps(int id)
{
    if (id < P_FX1_A || id > P_FX2_C || id == P_FX2_TYPE) return 0;
    const int base = id > P_FX2_TYPE ? P_FX2_TYPE : P_FX1_TYPE;
    return dada::FxSteps(param[base], id - base - 1);
}

static void change(int id, int inc, bool shift)
{
    const ParamDef& d = Def(id);
    if (is_slot(id, SP_MODEL)) {
        SetSound(id / SP_STRIDE, ClampParam(id, param[id] + inc));
        return;
    }
    if (is_switch(id)) {
        param[id] = inc > 0 ? 100 : 0;
        return;
    }
    if (id == P_FX1_TYPE || id == P_FX2_TYPE) {
        const int type = ClampParam(id, param[id] + inc);
        if (type == param[id]) return;
        param[id] = (int16_t)type;
        for (int i = 0; i < 3; i++) param[id + 1 + i] = dada::kFxDefaults[type][i];
        return;
    }
    if (const int steps = fx_steps(id)) {
        const int at = dada::FxIndex(steps, param[id]) + inc * (shift ? (steps > 20 ? 12 : 4) : 1);
        param[id]    = (int16_t)dada::FxValue(steps, std::clamp(at, 0, steps - 1));
        return;
    }
    if (d.type == T_TUNE) { // semitones, with SHIFT 10 cents
        int v = param[id];
        if (shift) v += inc * 10;
        else v = (int)std::lround(v / 100.f) * 100 + inc * 100;
        param[id] = ClampParam(id, v);
        return;
    }
    param[id] = ClampParam(id, param[id] + inc * (shift && d.type != T_ENUM ? 10 : 1));
}

static void reset(int id)
{
    if (is_slot(id, SP_MODEL)) SetSound(id / SP_STRIDE, param[id]); // all values of the sound
    else if (id > P_FX1_TYPE && id < P_COMP_THR && id != P_FX2_TYPE) {
        const int base = id > P_FX2_TYPE ? P_FX2_TYPE : P_FX1_TYPE;
        param[id]      = dada::kFxDefaults[param[base]][id - base - 1];
    }
    else param[id] = DefaultValue(id);
}

// ---------------------------------------------------------------------------
// Pots: one per slot, the function is set on the SETUP page. Pickup: a pot has no effect until it reaches the current value.
// It lets go when the value is changed by anything else (preset, dice, undo, encoder, MIDI)
// ---------------------------------------------------------------------------
static float pot_waiting[kSlots] = { -1.f, -1.f, -1.f, -1.f }; // position (0..1) of a pot without effect, -1 = in control

static int pot_mode(bool shift) { return param[shift ? P_POTS_SH : P_POTS]; }

static int pot_value(int id, float k)
{
    const auto& d = Def(id);
    if (d.min >= 0) return ClampParam(id, (int)std::lround(k * (float)d.max));
    // a flat zone in the center
    const float x = 2.f * k - 1.f, a = std::clamp((std::fabs(x) - 0.04f) / 0.96f, 0.f, 1.f);
    int         v = (int)std::lround((x < 0.f ? -a : a) * (float)d.max);
    if (d.type == T_TUNE) v = (int)std::lround(v / 100.f) * 100;
    return ClampParam(id, v);
}

static void process_pots(bool shift)
{
    static float ref[kSlots]    = {}; // position used last
    static bool  active[kSlots] = {};
    static int   value[kSlots]  = {}; // value of the pot at the last call
    static int   last_mode      = -1;
    const int    mode           = pot_mode(shift);
    const bool   changed        = mode != last_mode;
    last_mode                   = mode;
    for (int i = 0; i < kSlots; i++) {
        const int   id = SlotId(i, kPotParam[mode]);
        const auto& d  = Def(id);
        const float k  = KnobPosition(i);
        const int   v  = pot_value(id, k), now = param[id];
        if (changed || (active[i] && now != value[i])) {
            active[i] = false;
            value[i]  = v;
        }
        if (!active[i]) {
            // reached, or passed since the last call
            if (v == now || (value[i] < now) != (v < now)) {
                active[i] = true;
                ref[i]    = k;
                param[id] = (int16_t)v;
            }
            value[i] = v;
        }
        else if (std::fabs(k - ref[i]) >= 0.004f || (k != ref[i] && (k <= 0.f || k >= 1.f))) { // not only noise, but the ends exactly
            ref[i]    = k;
            param[id] = (int16_t)v;
            value[i]  = v;
        }
        pot_waiting[i] = active[i] ? -1.f : (float)(v - d.min) / (float)(d.max - d.min);
    }
}

// ---------------------------------------------------------------------------
// BEAT
// ---------------------------------------------------------------------------
static void process_beat(const int inc[4], const bool push[4], bool shift)
{
    Track& t = pat().track[slot];
    cursor   = std::clamp(cursor + inc[0] * (shift ? 4 : 1), 0, (int)t.length - 1);
    Step& s  = t.step[cursor];
    if (!shift) {
        if (push[0]) { // off -> on -> random -> off
            s.chance = s.chance == 0 ? 100 : s.chance == 100 ? 50 : 0;
            if (s.chance > 0) audition(slot);
        }
        if (inc[1]) s.chance = (uint8_t)std::clamp(s.chance + inc[1] * 5, 0, 100);
        if (inc[2]) s.accent = (uint8_t)std::clamp(s.accent + inc[2] * 5, 5, 100);
        if (inc[3]) s.roll = (uint8_t)std::clamp(s.roll + inc[3], 1, kMaxRoll);
        if (push[1]) s.chance = 100;
        if (push[2]) s.accent = DefaultStep().accent;
        if (push[3]) s.roll = 1;
        // a new value on an empty step switches it on
        if ((inc[2] || inc[3]) && s.chance == 0) s.chance = 100;
    }
    else {
        if (inc[1]) s.cond = (uint8_t)std::clamp(s.cond + inc[1], 0, C_COUNT - 1);
        if (inc[2]) s.nudge = (int8_t)std::clamp(s.nudge + inc[2] * 2, -kMaxNudge, kMaxNudge);
        if (inc[3]) s.tune = (int8_t)std::clamp(s.tune + inc[3], -kMaxStepTune, kMaxStepTune);
    }
}

// ---------------------------------------------------------------------------
// TRACKS
// ---------------------------------------------------------------------------
static Pattern clipboard;
static bool    clipboard_used = false;

static void process_tracks(int row, const int inc[4], const bool push[4], bool shift)
{
    if (row == 3) {
        if (inc[0]) SelectPattern(std::clamp(shown_pattern() + inc[0], 0, kPatterns - 1));
        if (push[1]) {
            clipboard      = pat();
            clipboard_used = true;
        }
        if (push[2] && clipboard_used) {
            dice::Mark(); // SHIFT + FUNC brings the old pattern back
            pat() = clipboard;
        }
        if (push[3]) {
            dice::Mark();
            ClearPattern(pat());
        }
        return;
    }
    for (int i = 0; i < kSlots; i++) {
        Track& t = pat().track[i];
        if (row == 0) {
            if (inc[i]) t.length = (uint8_t)std::clamp(t.length + inc[i] * (shift ? 4 : 1), 1, kSteps);
            if (push[i] && !shift) t.length = kSteps;
        }
        else if (row == 1) {
            if (inc[i]) t.speed = (uint8_t)std::clamp(t.speed + inc[i], 0, SPEED_COUNT - 1);
            if (push[i] && !shift) t.speed = SPEED_16;
        }
        else if (inc[i]) RotateTrack(t, inc[i]);
    }
}

// ---------------------------------------------------------------------------
// SAMPLES
// ---------------------------------------------------------------------------
static int  file_sel  = 0;
static bool auto_load = false; // load while browsing
static int  file_slot = -1;    // slot the selection belongs to

static void load_file()
{
    if (sd::Count() == 0) return;
    if (SlotVal(slot, SP_MODEL) != SND_SAMPLE) SetSound(slot, SND_SAMPLE);
    sd::Load(slot, sd::File(file_sel));
}

static void process_samples(const int inc[4], const bool push[4], bool shift)
{
    if (inc[3]) slot = std::clamp(slot + inc[3], 0, kSlots - 1);
    if (file_slot != slot) { // start at the file of the slot
        file_slot   = slot;
        const int i = sd::Find(sd::Path(slot));
        if (i >= 0) file_sel = i;
    }
    if (inc[0]) {
        const int prev = file_sel;
        if (shift) { // to the next folder
            const char* a   = sd::File(file_sel);
            const char* s   = std::strchr(a, '/');
            const int   len = s ? (int)(s - a) + 1 : 0;
            int         i   = file_sel;
            while (i + inc[0] >= 0 && i + inc[0] < sd::Count()) {
                i += inc[0] > 0 ? 1 : -1;
                const char* f = sd::File(i);
                if (len ? std::strncmp(a, f, len) != 0 : std::strchr(f, '/') != nullptr) break;
            }
            file_sel = i;
        }
        else file_sel += inc[0];
        file_sel = std::clamp(file_sel, 0, std::max(0, sd::Count() - 1));
        if (auto_load && file_sel != prev) load_file();
    }
    if (push[0]) load_file();
    if (push[1]) auto_load = !auto_load;
    if (push[2]) {
        sd::Rescan();
        file_sel  = std::clamp(file_sel, 0, std::max(0, sd::Count() - 1));
        file_slot = -1;
    }
    if (push[3]) Trigger(slot, 0.8f);
}

// a sample that has just been loaded can be heard
static void audition_loaded()
{
    static bool busy[kSlots] = {};
    for (int i = 0; i < kSlots; i++) {
        const bool now = sd::Loading(i);
        if (busy[i] && !now && page == PG_SAMPLES && i == slot) audition(i);
        busy[i] = now;
    }
}

// ---------------------------------------------------------------------------
// MIDI page
// ---------------------------------------------------------------------------
static int midi_sel   = 0;
static int cc_pending = -2; // CC selected with ENC3 but not yet activated: -1 = none (--), -2 = nothing pending

static void process_midi_page(const int inc[4], const bool push[4], bool shift)
{
    const int prev = midi_sel;
    midi_sel       = std::clamp(midi_sel + inc[0] * (shift ? 5 : 1), 0, midi::kCount - 1);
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
static int        preset_sel = 0;
static bool       name_edit  = false;
static int        name_cur   = 0;
static char       name_buf[preset::kNameLen + 1];
static const char kNameChars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.#+&";

static void start_name_edit()
{
    if (preset::Used(preset_sel)) snprintf(name_buf, sizeof(name_buf), "%s", preset::Name(preset_sel));
    else snprintf(name_buf, sizeof(name_buf), "BEAT %02u", (unsigned)(preset_sel + 1) % 100u);
    for (int i = (int)std::strlen(name_buf); i < preset::kNameLen; i++) name_buf[i] = ' ';
    name_buf[preset::kNameLen] = 0;
    name_cur  = 0;
    name_edit = true;
}

static void process_presets(const int inc[4], const bool push[4], bool shift)
{
    if (name_edit) {
        name_cur = std::clamp(name_cur + inc[0], 0, preset::kNameLen - 1);
        if (inc[1] != 0) {
            const int   n   = (int)sizeof(kNameChars) - 1;
            const char* p   = std::strchr(kNameChars, name_buf[name_cur]);
            const int   idx = p ? (int)(p - kNameChars) : 0;
            name_buf[name_cur] = kNameChars[((idx + inc[1]) % n + n) % n];
        }
        if (push[2]) {
            char trimmed[preset::kNameLen + 1];
            std::strcpy(trimmed, name_buf);
            for (int i = preset::kNameLen - 1; i >= 0 && trimmed[i] == ' '; i--) trimmed[i] = 0;
            preset::Save(preset_sel, trimmed);
            name_edit = false;
        }
        if (push[3]) name_edit = false;
        return;
    }
    preset_sel = std::clamp(preset_sel + inc[0], 0, preset::kSlots - 1);
    if (push[0]) preset::Load(preset_sel);
    if (push[1]) start_name_edit();
    if (push[3] && shift) preset::Delete(preset_sel);
}

// ---------------------------------------------------------------------------
// Calibration (MOD page)
// ---------------------------------------------------------------------------
enum CalStep : uint8_t { CAL_OFF, CAL_ZERO, CAL_1V, CAL_3V, CAL_DONE, CAL_FAIL };
static CalStep cal_step = CAL_OFF;
static float   cal_off[3];
static float   cal_1v;

static void process_calibration(const bool push[4], bool page_changed)
{
    if (page_changed || push[3]) { // ENC4 = cancel / done
        cal_step = CAL_OFF;
        return;
    }
    switch (cal_step) {
        case CAL_ZERO:
            if (push[0]) {
                for (int i = 0; i < 3; i++) cal_off[i] = cv::Measure(i);
                cal_step = CAL_1V;
            }
            break;
        case CAL_1V:
            if (push[0]) {
                cal_1v   = cv::Measure(0);
                cal_step = CAL_3V;
            }
            else if (push[1]) { // zero points only
                cv::SaveOffsets(cal_off);
                cal_step = CAL_DONE;
            }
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
// Help (SHIFT+TOP4): font 9x14 (ASCII only)
// ---------------------------------------------------------------------------
struct HelpLine { const char* key; const char* text; };
// key == nullptr: heading (text in cyan)
static const HelpLine kHelp[] = {
    { nullptr, "EVERYWHERE" },
    { "REC", "play / stop" },
    { "SH+REC", "hold: FILL" },
    { "FUNC", "roll the dice" },
    { "SH+FUNC", "undo / redo" },
    { "SH+ENC1-4", "push: mute slot" },
    { "SH+UP/DOWN", "select slot" },
    { "UP / DOWN", "select row" },
    { "TOP again", "second page" },
    { "POT 1-4", "slot 1-4: DENSITY," },
    { "", "with SHIFT: LEVEL" },
    { "", "red line = pot: turn" },
    { "", "to value to pick up" },
    { nullptr, "ENCODERS" },
    { "turn", "change value" },
    { "SH+turn", "steps of 10, TUNE:" },
    { "", "10 cents" },
    { "push", "default value" },
    { nullptr, "BEAT (TOP1)" },
    { "UP / DOWN", "track" },
    { "SH+UP/DOWN", "pattern 1-8, starts" },
    { "", "with the next bar" },
    { "ENC1", "step, push: on /" },
    { "", "random / off" },
    { "ENC2", "chance" },
    { "ENC3", "accent" },
    { "ENC4", "roll, 1-4 hits" },
    { "SH+ENC2", "condition" },
    { "SH+ENC3", "earlier / later" },
    { "SH+ENC4", "pitch of the step" },
    { "yellow", "on, height = accent" },
    { "cyan", "random, height =" },
    { "", "chance" },
    { "white dot", "has a condition" },
    { "orange", "added by DENSITY" },
    { "gray", "removed by DENSITY" },
    { nullptr, "CONDITIONS" },
    { "FILL", "only during a fill" },
    { "PRE", "if the last random" },
    { "", "step has played" },
    { "1ST", "only the first time" },
    { "2:4", "second of four times" },
    { "!", "the opposite" },
    { nullptr, "TRACKS (TOP1)" },
    { "LENGTH", "steps per track" },
    { "SPEED", "length of one step" },
    { "row 4", "select, copy, paste," },
    { "", "clear pattern" },
    { nullptr, "SOUND (TOP2)" },
    { "SOUND", "push: defaults" },
    { "PITCH ENV", "pitch at the start" },
    { "CHOKE", "slots of one group" },
    { "", "stop each other" },
    { "COLOR", "low-pass gate: left" },
    { "", "dark, right = VCA" },
    { nullptr, "SAMPLES (TOP2)" },
    { "folder", "/percsamples and" },
    { "", "its subfolders" },
    { "ENC1", "select, push: load" },
    { "SH+ENC1", "next folder" },
    { "ENC2 push", "load while browsing" },
    { "ENC3 push", "read the card again" },
    { "ENC4", "slot, push: play" },
    { nullptr, "RANDOM (TOP4)" },
    { "PATTERN", "share of new steps," },
    { "", "0 = track protected" },
    { "SOUND", "TWEAK = same sound," },
    { "", "slightly changed" },
    { "PAN+FX", "pan and sends" },
    { "EXTRAS", "rolls, chances," },
    { "", "conditions, timing" },
    { "LENGTH", "also track lengths" },
    { "FX", "also the effects" },
    { nullptr, "SETUP" },
    { "CLOCK IN", "one pulse = ..." },
    { "CHAIN", "plays 2, 4 or 8" },
    { "", "patterns in a row" },
    { "RESYNC", "all tracks start" },
    { "", "again after n bars" },
    { "AUTO RND", "dice after n bars" },
    { "SENDS", "PRE: independent of" },
    { "", "LEVEL" },
    { nullptr, "MODULATION" },
    { "GATE IN", "OFF or a function." },
    { "", "It is the clock if" },
    { "", "CLOCK = GATE" },
    { "ENC2/4", "attenuverter" },
    { "row 1", "push ENC4: calibrate" },
    { nullptr, "MIDI" },
    { "ENC1", "select entry" },
    { "ENC2 push", "MIDI learn" },
    { "ENC3", "CC by hand: turn =" },
    { "", "select, push = set" },
    { "ENC4", "MIDI channel" },
    { "ENC4 push", "default" },
    { "SH+ENC4", "push: all default" },
};
static constexpr int kHelpLines   = (int)(sizeof(kHelp) / sizeof(kHelp[0]));
static constexpr int kHelpVisible = 12;
static int           help_top     = 0;

static void help_scroll(int inc) { help_top = std::clamp(help_top + inc, 0, std::max(0, kHelpLines - kHelpVisible)); }

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
static void select_page()
{
    static constexpr int kTop[4]   = { DaisyWyatt::S_TOP1, DaisyWyatt::S_TOP2, DaisyWyatt::S_TOP3, DaisyWyatt::S_TOP4 };
    static constexpr int kShift[4] = { PG_SETUP, PG_MIDI, PG_MOD, PG_HELP };
    for (int i = 0; i < 4; i++) {
        if (!hw.SwitchRisingEdge(kTop[i])) continue;
        if (shift_held()) page = i == 2 && page == PG_MOD ? PG_LFO : kShift[i];
        else page = page == i * 2 ? i * 2 + 1 : i * 2;
    }
}

// SHIFT + encoder push mutes on the pages whose encoders belong to the slots
static bool mute_page(int pg, int row)
{
    return pg == PG_BEAT || (pg == PG_TRACKS && row < 3) || pg == PG_SOUND || pg == PG_MIX || pg == PG_RANDOM;
}

static uint32_t dice_time = 0;
static bool     dice_seen = false;

void ProcessInput()
{
    hw.ProcessDigitalControls();
    const bool shift = shift_held();
    const uint32_t now = System::GetNow();

    const int prev_page = page;
    select_page();
    const bool changed = page != prev_page;
    if (page != PG_PRESETS) name_edit = false;
    if (changed && prev_page == PG_MIDI) {
        cc_pending = -2;
        midi::StopLearn();
        midi::SaveIfChanged();
    }

    // --- transport and dice, on every page ---
    static bool fill = false;
    if (hw.SwitchRisingEdge(DaisyWyatt::S_REC)) {
        if (shift) fill = true;
        else TogglePlay();
    }
    if (!hw.SwitchState(DaisyWyatt::S_REC)) fill = false;
    SetFill(0, fill);
    if (hw.SwitchRisingEdge(DaisyWyatt::S_FUNC)) {
        if (shift) dice::Undo();
        else RequestDice();
    }
    if (TakeDiceRequest()) {
        dice::Roll();
        dice_time = now;
        dice_seen = true;
    }

    // --- rows, tracks, slots, patterns ---
    int&       row  = rows[page];
    const bool up   = hw.SwitchRisingEdge(DaisyWyatt::S_PAGE_UP);
    const bool down = hw.SwitchRisingEdge(DaisyWyatt::S_PAGE_DOWN);
    const int  move = (int)down - (int)up;
    if (move) {
        if (page == PG_HELP) help_scroll(move * kHelpVisible);
        else if (page == PG_BEAT && shift) SelectPattern(std::clamp(shown_pattern() + move, 0, kPatterns - 1));
        else if (page == PG_BEAT || shift) slot = (slot + move + kSlots) % kSlots;
        else row = (row + move + kRowsPerPage[page]) % kRowsPerPage[page];
    }

    int inc[4];
    for (int i = 0; i < 4; i++) inc[i] = hw.EncoderInc(i, false);
    bool push[4] = { hw.SwitchRisingEdge(DaisyWyatt::S_ENC1), hw.SwitchRisingEdge(DaisyWyatt::S_ENC2),
                     hw.SwitchRisingEdge(DaisyWyatt::S_ENC3), hw.SwitchRisingEdge(DaisyWyatt::S_ENC4) };
    if (shift && mute_page(page, row))
        for (int i = 0; i < kSlots; i++)
            if (push[i]) {
                SlotVal(i, SP_MUTE) = !SlotVal(i, SP_MUTE);
                push[i]             = false;
            }

    process_pots(shift);
    audition_loaded();
    if (changed || now - value_since > kValueTime) value_shown = -1;

    if (cal_step != CAL_OFF) {
        process_calibration(push, changed);
        return;
    }
    switch (page) {
        case PG_BEAT: process_beat(inc, push, shift); return;
        case PG_TRACKS: process_tracks(row, inc, push, shift); return;
        case PG_SAMPLES: process_samples(inc, push, shift); return;
        case PG_PRESETS: process_presets(inc, push, shift); return;
        case PG_MIDI: process_midi_page(inc, push, shift); return;
        case PG_HELP: help_scroll(inc[0] + inc[1] + inc[2] + inc[3]); return;
        default: break;
    }

    for (int i = 0; i < 4; i++) {
        const int id = layout(page, row, i);
        if (id < 0 || (inc[i] == 0 && !push[i])) continue;
        if (push[i]) reset(id);
        else change(id, inc[i], shift);
        const auto& d = Def(id);
        if (d.type == T_BIPOLAR || d.type == T_PERCENT || d.type == T_TUNE) show_value(id);
        else if (page == PG_MOD && value_shown == id + 1) value_shown = -1; // turning the target shows its name again
        if (page == PG_SOUND && id < P_GLOBAL) audition(slot);
    }
    if (page == PG_MOD && row == 0 && push[3]) cal_step = CAL_ZERO;
}

void UpdateLeds()
{
    // red = fill or dice, green = beat. Only one color at a time
    const bool dice = dice_seen && System::GetNow() - dice_time < 150;
    if (FillActive() || dice) hw.SetLed(DaisyWyatt::LED_RED, true);
    else {
        const bool wait = seq.Waiting(); // for the external clock: fast blinking
        const bool on   = seq.Running() && (wait ? (System::GetNow() >> 7) & 1 : seq.Beat() < 0.25f);
        hw.SetLed(DaisyWyatt::LED_GREEN, on);
    }
    hw.UpdateLeds();
}

// ---------------------------------------------------------------------------
// Rendering: parameters
// ---------------------------------------------------------------------------
static void tab_bar()
{
    static constexpr int kX[4] = { 0, 82, 164, 245 };
    const bool shift = shift_held();
    for (int i = 0; i < 4; i++) {
        const bool setup = i == 2 ? page == PG_MOD || page == PG_LFO : page == (i == 0 ? PG_SETUP : i == 1 ? PG_MIDI : PG_HELP);
        if (setup || shift) { // SHIFT pages in orange. The third button has two of them
            if (i == 2) {
                for (int h = 0; h < 2; h++)
                    tft.FillRect(Rectangle(kX[i] + h * 39, 0, 36, 6), shift || page == PG_MOD + h ? COLOR_ORANGE : kGrayOff);
            }
            else tft.FillRect(Rectangle(kX[i], 0, 75, 6), COLOR_ORANGE);
            continue;
        }
        for (int h = 0; h < 2; h++) tft.FillRect(Rectangle(kX[i] + h * 39, 0, 36, 6), page == i * 2 + h ? COLOR_YELLOW : kGrayOff);
    }
}

static void tune_text(char* out, size_t n, int cents)
{
    snprintf(out, n, "%c%d.%02d st", cents < 0 ? '-' : '+', std::abs(cents) / 100, std::abs(cents) % 100);
}

static void seconds_text(char* out, size_t n, float s)
{
    const int ms = (int)(s * 1000.f + 0.5f);
    if (ms < 1000) snprintf(out, n, "%d ms", ms);
    else snprintf(out, n, "%d.%02d s", ms / 1000, ms % 1000 / 10);
}

// A value of the parameter in words
static void value_text(char* out, size_t n, int id, int v)
{
    const auto& d = Def(id);
    if (is_slot(id, SP_ATTACK)) seconds_text(out, n, dada::AttackTime(v * 0.01f));
    else if (is_slot(id, SP_HOLD)) seconds_text(out, n, dada::HoldTime(v * 0.01f));
    else if (is_slot(id, SP_DECAY)) seconds_text(out, n, dada::DecayTime(v * 0.01f));
    else if (is_slot(id, SP_PENV)) tune_text(out, n, (int)std::lround(dada::PitchEnvSemitones(v * 0.01f) * 100.f));
    else if (is_slot(id, SP_PAN)) snprintf(out, n, v == 0 ? "CENTER" : v < 0 ? "L %d" : "R %d", std::abs(v));
    else if (id >= P_FX1_A && id <= P_FX2_C && id != P_FX2_TYPE) {
        const int base = id > P_FX2_TYPE ? P_FX2_TYPE : P_FX1_TYPE;
        dada::FxText(out, n, param[base], id - base - 1, v);
    }
    else if (d.type == T_TUNE) tune_text(out, n, v);
    else if (d.type == T_BIPOLAR) snprintf(out, n, v ? "%+d %%" : "%d %%", v);
    else if (d.type == T_ENUM) snprintf(out, n, "%s", d.labels[v]);
    else if (id == P_COMP_THR) snprintf(out, n, "%d dB", v);
    else if (id == P_BPM) snprintf(out, n, "%d", v);
    else snprintf(out, n, "%d %%", v);
}

static const char* label_of(int id)
{
    static char buf[16];
    if (id < P_GLOBAL) {
        const int s = id / SP_STRIDE, sp = id % SP_STRIDE;
        if (sp >= SP_P1 && sp <= SP_P3) return SoundLabel(SlotVal(s, SP_MODEL), sp - SP_P1);
        return Def(id).label;
    }
    if (id >= P_FX1_A && id <= P_FX2_C && id != P_FX2_TYPE) {
        const int base = id > P_FX2_TYPE ? P_FX2_TYPE : P_FX1_TYPE;
        return dada::FxLabel(param[base], id - base - 1);
    }
    snprintf(buf, sizeof(buf), "%s", Def(id).label);
    return buf;
}

static void render_param(int x, int y, int id)
{
    if (id < 0) return;
    const auto& d = Def(id);
    // bars and values follow the modulation. While a parameter is turned, its text is the setting
    const int   live = cv::LiveValue(id);
    char        value[16];
    value_text(value, sizeof(value), id, value_shown == id ? param[id] : live);
    const char* label = label_of(id);
    const char* top   = value_shown == id ? value : label;
    if (is_switch(id)) ValueBox(x, y, label, param[id] >= 50 ? "ON" : "OFF");
    else if (id >= P_FX1_A && id <= P_FX2_C && id != P_FX2_TYPE && param[id > P_FX2_TYPE ? P_FX2_TYPE : P_FX1_TYPE] == FX_OFF) ValueBox(x, y, label, "", kGrayOff);
    else if (fx_steps(id)) ValueBox(x, y, label, value);
    else if ((id == P_LFO1_SPD && param[P_LFO1_RNG] == LFO_SYNC) || (id == P_LFO2_SPD && param[P_LFO2_RNG] == LFO_SYNC)) {
        static const char* const kSync[kLfoSyncSteps] = { "4 BAR", "2 BAR", "1 BAR", "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
        ValueBox(x, y, label, kSync[cv::LfoSyncIndex(param[id])]);
    }
    else if (d.type == T_PERCENT) Bar(x, y, top, live);
    else if (d.type == T_BIPOLAR) BipolarBar(x, y, top, live);
    else ValueBox(x, y, label, value);
}

// Pages with one column per slot: tabs at the top, rows below
static constexpr int kSlotRowY[4] = { 32, 76, 120, 164 };
static constexpr int kRowY[4]     = { 20, 65, 110, 155 };

static void render_rows(const int* y, int n)
{
    for (int r = 0; r < n; r++) {
        for (int i = 0; i < 4; i++) render_param(ColumnX(i), y[r], layout(page, r, i));
        RowMarker(y[r], rows[page] == r);
    }
}

// ---------------------------------------------------------------------------
// BEAT
// ---------------------------------------------------------------------------
static bool blink() { return (System::GetNow() / 250) & 1; }

static void render_header()
{
    const int  shown = shown_pattern();
    snprintf(txt, sizeof(txt), "PATTERN %d", shown + 1);
    tft.WriteString(txt, 8, 14, Font_9x14, COLOR_YELLOW);

    // eight patterns: the one that plays, the selected one blinks until it starts
    for (int i = 0; i < kPatterns; i++) {
        const int x = 108 + i * 10;
        bool      any = false;
        for (auto& t : pattern[i].track)
            for (auto& s : t.step) any |= s.chance > 0;
        if (i == seq.Current() || (i == shown && blink())) tft.FillRect(Rectangle(x, 17, 8, 9), i == seq.Current() ? COLOR_YELLOW : COLOR_WHITE);
        else if (any) tft.FillRect(Rectangle(x, 17, 8, 9), kGrayFill);
        else tft.DrawRect(x, 17, 7, 8, kGrayFill);
    }

    // dice: visible for a moment, then only its frame
    const bool rolled = dice_seen && System::GetNow() - dice_time < 700;
    if (rolled) Dice(197, 13, 16, 1 + (dice_time >> 3) % 6, COLOR_WHITE);
    else if (dice::Undone()) tft.WriteString("UNDO", 193, 18, Font_6x8, kGrayText);
    if (FillActive()) tft.WriteString("FILL", 193, rolled ? 5 : 18, Font_6x8, COLOR_RED);

    // tempo and transport
    const float bpm = seq.Bpm();
    if (param[P_CLOCK] == CLK_INT) snprintf(txt, sizeof(txt), "%d", param[P_BPM]);
    else if (bpm > 0.f) snprintf(txt, sizeof(txt), "%s %d", param[P_CLOCK] == CLK_GATE ? "GATE" : "MIDI", (int)(bpm + 0.5f));
    else snprintf(txt, sizeof(txt), "%s --", param[P_CLOCK] == CLK_GATE ? "GATE" : "MIDI");
    tft.WriteStringAligned(txt, Font_7x10, Rectangle(222, 16, 70, 10), Alignment::centeredRight, COLOR_WHITE);
    if (seq.Running() && (!seq.Waiting() || blink())) tft.FillTriangle(300, 14, 300, 26, 311, 20, seq.Beat() < 0.25f ? COLOR_GREEN : COLOR_WHITE);
    else tft.FillRect(Rectangle(300, 15, 11, 11), kGrayOff);
}

static void render_beat()
{
    render_header();
    cursor = std::min<int>(cursor, pat().track[slot].length - 1);
    StepGrid(slot, cursor);

    // the step below the cursor. SHIFT shows the second set of values
    const Step& s = pat().track[slot].step[cursor];
    const int   y = 153;
    char        v[16];
    snprintf(txt, sizeof(txt), "STEP %d", cursor + 1);
    ValueBox(ColumnX(0), y, txt, s.chance == 0 ? "OFF" : s.chance == 100 ? "ON" : "RANDOM",
             s.chance == 0 ? COLOR_WHITE : s.chance == 100 ? COLOR_YELLOW : COLOR_CYAN);
    if (!shift_held()) {
        snprintf(v, sizeof(v), "%d %%", s.chance);
        ValueBox(ColumnX(1), y, "CHANCE", v);
        snprintf(v, sizeof(v), "%d %%", s.accent);
        ValueBox(ColumnX(2), y, "ACCENT", v);
        snprintf(v, sizeof(v), "x%d", s.roll);
        ValueBox(ColumnX(3), y, "ROLL", v);
    }
    else {
        ValueBox(ColumnX(1), y, "COND", kConditionNames[s.cond]);
        snprintf(v, sizeof(v), s.nudge ? "%+d %%" : "%d %%", s.nudge);
        ValueBox(ColumnX(2), y, "NUDGE", v);
        snprintf(v, sizeof(v), s.tune ? "%+d st" : "%d st", s.tune);
        ValueBox(ColumnX(3), y, "TUNE", v);
    }

    // pots
    const int sp = kPotParam[pot_mode(shift_held())];
    for (int i = 0; i < kSlots; i++) {
        const int   id = SlotId(i, sp);
        const auto& d  = Def(id);
        const int   live = cv::LiveValue(id);
        auto        pos  = [&](int value) { return (float)(value - d.min) / (float)(d.max - d.min); };
        value_text(v, sizeof(v), id, live);
        Pot(i, pos(live), pos(param[id]), d.min < 0, label_of(id), v, pot_waiting[i]);
    }
}

// ---------------------------------------------------------------------------
// TRACKS
// ---------------------------------------------------------------------------
static void render_tracks()
{
    SlotStrip(slot);
    char v[16];
    for (int i = 0; i < kSlots; i++) {
        const Track& t = pat().track[i];
        const int    x = ColumnX(i);
        snprintf(v, sizeof(v), "%d", t.length);
        ValueBox(x, kSlotRowY[0], "LENGTH", v);
        ValueBox(x, kSlotRowY[1], "SPEED", kSpeedNames[t.speed]);
        // ROTATE shows the steps
        tft.DrawRect(x, kSlotRowY[2], kBoxW, kBoxH, COLOR_WHITE);
        tft.WriteStringAligned("ROTATE", Font_7x10, Rectangle(x, kSlotRowY[2] - 1, kBoxW, 26), Alignment::centered, COLOR_WHITE);
        const int play = shown_pattern() == seq.Current() && seq.Running() ? seq.StepOf(i) : -1;
        for (int s = 0; s < t.length; s++) {
            const int c = t.step[s].chance;
            tft.FillRect(Rectangle(x + 3 + s * 4, kSlotRowY[2] + (c ? 22 : 30), 3, c ? 11 : 3),
                         s == play ? COLOR_GREEN : c == 0 ? kGrayOff : c == 100 ? COLOR_YELLOW : COLOR_CYAN);
        }
    }
    const int y = kSlotRowY[3];
    snprintf(v, sizeof(v), "%d", shown_pattern() + 1);
    ValueBox(ColumnX(0), y, "PATTERN", v, seq.Queued() >= 0 && blink() ? kGrayFill : COLOR_YELLOW);
    ValueBox(ColumnX(1), y, "COPY", "PUSH");
    ValueBox(ColumnX(2), y, "PASTE", clipboard_used ? "PUSH" : "---", clipboard_used ? COLOR_WHITE : kGrayOff);
    ValueBox(ColumnX(3), y, "CLEAR", "PUSH");
    for (int r = 0; r < 4; r++) RowMarker(kSlotRowY[r], rows[page] == r);
    tft.WriteStringAligned("SHIFT+FUNC = undo paste, clear and dice", Font_7x10, Rectangle(0, 214, 320, 10), Alignment::centered, kGrayText);
}

// ---------------------------------------------------------------------------
// SOUND, SAMPLES
// ---------------------------------------------------------------------------
static void render_sound()
{
    SlotStrip(slot);
    render_rows(kSlotRowY, 3);
    SoundGraph(slot, 20, 165, 293, 72);
}

static void render_samples()
{
    SlotStrip(slot);
    const int x = 20, w = 293, lh = 18, lines = 8, y0 = 204 - (lines * lh + 2);
    tft.WriteString("/percsamples", x, y0 - 13, Font_7x10, kGrayText);
    tft.WriteStringAligned(sd::Busy() ? "loading ..." : sd::message(), Font_7x10, Rectangle(x + 90, y0 - 13, w - 90, 10),
                           Alignment::centeredRight, sd::message_is_error() && !sd::Busy() ? COLOR_RED : COLOR_WHITE);
    tft.DrawRect(x, y0, w, lines * lh + 2, kGrayFrame);
    const int n = sd::Count();
    if (n == 0) {
        tft.WriteStringAligned("WAV files in /percsamples on the SD card", Font_7x10, Rectangle(x, y0 + 40, w, 14), Alignment::centered, COLOR_WHITE);
        tft.WriteStringAligned("Folders like KICK, SNARE, HAT, PERC", Font_7x10, Rectangle(x, y0 + 64, w, 14), Alignment::centered, kGrayText);
        tft.WriteStringAligned("help the dice to find the right ones", Font_7x10, Rectangle(x, y0 + 80, w, 14), Alignment::centered, kGrayText);
    }
    const int first = std::clamp(file_sel - lines / 2, 0, std::max(0, n - lines));
    for (int l = 0; l < lines && first + l < n; l++) {
        const int       i   = first + l, y = y0 + 1 + l * lh;
        const bool      sel = i == file_sel;
        const char*     f   = sd::File(i);
        const TFT_COLOR c   = sel ? COLOR_BLACK : COLOR_WHITE;
        if (sel) tft.FillRect(Rectangle(x + 1, y, w - 2, lh), COLOR_YELLOW);
        // long names: the end is more interesting than the folder
        const int len = (int)std::strlen(f), max = 29;
        snprintf(txt, sizeof(txt), "%s%s", len > max ? ".." : "", len > max ? f + len - max + 2 : f);
        tft.WriteStringAligned(txt, Font_9x14, Rectangle(x + 5, y + 1, w - 10, lh), Alignment::centeredLeft, c);
        for (int s = 0, k = 0; s < kSlots; s++) { // slots that use this file
            if (std::strcmp(f, sd::Path(s)) != 0 || SlotVal(s, SP_MODEL) != SND_SAMPLE) continue;
            snprintf(txt, sizeof(txt), "%d", s + 1);
            tft.FillRect(Rectangle(x + w - 13 - k * 12, y + 3, 11, 12), COLOR_GREEN);
            tft.WriteString(txt, x + w - 11 - k * 12, y + 4, Font_7x10, COLOR_BLACK);
            k++;
        }
    }
    Button(0, "LOAD", n > 0);
    Button(1, auto_load ? "AUTO ON" : "AUTO OFF", true);
    Button(2, "RESCAN", true);
    snprintf(txt, sizeof(txt), "SLOT %d", slot + 1);
    Button(3, txt, true);
}

// ---------------------------------------------------------------------------
// MIX, FX
// ---------------------------------------------------------------------------
static void render_mix()
{
    SlotStrip(slot);
    render_rows(kSlotRowY, 4);
    for (int i = 0; i < kSlots; i++) Meter(ColumnX(i), 208, kBoxW, 9, SlotLevel(i), !SlotVal(i, SP_MUTE));
    const Levels l = GetLevels();
    tft.WriteString("OUT", 0, 224, Font_6x8, kGrayText);
    Meter(20, 222, 293, 5, l.l, true);
    Meter(20, 230, 293, 5, l.r, true);
}

static void render_fx()
{
    render_rows(kRowY, 3);
    const Levels l = GetLevels();
    tft_lib.RenderAudioMeter(0, 3, 0, param[P_OUT_LVL], l.l, l.r, "OUT LVL");
    RowMarker(kRowY[3], rows[page] == 3);

    // gain reduction, from the right
    const float red = Reduction();
    const int   len = (int)(std::clamp(red / 24.f, 0.f, 1.f) * 223.f);
    tft.WriteString("COMP", 20, 206, Font_7x10, kGrayText);
    tft.DrawRect(88, 205, 225, 11, kGrayFrame);
    if (len > 0) tft.FillRect(Rectangle(313 - len, 206, len, 10), COLOR_ORANGE);
    const int t = (int)(red * 10.f + 0.5f);
    snprintf(txt, sizeof(txt), "-%d.%d dB", t / 10, t % 10);
    tft.WriteStringAligned(txt, Font_7x10, Rectangle(20, 222, 293, 10), Alignment::centeredRight, kGrayText);
    tft.WriteString("FX1, FX2 = targets of the sends", 20, 222, Font_7x10, kGrayText);
}

// ---------------------------------------------------------------------------
// RANDOM
// ---------------------------------------------------------------------------
static void render_random()
{
    SlotStrip(-1);
    render_rows(kSlotRowY, 4);
    // protected parts are marked
    for (int i = 0; i < kSlots; i++)
        if (SlotVal(i, SP_RND_PAT) == 0 && value_shown != SlotId(i, SP_RND_PAT))
            ValueBox(ColumnX(i), kSlotRowY[0], "PATTERN", "KEEP", COLOR_GREEN);
    const bool rolled = dice_seen && System::GetNow() - dice_time < 400;
    Dice(22, 209, 22, dice_seen ? 1 + (dice_time >> 3) % 6 : 5, rolled ? COLOR_YELLOW : COLOR_WHITE);
    snprintf(txt, sizeof(txt), "FUNC = roll the dice (pattern %d)", shown_pattern() + 1);
    tft.WriteString(txt, 54, 209, Font_7x10, COLOR_WHITE);
    tft.WriteString(!dice::CanUndo() ? "Gate, CV or MIDI can roll, too" : dice::Undone() ? "SHIFT+FUNC = redo" : "SHIFT+FUNC = undo",
                    54, 223, Font_7x10, kGrayText);
}

// ---------------------------------------------------------------------------
// Presets
// ---------------------------------------------------------------------------
static void render_name_edit()
{
    snprintf(txt, sizeof(txt), "NAME PRESET %02d", preset_sel + 1);
    Title(txt);
    const int cw = 11, x0 = 160 - preset::kNameLen * cw / 2, y = 80;
    tft.DrawRect(x0 - 6, y - 8, preset::kNameLen * cw + 12, 34, kGrayFrame);
    for (int i = 0; i < preset::kNameLen; i++) {
        const char c[2] = { name_buf[i], 0 };
        const bool cur  = i == name_cur;
        if (cur) tft.FillRect(Rectangle(x0 + i * cw, y - 2, cw, 20), COLOR_YELLOW);
        tft.WriteString(c, x0 + i * cw, y, Font_11x18, cur ? COLOR_BLACK : COLOR_WHITE);
    }
    tft.WriteStringAligned("ENC1 = position, ENC2 = character", Font_7x10, Rectangle(0, 130, 320, 14), Alignment::centered, kGrayText);
    if (preset::Used(preset_sel))
        tft.WriteStringAligned("Slot is used and will be overwritten", Font_7x10, Rectangle(0, 150, 320, 14), Alignment::centered, COLOR_ORANGE);
    Button(0, "POSITION", false);
    Button(1, "CHAR", false);
    Button(2, "SAVE", true);
    Button(3, "CANCEL", true);
}

static void render_presets()
{
    if (name_edit) {
        render_name_edit();
        return;
    }
    const int x = 20, w = 292, lh = 17, lines = preset::kSlots, y0 = 208 - 4 - (lines * lh + 2);
    tft.WriteString("PRESETS", x, y0 - 12, Font_7x10, COLOR_WHITE);
    const bool missing = sd::message_is_error() && preset::current() >= 0 && !preset::message_is_error();
    tft.WriteStringAligned(missing ? sd::message() : preset::message(), Font_7x10, Rectangle(x + 70, y0 - 12, w - 70, 10),
                           Alignment::centeredRight, missing || preset::message_is_error() ? COLOR_RED : kGrayText);
    tft.DrawRect(x, y0, w, lines * lh + 2, kGrayFrame);
    for (int i = 0; i < lines; i++) {
        const int  y    = y0 + 1 + i * lh;
        const bool sel  = i == preset_sel;
        const bool used = preset::Used(i);
        if (sel) tft.FillRect(Rectangle(x + 1, y, w - 2, lh), COLOR_YELLOW);
        snprintf(txt, sizeof(txt), "%02d  %s", i + 1, used ? preset::Name(i) : "- empty -");
        const TFT_COLOR c = sel ? COLOR_BLACK : used ? COLOR_WHITE : kGrayOff;
        tft.WriteStringAligned(txt, Font_9x14, Rectangle(x + 6, y + 1, w - 12, lh), Alignment::centeredLeft, c);
        if (i == preset::current()) snprintf(txt, sizeof(txt), "loaded");
        else if (used) snprintf(txt, sizeof(txt), "%d BPM", preset::Bpm(i));
        else continue;
        tft.WriteStringAligned(txt, Font_7x10, Rectangle(x + 6, y, w - 12, lh), Alignment::centeredRight,
                               sel ? COLOR_BLACK : i == preset::current() ? COLOR_GREEN : kGrayText);
    }
    Button(0, "LOAD", preset::Used(preset_sel));
    Button(1, "SAVE", true);
    Button(3, shift_held() ? "DELETE" : "SH+DELETE", preset::Used(preset_sel));
}

// ---------------------------------------------------------------------------
// SETUP
// ---------------------------------------------------------------------------
static void render_setup()
{
    render_rows(kRowY, 3);
    const float bpm = seq.Bpm();
    static const char* const kSource[3] = { "Internal clock", "Clock at GATE IN", "MIDI clock, start and stop" };
    if (param[P_CLOCK] == CLK_INT || bpm <= 0.f) snprintf(txt, sizeof(txt), "%s%s", kSource[param[P_CLOCK]], param[P_CLOCK] == CLK_INT ? "" : ": waiting");
    else snprintf(txt, sizeof(txt), "%s: %d BPM", kSource[param[P_CLOCK]], (int)(bpm + 0.5f));
    tft.WriteString(txt, 20, 162, Font_7x10, COLOR_WHITE);
    static const struct { const char* key; const char* text; } info[] = {
        { "RESYNC", "all tracks start again after ..." },
        { "AUTO RND", "rolls the dice every ..." },
        { "POTS", "function, SH+POTS with SHIFT held" },
    };
    for (int i = 0; i < 3; i++) {
        tft.WriteString(info[i].key, 20, 179 + i * 14, Font_7x10, COLOR_WHITE);
        tft.WriteString(info[i].text, 84, 179 + i * 14, Font_7x10, kGrayText);
    }
    snprintf(txt, sizeof(txt), "CPU %d%%  MAX %d%%", (int)(cpu_meter.GetAvgCpuLoad() * 100.f), (int)(cpu_meter.GetMaxCpuLoad() * 100.f));
    tft.WriteString(txt, 20, 224, Font_7x10, kGrayText);
}

// ---------------------------------------------------------------------------
// LFO / envelope followers, MOD
// ---------------------------------------------------------------------------
static void source_meter(int row, int src, bool bipolar, const char* label)
{
    // "OFF" and a gray bar: no target or attenuverter 0 on the MOD page, i.e. nothing is modulated
    const bool      active = param[P_CV1_TGT + 2 * src] != MT_NONE && param[P_CV1_ATT + 2 * src] != 0;
    const TFT_COLOR bar    = active ? COLOR_ORANGE : kGrayOff;
    char            name[12];
    snprintf(name, sizeof(name), "%s%s", label, active ? "" : " OFF");
    const int x = ColumnX(3), y = kRowY[row], w = kBoxW;
    tft.DrawRect(x, y, w, kBoxH, kGrayFrame);
    tft.WriteStringAligned(name, Font_7x10, Rectangle(x, y - 1, w, 22), Alignment::centered, active ? COLOR_WHITE : kGrayOff);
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
    render_rows(kRowY, 4);
    source_meter(0, SRC_LFO1, true, "LFO1");
    source_meter(1, SRC_LFO2, true, "LFO2");
    source_meter(2, SRC_EF1, false, "EF1");
    source_meter(3, SRC_EF2, false, "EF2");
    tft.WriteString("Targets: SHIFT+TOP3 again", 20, 210, Font_7x10, kGrayText);
}

static void fmt_volts(char* out, size_t n, float v)
{
    const int t = (int)std::lround(v * 10.f);
    snprintf(out, n, "%c%d.%dV", t < 0 ? '-' : '+', std::abs(t) / 10, std::abs(t) % 10);
}

static void render_cv_monitor()
{
    const int y = 199;
    for (int i = 0; i < 3; i++) {
        const int   x = 20 + i * 100, w = 92;
        const float volts = std::clamp(cv::Volts(i), -5.f, 5.f);
        char        v[16];
        fmt_volts(v, sizeof(v), volts);
        snprintf(txt, sizeof(txt), "CV%d %s", i + 1, v);
        tft.WriteString(txt, x, y, Font_7x10, kGrayText);
        tft.DrawRect(x, y + 13, w, 9, kGrayFrame);
        const int mid = x + w / 2, len = (int)(volts / 5.f * (w / 2 - 1));
        if (len > 0) tft.FillRect(Rectangle(mid, y + 14, len, 7), COLOR_YELLOW);
        else if (len < 0) tft.FillRect(Rectangle(mid + len, y + 14, -len, 7), COLOR_YELLOW);
        tft.DrawLine(mid, y + 12, mid, y + 23, COLOR_WHITE);
    }
}

// Target above, attenuverter with a center line below
static void render_source(int pos, int row, int src, const char* name)
{
    const int x = ColumnX(pos), y = kRowY[row], w = 143, mid = x + w / 2;
    const int att = param[P_CV1_ATT + 2 * src];
    const int len = att == 0 ? 0 : std::max(1, (std::abs(att) * (w / 2 - 1) + 50) / 100); // every value except 0 is visible
    tft.DrawRect(x, y, w, 29, COLOR_WHITE);
    tft.FillRect(Rectangle(x + 1, y + 1, 50, 28), kGrayFill);
    tft.DrawLine(x + 50, y, x + 50, y + 29, COLOR_WHITE);
    tft.WriteStringAligned(name, Font_7x10, Rectangle(x + 10, y + 1, 30, 29), Alignment::centered, COLOR_WHITE);
    char value[12];
    snprintf(value, sizeof(value), "%+d %%", att);
    const char* text = value_shown == P_CV1_ATT + 2 * src ? value : Def(P_CV1_TGT).labels[param[P_CV1_TGT + 2 * src]];
    tft.WriteStringAligned(text, Font_7x10, Rectangle(x + 58, y + 1, 80, 29), Alignment::centered, COLOR_YELLOW);
    tft.DrawRect(x, y + 29, w, 7, COLOR_WHITE);
    if (att > 0) tft.FillRect(Rectangle(mid + 1, y + 30, len, 6), COLOR_WHITE);
    else if (att < 0) tft.FillRect(Rectangle(mid - len, y + 30, len, 6), COLOR_WHITE);
    tft.DrawLine(mid, y + 30, mid, y + 35, COLOR_WHITE);
}

static void render_mod()
{
    if (param[P_CLOCK] == CLK_GATE) ValueBox(ColumnX(0), kRowY[0], "GATE IN", "CLOCK", COLOR_GREEN); // see SETUP
    else render_param(ColumnX(0), kRowY[0], P_GATE);
    const bool ok = cv::Cal().voct_ok;
    render_source(1, 0, SRC_CV1, "CV1");
    InfoBox(ColumnX(3), kRowY[0], kBoxW, ok ? "CALIB." : "CALIB.?", "PUSH", ok ? COLOR_GREEN : COLOR_RED);
    render_source(0, 1, SRC_CV2, "CV2");
    render_source(2, 1, SRC_CV3, "CV3");
    render_source(0, 2, SRC_LFO1, "LFO1");
    render_source(2, 2, SRC_LFO2, "LFO2");
    render_source(0, 3, SRC_EF1, "EF1");
    render_source(2, 3, SRC_EF2, "EF2");
    for (int r = 0; r < 4; r++) RowMarker(kRowY[r], rows[page] == r);
    render_cv_monitor();
}

static void render_calibration()
{
    Title("CV CALIBRATION");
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
        case CAL_DONE: l1 = "Calibration saved."; c1 = COLOR_GREEN; b1 = "DONE"; b4 = "DONE"; break;
        case CAL_FAIL:
            l1 = "Implausible readings.";
            l2 = "Check voltages. ENC1 = retry from 1 V";
            c1 = COLOR_RED;
            b1 = "RETRY";
            break;
        default: break;
    }
    tft.WriteStringAligned(l1, Font_7x10, Rectangle(0, 50, 320, 14), Alignment::centered, c1);
    tft.WriteStringAligned(l2, Font_7x10, Rectangle(0, 70, 320, 14), Alignment::centered, kGrayText);
    char v[16];
    fmt_volts(v, sizeof(v), cv::Volts(0));
    snprintf(txt, sizeof(txt), "CV1 now: %s", v);
    tft.WriteStringAligned(txt, Font_7x10, Rectangle(0, 110, 320, 14), Alignment::centered, COLOR_YELLOW);
    Button(0, b1, true);
    if (b2) Button(1, b2, true);
    Button(3, b4, true);
}

// ---------------------------------------------------------------------------
// MIDI, help
// ---------------------------------------------------------------------------
static void midi_text(char* out, size_t n, int entry, uint8_t cc)
{
    const char* star = cc == midi::DefaultCc(entry) ? "" : "* ";
    if (cc == midi::kNone) snprintf(out, n, "%s--", star);
    else if (midi::IsNote(cc)) {
        char nn[8];
        midi::NoteName(cc & 0x7F, nn, sizeof(nn));
        snprintf(out, n, "%sNOTE %s", star, nn);
    }
    else snprintf(out, n, "%sCC %u", star, (unsigned)cc);
}

static void render_midi()
{
    const auto& m = midi::Current();
    if (m.channel == 0) snprintf(txt, sizeof(txt), "CHANNEL: OMNI");
    else snprintf(txt, sizeof(txt), "CHANNEL: %u", (unsigned)m.channel);
    const int lines = 8, lh = 19, x = 20, w = 292, y0 = 208 - 4 - (lines * lh + 2);
    tft.WriteString(txt, x, y0 - 13, Font_7x10, COLOR_WHITE);
    const bool recent = System::GetNow() - midi::LastMessageTime() < 1500 && midi::LastMessage()[0];
    tft.WriteStringAligned(midi::LastMessage(), Font_7x10, Rectangle(150, y0 - 13, 162, 10), Alignment::centeredRight, recent ? COLOR_CYAN : kGrayText);
    tft.DrawRect(x, y0, w, lines * lh + 2, kGrayFrame);
    const int first = std::clamp(midi_sel - lines / 2, 0, midi::kCount - lines);
    for (int l = 0; l < lines; l++) {
        const int  i   = first + l;
        const int  y   = y0 + 1 + l * lh;
        const bool sel = i == midi_sel;
        const bool lrn = midi::Learning() == i;
        if (sel) tft.FillRect(Rectangle(x + 1, y, w - 2, lh), lrn ? COLOR_CYAN : COLOR_YELLOW);
        const TFT_COLOR c = sel ? COLOR_BLACK : COLOR_WHITE;
        tft.WriteStringAligned(midi::Name(i), Font_9x14, Rectangle(x + 8, y + 1, 120, lh), Alignment::centeredLeft, c);
        midi_text(txt, sizeof(txt), i, m.cc[i]);
        if (lrn) snprintf(txt, sizeof(txt), "LEARNING ...");
        else if (sel && cc_pending >= -1) { // blinks until the ENC3 push activates it
            midi_text(txt, sizeof(txt), i, cc_pending < 0 ? midi::kNone : (uint8_t)cc_pending);
            if (!blink()) txt[0] = 0;
        }
        tft.WriteStringAligned(txt, Font_9x14, Rectangle(x + 130, y + 1, w - 138, lh), Alignment::centeredRight, c);
    }
    tft.WriteString("* = differs from default", x, y0 - 30, Font_7x10, kGrayText);
    Button(0, "SELECT", false);
    Button(1, midi::Learning() >= 0 ? "CANCEL" : "LEARN", true);
    Button(2, cc_pending >= -1 ? "SET CC" : "CC +/-", cc_pending >= -1);
    Button(3, shift_held() ? "ALL DEF" : "DEFAULT", true);
}

static void render_help()
{
    Title("HELP  (ENC / UP / DOWN = scroll)");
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
    const int bx = 314, bh = kHelpVisible * lh, th = std::max(8, bh * kHelpVisible / kHelpLines);
    tft.FillRect(Rectangle(bx, y0, 3, bh), kGrayFill);
    tft.FillRect(Rectangle(bx, y0 + (bh - th) * help_top / std::max(1, kHelpLines - kHelpVisible), 3, th), kGrayText);
}

void Render()
{
    tft.Fill(COLOR_BLACK);
    tab_bar();
    switch (page) {
        case PG_BEAT: render_beat(); break;
        case PG_TRACKS: render_tracks(); break;
        case PG_SOUND: render_sound(); break;
        case PG_SAMPLES: render_samples(); break;
        case PG_MIX: render_mix(); break;
        case PG_FX: render_fx(); break;
        case PG_RANDOM: render_random(); break;
        case PG_PRESETS: render_presets(); break;
        case PG_SETUP: render_setup(); break;
        case PG_MIDI: render_midi(); break;
        case PG_MOD:
            if (cal_step != CAL_OFF) render_calibration();
            else render_mod();
            break;
        case PG_LFO: render_lfo(); break;
        case PG_HELP: render_help(); break;
        default: break;
    }
}

} // namespace ui
} // namespace app
