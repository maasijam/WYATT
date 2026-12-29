// WYATT hwtest - MIDI input and output
#pragma once

#include "app.h"

namespace app {
namespace midi {

static constexpr int kLines    = 5;
static constexpr int kMessages = 64; // of the loopback test

struct Loop {
    Run      run;
    int      sent, received, wrong;
    uint32_t longest_us; // from the start of sending to the received message
};

void Start();
void Process();

void        StartLoop();
const Loop& LoopResult();

void        SendNote(bool on);
uint32_t    Count();         // received messages
const char* Line(int i);     // the last messages as text, 0 = newest

} // namespace midi
} // namespace app
