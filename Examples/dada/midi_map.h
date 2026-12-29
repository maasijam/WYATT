// WYATT dada - MIDI notes and CC via TRS (USART1)
//
// Notes play the four slots with their velocity. They and the MIDI clock are handled in the audio callback, so their timing
// does not depend on the display. CCs control the slots and effects. Mapping via MIDI learn on the SHIFT+TOP2 page.
#pragma once

#include <stdint.h>
#include "params.h"

namespace app {
namespace midi {

static constexpr int     kCount = 57;
static constexpr uint8_t kNone  = 255;
// Triggers, buttons and mutes can get a note instead of a CC
static constexpr uint8_t kNoteFlag = 0x80;
inline bool IsNote(uint8_t c) { return c != kNone && (c & kNoteFlag); }

// What came in since the last audio block
struct Events {
    float velocity[kSlots]; // 0 = no note
    bool  clock, start, resume, stop;
};
Events ProcessEvents(); // audio callback

struct Map {
    uint8_t valid;       // 1
    uint8_t channel;     // 0 = OMNI, 1..16
    uint8_t cc[kCount];  // kNone = not assigned
};

bool IsBinary(int i);
void NoteName(uint8_t note, char* out, int len);
void Init();             // load stored mapping
void StartReceive();     // start receiving (only after the rest of the init)
void Process();          // main loop: CCs, learn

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
