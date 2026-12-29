// WYATT dada - list of the sounds
#include "sounds.h"

namespace app {

const char* const kSoundNames[kSounds] = {
    "SAMPLE", "808 BD", "909 BD", "808 SD", "909 SD", "808 HH", "RING HH", "PEAKS BD", "PEAKS SD", "PEAKS HH", "PEAKS FM",
    "2-OP FM", "MODAL", "STRING", "PARTICLE", "NOISE" };

struct Info {
    const char* title;
    const char* label[3];
    int16_t     preset[SP_COLOR + 1]; // SP_MODEL .. SP_COLOR
};

//                                              model  P1  P2  P3  tune penv pdec choke att hold dec color
static const Info kInfo[kSounds] = {
    { "SAMPLE",             { "START", "LENGTH", "REVERSE" },   { SND_SAMPLE,   0, 100,   0, 0,  0, 30, 0, 0,  30, 80, 100 } },
    { "ANALOG BASS DRUM",   { "TONE", "PUNCH", "SELF FM" },     { SND_BD808,   40,  50,  20, 0,  0, 30, 0, 0,   0, 55, 100 } },
    { "SYNTH BASS DRUM",    { "TONE", "DIRT", "FM" },           { SND_BD909,   45,  30,  60, 0,  0, 30, 0, 0,   0, 50, 100 } },
    { "ANALOG SNARE DRUM",  { "TONE", "SNAPPY", "DRIVE" },      { SND_SD808,   45,  60,   0, 0,  0, 30, 0, 0,   0, 45, 100 } },
    { "SYNTH SNARE DRUM",   { "FM", "SNAPPY", "DRIVE" },        { SND_SD909,   40,  60,   0, 0,  0, 30, 0, 0,   0, 45, 100 } },
    { "ANALOG HI-HAT",      { "TONE", "NOISE", "DRIVE" },       { SND_HH808,   75,  30,   0, 0,  0, 30, 0, 0,   0, 30, 100 } },
    { "RING MOD HI-HAT",    { "TONE", "NOISE", "DRIVE" },       { SND_HHRING,  75,  30,   0, 0,  0, 30, 0, 0,   0, 35, 100 } },
    { "PEAKS BASS DRUM",    { "PUNCH", "TONE", "DRIVE" },       { SND_PK_BD,   60,  40,   0, 0,  0, 30, 0, 0,   0, 60, 100 } },
    { "PEAKS SNARE DRUM",   { "TONE", "SNAPPY", "DRIVE" },      { SND_PK_SD,   40,  60,   0, 0,  0, 30, 0, 0,   0, 55, 100 } },
    { "PEAKS HI-HAT",       { "TONE", "RESO", "DRIVE" },        { SND_PK_HH,   70,  70,   0, 0,  0, 30, 0, 0,   0, 65, 100 } },
    { "PEAKS FM DRUM",      { "FM", "NOISE", "DRIVE" },         { SND_PK_FM,   40,  40,   0, 0,  0, 30, 0, 0,   0, 45, 100 } },
    { "2-OPERATOR FM",      { "RATIO", "AMOUNT", "FEEDBK" },    { SND_FM,      62,  35,  50, 0, 20, 25, 0, 0,   0, 40,  60 } },
    { "MODAL RESONATOR",    { "MATERIAL", "BRIGHT", "DAMP" },   { SND_MODAL,   35,  45,  60, 0,  0, 30, 0, 0,   0, 55, 100 } },
    { "INHARMONIC STRING",  { "MATERIAL", "BRIGHT", "DAMP" },   { SND_STRING,  30,  50,  50, 0,  0, 30, 0, 0,   0, 60, 100 } },
    { "PARTICLE NOISE",     { "SPREAD", "DENSITY", "FILTER" },  { SND_PARTICLE, 40, 60,  70, 0,  0, 30, 0, 0,   0, 55,  80 } },
    { "FILTERED NOISE",     { "LP-BP-HP", "CLOCK", "RESO" },    { SND_NOISE,   60,  85,  30, 0,  0, 30, 0, 0,   0, 40,  50 } },
};

const char*    SoundTitle(int s) { return kInfo[s].title; }
const char*    SoundLabel(int s, int n) { return kInfo[s].label[n]; }
const int16_t* SoundPreset(int s) { return kInfo[s].preset; }

void SetSound(int slot, int sound)
{
    const int16_t* p = SoundPreset(sound);
    for (int i = SP_MODEL; i <= SP_COLOR; i++)
        if (i != SP_CHOKE) SlotVal(slot, i) = p[i];
}

const uint8_t* RoleSounds(int role, int* count)
{
    static const uint8_t bd[]   = { SND_BD808, SND_BD909, SND_PK_BD, SND_PK_FM };
    static const uint8_t sd[]   = { SND_SD808, SND_SD909, SND_PK_SD, SND_PK_FM, SND_NOISE };
    static const uint8_t hh[]   = { SND_HH808, SND_HHRING, SND_PK_HH, SND_PARTICLE, SND_NOISE };
    static const uint8_t perc[] = { SND_FM, SND_MODAL, SND_STRING, SND_PARTICLE, SND_PK_FM, SND_SD808, SND_BD808 };
    switch (role) {
        case ROLE_BD: *count = sizeof(bd); return bd;
        case ROLE_SD: *count = sizeof(sd); return sd;
        case ROLE_HH: *count = sizeof(hh); return hh;
        default: *count = sizeof(perc); return perc;
    }
}

} // namespace app
