// WYATT dada - the dice
#include "dice.h"
#include "app.h"
#include "fx.h"
#include "generator.h"
#include "sample_io.h"
#include "sounds.h"
#include <algorithm>
#include <cstring>
#include <utility>

namespace app {
namespace dice {

struct Snapshot {
    bool    valid;
    int     index;   // of the pattern
    Pattern pat;
    int16_t slot[kSlots][SP_COUNT];
    int16_t fx[P_COMP_THR - P_FX1_TYPE];
    char    path[kSlots][sd::kPathLen];
};
static Snapshot before, scratch;
static bool     undone = false;

// The dice never touch the level and the choke group, and everything on the RANDOM page
static bool covered(int sp) { return sp <= SP_FX2 && sp != SP_CHOKE && sp != SP_LEVEL; }

static void save(Snapshot& s, int index)
{
    s.valid = true;
    s.index = index;
    s.pat   = pattern[index];
    for (int i = 0; i < kSlots; i++) {
        for (int p = 0; p < SP_COUNT; p++) s.slot[i][p] = SlotVal(i, p);
        std::strcpy(s.path[i], sd::Path(i));
    }
    for (int p = P_FX1_TYPE; p < P_COMP_THR; p++) s.fx[p - P_FX1_TYPE] = param[p];
}

bool CanUndo() { return before.valid; }
bool Undone() { return undone; }

void Mark()
{
    save(before, seq.Queued() >= 0 ? seq.Queued() : seq.Current());
    undone = false;
}

void Undo()
{
    if (!before.valid) return;
    save(scratch, before.index);
    pattern[before.index] = before.pat;
    for (int i = 0; i < kSlots; i++) {
        for (int p = 0; p < SP_COUNT; p++)
            if (covered(p)) SlotVal(i, p) = before.slot[i][p];
        if (before.path[i][0] && std::strcmp(before.path[i], sd::Path(i)) != 0) sd::Load(i, before.path[i]);
    }
    for (int p = P_FX1_TYPE; p < P_COMP_THR; p++) param[p] = before.fx[p - P_FX1_TYPE];
    std::swap(before, scratch);
    undone = !undone;
}

// ---------------------------------------------------------------------------
// Samples: files and folders whose name fits to the part
// ---------------------------------------------------------------------------
static bool contains(const char* text, const char* word)
{
    const size_t n = std::strlen(word);
    for (; *text; text++) {
        size_t i = 0;
        while (i < n && text[i] && (text[i] >= 'A' && text[i] <= 'Z' ? text[i] + 32 : text[i]) == word[i]) i++;
        if (i == n) return true;
    }
    return false;
}

static int part_of(const char* path)
{
    static const char* const bd[]   = { "kick", "bd", "bassdrum", "bass drum", "kik" };
    static const char* const sd_[]  = { "snare", "sd", "snr", "clap", "rim", "cp" };
    static const char* const hh[]   = { "hat", "hh", "cym", "ride", "crash", "shaker", "maraca", "ch_", "oh_" };
    for (auto* w : bd) if (contains(path, w)) return ROLE_BD;
    for (auto* w : sd_) if (contains(path, w)) return ROLE_SD;
    for (auto* w : hh) if (contains(path, w)) return ROLE_HH;
    return ROLE_PERC;
}

static int pick_sample(int role)
{
    int found = -1, matches = 0;
    for (int i = 0; i < sd::Count(); i++)
        if (part_of(sd::File(i)) == role && RndInt(0, matches++) == 0) found = i;
    if (found < 0 && sd::Count() > 0) found = RndInt(0, sd::Count() - 1);
    return found;
}

// ---------------------------------------------------------------------------
// Sounds and mix
// ---------------------------------------------------------------------------
static void around(int slot, int sp, int range) // a random value near the current one
{
    const int delta = (RndInt(-range, range) + RndInt(-range, range)) / 2;
    SlotVal(slot, sp) = ClampParam(SlotId(slot, sp), SlotVal(slot, sp) + delta);
}

static void tweak(int slot, int range)
{
    const bool sample = SlotVal(slot, SP_MODEL) == SND_SAMPLE;
    if (!sample) {
        around(slot, SP_P1, range);
        around(slot, SP_P2, range);
        around(slot, SP_P3, range);
    }
    else if (RndChance(0.3f)) SlotVal(slot, SP_P1) = (int16_t)RndInt(0, 30);
    SlotVal(slot, SP_TUNE) = ClampParam(SlotId(slot, SP_TUNE), (SlotVal(slot, SP_TUNE) / 100 + RndInt(-3, 3)) * 100);
    around(slot, SP_DECAY, range);
}

static void roll_sound(int slot, int mode)
{
    if (mode == RS_ANY) mode = sd::Count() > 0 && RndChance(0.4f) ? RS_SAMPLE : RS_DSP;
    if (mode == RS_TWEAK) {
        tweak(slot, 20);
        return;
    }
    if (mode == RS_SAMPLE) {
        const int file = pick_sample(slot);
        if (file < 0) return; // no card
        SetSound(slot, SND_SAMPLE);
        sd::Load(slot, sd::File(file));
        if (slot == ROLE_HH) SlotVal(slot, SP_DECAY) = (int16_t)RndInt(35, 75);
    }
    else {
        int            count;
        const uint8_t* s = RoleSounds(slot, &count);
        SetSound(slot, s[RndInt(0, count - 1)]);
    }
    tweak(slot, 35);
    // envelopes: mostly plain
    if (slot != ROLE_HH && RndChance(0.25f)) {
        SlotVal(slot, SP_PENV) = (int16_t)(RndInt(15, 60) * (slot == ROLE_PERC && RndChance(0.3f) ? -1 : 1));
        SlotVal(slot, SP_PDEC) = (int16_t)RndInt(10, 45);
    }
    if (slot != ROLE_BD && RndChance(0.3f)) SlotVal(slot, SP_COLOR) = (int16_t)RndInt(20, 80);
}

static void roll_mix(int slot)
{
    static const uint8_t width[kRoles] = { 0, 15, 45, 70 }, send[kRoles] = { 15, 45, 40, 65 };
    SlotVal(slot, SP_PAN) = (int16_t)RndInt(-width[slot], width[slot]);
    for (int sp : { SP_FX1, SP_FX2 }) SlotVal(slot, sp) = (int16_t)(RndChance(0.55f) ? RndInt(5, send[slot]) : 0);
}

static void roll_fx(int type_id)
{
    const int type  = RndInt(FX_DELAY, FX_COUNT - 1);
    param[type_id]  = (int16_t)type;
    int16_t* p      = &param[type_id + 1];
    switch (type) {
        case FX_DELAY: p[0] = (int16_t)dada::FxValue(dada::kDelaySteps, RndInt(2, 10)); p[1] = (int16_t)RndInt(10, 70); p[2] = (int16_t)RndInt(30, 85); break;
        case FX_STRING: p[0] = (int16_t)dada::FxValue(dada::kStringNotes, RndInt(5, 45)); p[1] = (int16_t)RndInt(25, 80); p[2] = (int16_t)RndInt(30, 90); break;
        case FX_REVERB: p[0] = (int16_t)RndInt(15, 85); p[1] = (int16_t)RndInt(30, 85); p[2] = (int16_t)(RndChance(0.3f) ? RndInt(5, 60) : 0); break;
        default: p[0] = (int16_t)RndInt(35, 90); p[1] = (int16_t)RndInt(10, 80); p[2] = (int16_t)RndInt(50, 100); break;
    }
}

void Roll()
{
    RndSeed(daisy::System::GetTick());
    // the pattern that will sound next
    const int index = seq.Queued() >= 0 ? seq.Queued() : seq.Current();
    save(before, index);
    undone = false;

    DiceOptions o;
    for (int i = 0; i < kSlots; i++) o.amount[i] = SlotVal(i, SP_RND_PAT);
    o.style   = param[P_STYLE];
    o.extras  = param[P_EXTRAS];
    o.lengths = param[P_RND_LEN] != 0;
    // on a copy: the sequencer never plays a half finished pattern
    scratch.pat = pattern[index];
    DicePattern(scratch.pat, o);
    pattern[index] = scratch.pat;

    for (int i = 0; i < kSlots; i++) {
        if (SlotVal(i, SP_RND_SND) != RS_OFF) roll_sound(i, SlotVal(i, SP_RND_SND));
        if (SlotVal(i, SP_RND_MIX)) roll_mix(i);
    }
    if (param[P_RND_FX]) {
        roll_fx(P_FX1_TYPE);
        roll_fx(P_FX2_TYPE);
    }
}

} // namespace dice
} // namespace app
