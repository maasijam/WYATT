// WYATT grainstorm - MIDI CC via TRS (USART1)
//
// The GRAIN page (all parameters, the four pots, REC, GRAIN), the LFO page and the SOUND page can be
// controlled via CC. Default CCs: numbers undefined in the MIDI spec (14-31, 85-90, 102-108).
// Mapping via MIDI learn on the MIDI page.
#pragma once

#include <stdint.h>

namespace app {
namespace midi {

static constexpr int     kCount = 31;
static constexpr uint8_t kNone  = 255;
// Entries with only two states (REC, GRAIN) can get a note instead of a CC
static constexpr uint8_t kNoteFlag = 0x80;
inline bool IsNote(uint8_t c) { return c != kNone && (c & kNoteFlag); }

struct Map {
    uint8_t valid;
    uint8_t channel;     // 0 = OMNI, 1..16
    uint8_t cc[kCount];  // kNone = not assigned
};

bool IsBinary(int i);
void NoteName(uint8_t note, char* out, int len);
void Init();             // load stored mapping
void StartReceive();     // start receiving (only after the rest of the init)
void Process();          // Main-Loop

const char* Name(int i);
const char* PageTag(int i);
uint8_t     DefaultCc(int i);

Map&  Current();
void  SetCc(int i, uint8_t cc);   // removes the CC from other entries
void  ResetDefaults(int i);       // -1 = all
void  SetChannel(uint8_t ch);
void  Apply(const Map& m);        // e.g. from a preset
void  SaveIfChanged();            // store mapping permanently

void StartLearn(int i);
void StopLearn();
int  Learning();          // -1 = off

const char* LastMessage();
uint32_t    LastMessageTime();

} // namespace midi
} // namespace app
