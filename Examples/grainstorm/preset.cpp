// WYATT grainstorm - presets in QSPI flash
#include "preset.h"
#include "app.h"
#include "midi_map.h"
#include "sample_io.h"
#include "util/PersistentStorage.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

using namespace daisy;

namespace app {
namespace preset {

static constexpr uint32_t    kMagic       = 0x47535450; // "GSTP"
static constexpr uint32_t    kFlashOffset = 4096 * 4;   // 16 KB (calibration: from 64 KB)
static constexpr uint32_t    kFlashSize   = 4096 * 4;
static constexpr int         kMaxParams   = 64;         // reserve: only append new parameters at the end
static constexpr const char* kPresetDir   = "/presets";
static_assert(P_COUNT <= kMaxParams, "increase kMaxParams (changes the flash format)");

struct Slot {
    char      name[kNameLen + 1];
    uint8_t   used;
    uint8_t   param_count;
    uint8_t   has_pots;            // 0 = the pots keep their real position
    int16_t   params[kMaxParams];
    float     pots[POT_COUNT];
    char      path[sd::kPathLen]; // sample, "" = none
    midi::Map midi;
};

struct Bank {
    uint32_t magic;
    int32_t  last;                 // last loaded / saved slot, -1 = none
    Slot     slot[kSlots];

