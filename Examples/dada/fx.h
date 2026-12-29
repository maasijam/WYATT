// WYATT dada - two send effects, compressor and output stage
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "params.h"
#include "rings/dsp/fx/reverb.h"

namespace dada {

// --- Steps of the parameters that are not continuous: 0..100 <-> index ---
static constexpr int kDelaySteps = 12;            // synced times
extern const char* const kDelayNames[kDelaySteps];
static constexpr int kStringNotes = 61;           // C1 .. C6
static constexpr int kStringBase  = 24;
int   FxSteps(int type, int n);                   // number of steps of parameter n (0..2), 0 = continuous
int   FxIndex(int steps, int value);              // 0..100 -> index
int   FxValue(int steps, int index);              // index -> 0..100
float FxPosition(int type, int value);            // parameter A as 0..1, exactly on its step (notes of the string)
const char* FxLabel(int type, int n);
void  FxText(char* out, size_t len, int type, int n, int value); // e.g. "1/8D", "C3", "2.1 s"
extern const uint8_t kFxDefaults[app::FX_COUNT][3];

struct FxParams {
    int   type;     // app::FxType
    float a, b, c;  // 0..1, including modulation
};

// One send effect, stereo in and out, 100 % wet
class SendFx {
public:
    static constexpr int kDelaySize = 1 << 18; // 5.4 s
    struct Memory {
        float    delay[2][kDelaySize];
        uint16_t reverb[32768];
    };
    void Init(Memory* memory);
    void SetParams(const FxParams& p, float bpm); // once per block
    void Process(float* l, float* r, size_t size);

private:
    void Clear();

    Memory*       memory_;
    rings::Reverb reverb_;
    int           type_;
    uint32_t      write_;
    uint32_t      clear_;          // position of the clearing after a change of the type
    float         time_, time_to_; // delay in samples
    float         feedback_, lp_, gain_;
    float         state_[2], state2_[2];
    float         hold_[2], hold_phase_, hold_inc_, levels_, fade_;
};

// Compressor of the sum, both channels linked, with automatic make-up gain
class Compressor {
public:
    void  Init();
    void  Set(float threshold_db, int ratio, float attack, float release); // 0..1 for the times
    void  Process(float* l, float* r, size_t size);
    float ReductionDb() const { return reduction_; }

private:
    float threshold_, slope_, attack_, release_, makeup_;
    float envelope_, gain_, step_, reduction_;
};

float SoftClip(float x); // linear up to 0.7

} // namespace dada
