// WYATT hwtest - audio, pots, CV inputs and gate, everything that runs in the audio callback
#pragma once

#include "app.h"

namespace app {
namespace analog {

enum Output { OUT_OFF, OUT_LEFT, OUT_RIGHT, OUT_BOTH, OUT_THRU, OUT_COUNT };

struct Range { // pots: 0 to 1, CV: volts
    float now, low, high, noise; // noise: highest - lowest value in half a second
};

struct Gate {
    bool     on;
    uint32_t count;     // rising edges
    float    length_ms; // of the last gate
};

struct Loop { // result of the loopback test, in dB
    Run   run;
    float gain[2];      // output -> input of the same side
    float crosstalk[2]; // output -> input of the other side
    float noise[2];     // dBFS without a signal
    bool  ok[2], swapped;
};

void Start();
void Process(); // evaluates the measurements, from the main loop

const Range& Pot(int i);
const Range& Cv(int i);
bool         PotOk(int i);
bool         CvOk(int i);
Gate         GateIn();

void  SetOutput(Output o);
void  SetSlowSine(bool on); // 5 Hz at both outputs, source for the CV inputs
float Level(int side);      // input, dBFS
bool  InputOk(int side);

void        StartLoop();
const Loop& LoopResult();

} // namespace analog
} // namespace app