    bool operator==(const Bank& o) const { return std::memcmp(this, &o, sizeof(Bank)) == 0; }
    bool operator!=(const Bank& o) const { return !operator==(o); }
};
static_assert(sizeof(Bank) + 8 <= kFlashSize, "bank too large");

alignas(PersistentStorage<Bank>) static uint8_t storage_mem[sizeof(PersistentStorage<Bank>)];
static PersistentStorage<Bank>* storage = nullptr;
static Bank bank;

static State state_   = State::Idle;
static int   slot_    = -1;
static int   current_ = -1;
static bool  started_ = false; // SD access of the current save / load has been started
static char  pending_name_[kNameLen + 1];
static char  msg_[48] = "";
static bool  msg_err_ = false;

static void set_msg(bool err, const char* m)
{
    std::strncpy(msg_, m, sizeof(msg_) - 1);
    msg_[sizeof(msg_) - 1] = 0;
    msg_err_ = err;
}

// ---------------------------------------------------------------------------
// Settings of version 0.21 and older (one set, 0 KB), only read
// ---------------------------------------------------------------------------
struct OldSettings {
    int32_t state; // PersistentStorage: 1 = factory, 2 = saved by the user
    int32_t count, splay, jitter, reverb, rnd_pan, rnd_oct, in_lvl, out_lvl;
    int32_t rv_time, rv_damp, rv_hpf;
    int32_t lfo[2][3]; // wave, speed, range
    int32_t window, wav, scan;
    int32_t target[5]; // CV1, CV2, CV3, LFO1, LFO2
    int32_t att[5];
};
static_assert(sizeof(OldSettings) == 31 * 4, "layout of version 0.21");

static bool import_old(Slot& s)
{
    OldSettings o;
    std::memcpy(&o, hw.seed.qspi.GetData(0), sizeof(o));
    if (o.state != 2) return false;

    // another firmware may have used this place: accept plausible values only
    auto in_range = [](int32_t v, int32_t max) { return v >= 0 && v <= max; };
    bool ok = true;
    for (int32_t v : { o.count, o.splay, o.jitter, o.reverb, o.rnd_pan, o.rnd_oct, o.in_lvl, o.out_lvl, o.rv_time,
                       o.rv_damp, o.rv_hpf, o.window, o.scan })
        ok = ok && in_range(v, 100);
    for (auto& l : o.lfo) ok = ok && in_range(l[0], 9) && in_range(l[1], 100) && in_range(l[2], 2);
    for (int i = 0; i < 5; i++) ok = ok && in_range(o.target[i], 17) && in_range(o.att[i], 100);
    if (!ok) return false;

    std::memset(&s, 0, sizeof(s));
    std::strcpy(s.name, "FROM 0.21");
    s.used        = 1;
    s.param_count = P_COUNT;
    for (int i = 0; i < P_COUNT; i++) s.params[i] = kParams[i].def;
    s.params[P_COUNT_PTS] = (int16_t)o.count;
    s.params[P_SPLAY]     = (int16_t)o.splay;
    s.params[P_JITTER]    = (int16_t)o.jitter;
    s.params[P_SCAN]      = (int16_t)o.scan;
    s.params[P_RND_PAN]   = (int16_t)o.rnd_pan;
    s.params[P_RND_OCT]   = (int16_t)o.rnd_oct;
    s.params[P_WINDOW]    = (int16_t)o.window;
    s.params[P_REVERB]    = (int16_t)o.reverb;
    s.params[P_RV_TIME]   = (int16_t)o.rv_time;
    s.params[P_RV_DAMP]   = (int16_t)o.rv_damp;
    s.params[P_RV_HPF]    = (int16_t)o.rv_hpf;
    s.params[P_IN_LVL]    = (int16_t)o.in_lvl;
    s.params[P_OUT_LVL]   = (int16_t)o.out_lvl;
    s.params[P_GATE]      = GATE_REC; // the only function in 0.21

    // Targets by what they did: from "Reverb" on the labels of 0.21 were shifted by one
    // ("RvTime" changed the reverb amount, "LfoWave" the HPF; "Reverb", "LfoSpeed", "LfoRange" did nothing)
    static const uint8_t kTarget[18] = { MT_NONE, MT_PITCH, MT_LENGTH, MT_POSITION, MT_DENSITY, MT_COUNT_PTS, MT_SPLAY,
                                         MT_JITTER, MT_SCAN, MT_RND_PAN, MT_RND_OCT, MT_NONE, MT_REVERB, MT_RV_TIME,
                                         MT_RV_DAMP, MT_RV_HPF, MT_NONE, MT_NONE };
    for (int i = 0; i < 5; i++) {
        s.params[P_CV1_TGT + 2 * i] = kTarget[o.target[i]];
        s.params[P_CV1_ATT + 2 * i] = (int16_t)o.att[i];
    }

    // LFOs: same speed in the new ranges (slow, med and fast: 0.02 .. 8.3 Hz)
    static const uint8_t kWave[10] = { 0, 1, 2, 3, 4, 6, 5, 1, 2, 4 }; // SMOO, RND, PTRI, PSAW, PSQR at the end
    for (int l = 0; l < 2; l++) {
        const int    wave = o.lfo[l][0];
        const float  x    = o.lfo[l][1] * 0.01f;
        const float  raw  = o.lfo[l][2] == 0 ? 1.f + 99.f * x : o.lfo[l][2] == 1 ? 100.f + 100.f * x : 200.f + 200.f * x;
        float        hz   = raw / 48.f;                        // was computed once per block of 48 samples
        if (wave == 5 || wave == 6) hz *= 4.f * 3.14159265f;   // the random waves ran faster
        const int    rng  = hz < 0.5f ? LFO_SLOW : hz < 5.f ? LFO_MED : LFO_FAST;
        const float  low  = rng == LFO_SLOW ? 0.01f : rng == LFO_MED ? 0.1f : 1.f;
        const float  spd  = std::log(hz / low) / std::log(50.f) * 100.f;
        s.params[P_LFO1_WAVE + 3 * l] = kWave[wave];
        s.params[P_LFO1_SPD + 3 * l]  = ClampParam(P_LFO1_SPD, (int)std::lround(spd));
        s.params[P_LFO1_RNG + 3 * l]  = (int16_t)rng;
        if (wave == 9) s.params[P_LFO1_ATT + 2 * l] = (int16_t)std::lround(o.att[3 + l] * 0.707f); // PSQR was quieter
    }
    return true;
}

// ---------------------------------------------------------------------------
// Flash
// ---------------------------------------------------------------------------
static void write_flash()
{
    storage->GetSettings() = bank;
    storage->Save();
}

void Init()
{
    static Bank initial;
    std::memset(&initial, 0, sizeof(initial));
    initial.magic = kMagic;
    initial.last  = -1;

    uint32_t magic; // behind the state of PersistentStorage
    std::memcpy(&magic, hw.seed.qspi.GetData(kFlashOffset + 4), sizeof(magic));
    if (magic != kMagic && import_old(initial.slot[0])) initial.last = 0; // first start

    storage = new (storage_mem) PersistentStorage<Bank>(hw.seed.qspi);
    storage->Init(initial, kFlashOffset);
    bank = storage->GetSettings();
    if (bank.magic != kMagic) {
        bank = initial;
        write_flash();
    }
    for (auto& s : bank.slot) {
        s.name[kNameLen]         = 0;
        s.path[sd::kPathLen - 1] = 0;
    }
}

bool        Used(int slot) { return slot >= 0 && slot < kSlots && bank.slot[slot].used; }
const char* Name(int slot) { return bank.slot[slot].name; }
State       state() { return state_; }
const char* message() { return msg_; }
bool        message_is_error() { return msg_err_; }
int         current() { return current_; }

const char* SampleFile(int slot)
{
    const char* p = bank.slot[slot].path;
    if (!p[0]) return "-";
    const char* n = std::strrchr(p, '/');
    return n ? n + 1 : p;
}

static void set_last(int slot)
{
    current_ = slot;
    if (bank.last == slot) return;
    bank.last = slot;
    write_flash();
}

// ---------------------------------------------------------------------------
// Save
// ---------------------------------------------------------------------------
bool StartSave(int slot, const char* name)
{
    if (state_ != State::Idle || slot < 0 || slot >= kSlots || sd::Busy()) return false;
    std::strncpy(pending_name_, name, kNameLen);
    pending_name_[kNameLen] = 0;
    slot_    = slot;
    started_ = false;
    state_   = State::Saving;
    set_msg(false, "Saving preset ...");
    return true;
}

static void process_save()
{
    if (sd::Busy()) return;
    // new recording: first write it as WAV to the SD card
    if (!started_ && sd::HasAudio() && !sd::SourcePath()[0]) {
        started_ = true;
        if (sd::StartSaveUnique(kPresetDir, "PG")) return; // continue when done
    }
    Slot& s = bank.slot[slot_];
    std::memset(&s, 0, sizeof(s));
    std::memcpy(s.name, pending_name_, kNameLen + 1);
    s.used        = 1;
    s.param_count = P_COUNT;
    s.has_pots    = 1;
    for (int i = 0; i < P_COUNT; i++) s.params[i] = param[i];
    for (int p = 0; p < POT_COUNT; p++) s.pots[p] = PotValue(p);
    std::strncpy(s.path, sd::SourcePath(), sd::kPathLen - 1);
    s.midi    = midi::Current();
    bank.last = current_ = slot_;
    write_flash();
    state_ = State::Idle;
    if (sd::HasAudio() && !s.path[0]) set_msg(true, "Saved, recording missing (SD?)");
    else set_msg(false, "Preset saved");
}

// ---------------------------------------------------------------------------
// Load
// ---------------------------------------------------------------------------
bool StartLoad(int slot)
{
    if (state_ != State::Idle || !Used(slot) || sd::Busy()) return false;
    if (engine.Recording()) {
        set_msg(true, "Stop the recording first");
        return false;
    }
    const Slot& s = bank.slot[slot];
    const int   n = std::min<int>(s.param_count, P_COUNT);
    for (int i = 0; i < P_COUNT; i++) param[i] = i < n ? ClampParam(i, s.params[i]) : kParams[i].def;
    midi::Apply(s.midi); // only if the preset contains a map
    if (s.has_pots)
        for (int p = 0; p < POT_COUNT; p++) SetPotOverride(p, s.pots[p]);
    slot_    = slot;
    started_ = false;
    state_   = State::Loading;
    set_msg(false, "Loading preset ...");
    set_last(slot);
    return true;
}

bool LoadLast() { return StartLoad(bank.last); }

static void process_load()
{
    if (sd::Busy()) return;
    const char* path = bank.slot[slot_].path;
    // a preset without sample keeps the current content of the buffer
    if (!started_ && path[0] && std::strcmp(sd::SourcePath(), path) != 0) {
        started_ = true;
        if (sd::StartLoadPath(path)) return; // continue when done
    }
    state_ = State::Idle;
    if (path[0] && std::strcmp(sd::SourcePath(), path) != 0) set_msg(true, "Loaded, sample missing");
    else set_msg(false, "Preset loaded");
}

void Process()
{
    switch (state_) {
        case State::Saving: process_save(); break;
        case State::Loading: process_load(); break;
        default: break;
    }
}

void Delete(int slot)
{
    if (state_ != State::Idle || !Used(slot)) return;
    std::memset(&bank.slot[slot], 0, sizeof(Slot));
    if (bank.last == slot) bank.last = -1;
    if (current_ == slot) current_ = -1;
    write_flash();
    set_msg(false, "Preset deleted");
}

} // namespace preset
} // namespace app
