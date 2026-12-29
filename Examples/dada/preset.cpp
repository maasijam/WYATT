// WYATT dada - presets in QSPI flash
#include "preset.h"
#include "app.h"
#include "flash.h"
#include "midi_map.h"
#include "pattern.h"
#include "sample_io.h"
#include "sounds.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

using namespace daisy;

namespace app {
namespace preset {

static constexpr uint32_t kMagic      = 0x44414450; // "DADP"
static constexpr uint32_t kSlotSize   = 0x2000;
static constexpr int      kMaxGlobals = 80;         // reserve: only append new parameters at the end
static_assert(kGlobals <= kMaxGlobals, "increase kMaxGlobals (changes the flash format)");
static constexpr int kVoices = app::kSlots;
static constexpr uint8_t kVersion = 1; // 1: GATE IN has the additional first value OFF

struct Slot {
    uint32_t  magic;
    uint32_t  checksum; // of everything below
    char      name[kNameLen + 1];
    uint8_t   version;  // see kVersion. 0.1 to 0.3 always wrote 0 here
    uint8_t   reserved[2];
    uint16_t  globals, slot_params; // number of parameters stored
    int16_t   slot_param[kVoices][SP_STRIDE];
    int16_t   global[kMaxGlobals];
    Pattern   pat[kPatterns];
    char      path[kVoices][sd::kPathLen];
    midi::Map midi;
};
static_assert(sizeof(Slot) <= flash::kSector, "one sector per preset: a power failure can only damage this one");

struct Index {
    uint32_t magic;
    int32_t  last;
};

static Slot buf; // for writing, not on the stack
static bool used_[kSlots];
static int  current_ = -1;
static char msg_[48] = "";
static bool msg_err_ = false;

static void set_msg(bool err, const char* m)
{
    snprintf(msg_, sizeof(msg_), "%s", m);
    msg_err_ = err;
}

static const Slot& stored(int slot) { return *static_cast<const Slot*>(flash::Data(flash::kPresets + slot * kSlotSize)); }

static uint32_t checksum(const Slot& s)
{
    const uint8_t* p = reinterpret_cast<const uint8_t*>(s.name);
    const uint8_t* e = reinterpret_cast<const uint8_t*>(&s) + sizeof(Slot);
    uint32_t       h = 2166136261u;
    while (p < e) h = (h ^ *p++) * 16777619u;
    return h;
}

static void set_last(int slot)
{
    static Index    ix;
    const Index&    old = *static_cast<const Index*>(flash::Data(flash::kIndex));
    if (old.magic == kMagic && old.last == slot) return;
    ix = { kMagic, slot };
    flash::Write(flash::kIndex, &ix, sizeof(ix));
}

static void check(int slot)
{
    const Slot& s = stored(slot);
    used_[slot]   = s.magic == kMagic && s.checksum == checksum(s) && s.name[kNameLen] == 0;
}

void Init()
{
    for (int i = 0; i < kSlots; i++) check(i);
}

bool        Used(int slot) { return slot >= 0 && slot < kSlots && used_[slot]; }
const char* Name(int slot) { return stored(slot).name; }
int         Bpm(int slot) { return ClampParam(P_BPM, stored(slot).global[P_BPM - P_GLOBAL]); }
int         Samples(int slot)
{
    int n = 0;
    for (auto& v : stored(slot).slot_param) n += v[SP_MODEL] == SND_SAMPLE;
    return n;
}
const char* message() { return msg_; }
bool        message_is_error() { return msg_err_; }
int         current() { return current_; }

bool Save(int slot, const char* name)
{
    if (slot < 0 || slot >= kSlots) return false;
    std::memset(&buf, 0, sizeof(buf));
    buf.magic = kMagic;
    snprintf(buf.name, kNameLen + 1, "%s", name);
    buf.version     = kVersion;
    buf.globals     = kGlobals;
    buf.slot_params = SP_COUNT;
    for (int v = 0; v < kVoices; v++) {
        for (int p = 0; p < SP_COUNT; p++) buf.slot_param[v][p] = SlotVal(v, p);
        snprintf(buf.path[v], sd::kPathLen, "%s", sd::Path(v));
    }
    for (int i = 0; i < kGlobals; i++) buf.global[i] = param[P_GLOBAL + i];
    std::memcpy(buf.pat, pattern, sizeof(buf.pat));
    buf.midi     = midi::Current();
    buf.checksum = checksum(buf);
    const bool ok = flash::Write(flash::kPresets + slot * kSlotSize, &buf, sizeof(buf));
    check(slot);
    if (ok) {
        current_ = slot;
        set_last(slot);
    }
    set_msg(!ok, ok ? "Preset saved" : "Error while saving");
    return ok;
}

bool Load(int slot)
{
    if (!Used(slot)) return false;
    std::memcpy(&buf, &stored(slot), sizeof(buf));
    if (buf.version < 1) buf.global[P_GATE - P_GLOBAL]++;
    for (int v = 0; v < kVoices; v++) {
        // the sound first, because it decides about the defaults
        SlotVal(v, SP_MODEL) = ClampParam(SlotId(v, SP_MODEL), buf.slot_param[v][SP_MODEL]);
        for (int p = 0; p < SP_COUNT; p++)
            SlotVal(v, p) = p < buf.slot_params ? ClampParam(SlotId(v, p), buf.slot_param[v][p]) : DefaultValue(SlotId(v, p));
        buf.path[v][sd::kPathLen - 1] = 0;
        if (!buf.path[v][0]) sd::Clear(v);
        else if (std::strcmp(buf.path[v], sd::Path(v)) != 0) sd::Load(v, buf.path[v]);
    }
    for (int i = 0; i < kGlobals; i++) param[P_GLOBAL + i] = i < buf.globals ? ClampParam(P_GLOBAL + i, buf.global[i]) : DefaultValue(P_GLOBAL + i);
    for (auto& p : buf.pat) SanitizePattern(p);
    std::memcpy(pattern, buf.pat, sizeof(buf.pat));
    midi::Apply(buf.midi);
    current_ = slot;
    set_last(slot);
    set_msg(false, "Preset loaded");
    return true;
}

bool LoadLast()
{
    const Index& ix = *static_cast<const Index*>(flash::Data(flash::kIndex));
    return ix.magic == kMagic && Load(ix.last);
}

void Delete(int slot)
{
    if (!Used(slot)) return;
    std::memset(&buf, 0xFF, sizeof(buf));
    flash::Write(flash::kPresets + slot * kSlotSize, &buf, sizeof(buf));
    check(slot);
    if (current_ == slot) current_ = -1;
    set_msg(false, "Preset deleted");
}

void StartKit()
{
    static const uint8_t hits[app::kSlots][kSteps] = {
        { 100, 0, 0, 0, 0, 0, 0, 65, 0, 0, 90, 0, 0, 0, 0, 0 },
        { 0, 0, 0, 0, 100, 0, 0, 0, 0, 0, 0, 0, 100, 0, 0, 0 },
        { 85, 0, 60, 0, 85, 0, 60, 45, 85, 0, 60, 0, 85, 0, 60, 45 },
        { 0, 0, 0, 80, 0, 0, 70, 0, 0, 75, 0, 0, 0, 0, 0, 0 },
    };
    Pattern& p = pattern[0];
    ClearPattern(p);
    for (int t = 0; t < app::kSlots; t++)
        for (int s = 0; s < kSteps; s++)
            if (hits[t][s]) {
                p.track[t].step[s].chance = 100;
                p.track[t].step[s].accent = hits[t][s];
            }
    p.track[1].step[7]  = { 40, 40, 1, C_ALWAYS, 0, 0 };
    p.track[2].step[14].roll = 2;
    p.track[2].step[14].cond = C_4_4;
    p.track[3].length   = 12;
}

} // namespace preset
} // namespace app
