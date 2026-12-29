// WYATT dada - one drum slot: sample player or DSP sound -> VCA with envelope and low-pass gate
//
// The DSP sounds are the original code of Plaits and Peaks (Emilie Gillet). Level, pan and sends: see mixer.h
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "sounds.h"
#include "peaks/drums/bass_drum.h"
#include "peaks/drums/fm_drum.h"
#include "peaks/drums/high_hat.h"
#include "peaks/drums/snare_drum.h"
#include "plaits/dsp/drums/analog_bass_drum.h"
#include "plaits/dsp/drums/analog_snare_drum.h"
#include "plaits/dsp/drums/hi_hat.h"
#include "plaits/dsp/drums/synthetic_bass_drum.h"
#include "plaits/dsp/drums/synthetic_snare_drum.h"
#include "plaits/dsp/engine/fm_engine.h"
#include "plaits/dsp/engine/modal_engine.h"
#include "plaits/dsp/engine/noise_engine.h"
#include "plaits/dsp/engine/particle_engine.h"
#include "plaits/dsp/engine/string_engine.h"
#include "plaits/dsp/fx/overdrive.h"
#include "stmlib/dsp/limiter.h"

namespace dada {

static constexpr float  kRate  = 48000.f;
static constexpr size_t kBlock = 24; // samples per audio block, at most plaits::kMaxBlockSize

// Everything a slot needs for one block, 0..1 unless noted. Modulation is included
struct VoiceParams {
    int   sound;
    float p[3];
    float tune;      // semitones
    float pitch_env; // -1..1
    float pitch_decay;
    float attack, hold, decay, color;
};

struct Sample {
    const int16_t* data;   // nullptr = empty
    uint32_t       frames;
    float          rate;   // sample rate / 48000
};

// Envelope times in seconds, also for the display
float AttackTime(float v);
float HoldTime(float v);
float DecayTime(float v);   // to -60 dB
float PitchEnvSemitones(float amount);

class Voice {
public:
    static constexpr size_t kMemory = 16384 + 256; // for the engines of Plaits: the diffuser of PARTICLE needs 16 KB

    void Init(uint8_t* memory);
    void SetSample(const Sample& s); // audio callback
    // size <= kBlock. trigger: the note starts with the first sample
    void Render(const VoiceParams& p, bool trigger, float velocity, float tune, float* out, size_t size);
    void Choke() { choking_ = true; }

    float Envelope() const { return env_; }
    // Position in the sample 0..1, -1 = not playing
    float Position() const;

private:
    enum Stage : uint8_t { IDLE, ATTACK, HOLD, DECAY };
    struct Player {
        Sample   s;
        uint32_t pos;   // integer part
        float    frac;
        uint32_t left;  // samples of the file that remain
        bool     reverse;
        bool     on;
    };

    void  RenderSound(const VoiceParams& p, bool trigger, float accent, float note, float* out, size_t size);
    void  StartPlayer(const VoiceParams& p);
    static void RenderPlayer(Player& pl, float ratio, float* out, size_t size);
    void  SwitchEngine(int sound);
    plaits::Engine* EngineOf(int sound);

    plaits::AnalogBassDrum      bd808_;
    plaits::SyntheticBassDrum   bd909_;
    plaits::AnalogSnareDrum     sd808_;
    plaits::SyntheticSnareDrum  sd909_;
    plaits::HiHat<plaits::SquareNoise, plaits::SwingVCA, true, false>  hh808_;
    plaits::HiHat<plaits::RingModNoise, plaits::LinearVCA, false, true> hhring_;
    peaks::BassDrum             pk_bd_;
    peaks::SnareDrum            pk_sd_;
    peaks::HighHat              pk_hh_;
    peaks::FmDrum               pk_fm_;
    plaits::FMEngine            fm_;
    plaits::ModalEngine         modal_;
    plaits::StringEngine        string_;
    plaits::ParticleEngine      particle_;
    plaits::NoiseEngine         noise_;
    plaits::Overdrive           drive_;
    stmlib::Limiter             limiter_;
    stmlib::Svf                 lpg_;
    uint8_t*                    memory_;

    Player player_, ghost_; // ghost: the previous note fades out
    float  ghost_gain_;
    int    sound_;
    Stage  stage_;
    float  env_, gain_, velocity_, note_tune_;
    float  pitch_env_, hold_left_;
    float  choke_gain_;
    bool   choking_;
};

} // namespace dada
