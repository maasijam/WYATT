// WYATT dada - CV inputs, calibration and modulation
//
// CV1-3, LFO1/2 and envelope follower 1/2: freely assignable (see ModTarget), with attenuverter.
// CV1 can be calibrated: 1 V per octave on the TUNE targets.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include "params.h"

namespace app {
namespace cv {

// Stored in QSPI flash (same format and location in several WYATT firmwares:
// the calibration belongs to the module and survives a firmware change)
struct Calibration {
    uint32_t magic;
    float    offset[3];     // reading without cable (0 V)
    float    voct_per_volt; // reading change per volt at CV1
    float    voct_zero;     // reading at 0 V at CV1
    uint32_t voct_ok;       // V/Oct has been calibrated

    bool operator==(const Calibration& o) const
    {
        if (magic != o.magic || voct_ok != o.voct_ok) return false;
        for (int i = 0; i < 3; i++)
            if (offset[i] != o.offset[i]) return false;
        return voct_per_volt == o.voct_per_volt && voct_zero == o.voct_zero;
    }
    bool operator!=(const Calibration& o) const { return !operator==(o); }
};

void Init();     // load calibration from flash
void InitModulation(float callback_rate);
void Apply();    // in the main loop: follower settings

// in the audio callback: feed the envelope followers with input/output
void ProcessFollowers(const float* in_l, const float* in_r, const float* out_l, const float* out_r, size_t n);
// in the audio callback (1 kHz): CV, LFOs, followers -> sum per target
void Process();

// Sum of modulation per target, -1..1 (1.0 = full range)
float Mod(int target);
// Targets from MT_RESET on are gates: on above 1 V, off below 0.5 V
bool  ModGate(int target);
// Modulation of a TUNE target in semitones
float ModSemitones(int target);

// Setting of a parameter plus its modulation, for the display. In the unit of the parameter and within its range (TUNE can
// leave it). Without modulation exactly the setting
int   LiveValue(int id);

// Current value of a modulation source (see ModSource) for the display
float SourceValue(int s);
int   LfoSyncIndex(int speed);

// Display
float Volts(int i);      // voltage at CV1..3 (index 0..2), approx. in volts
const Calibration& Cal();

// Calibration (main loop, blocks approx. 150 ms)
float Measure(int i);
void  SaveOffsets(const float off[3]);
bool  SaveVoct(const float off[3], float at_1v, float at_3v); // false = implausible values

} // namespace cv
} // namespace app
