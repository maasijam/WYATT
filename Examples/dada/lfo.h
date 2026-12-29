// WYATT dada - simple LFO (from WYATT gene / spock)
#pragma once

#include <cmath>
#include <cstdint>
#include <random>

namespace app {

class Lfo {
public:
    enum Wave : uint8_t { SINE, TRI, SAW, RAMP, SQUARE, SAMPLE_HOLD, SMOOTH, WAVE_COUNT };

    void Init(float rate)
    {
        rate_recip_ = 1.f / rate;
        phase_ = 0.f;
        hold_ = 0.f;
        from_ = 0.f;
        to_ = rnd();
    }

    void SetFreq(float hz) { inc_ = hz * rate_recip_; }
    void SetWave(uint8_t w) { wave_ = w < WAVE_COUNT ? w : SINE; }

    // 0..1 (unipolar like the Spotykach LFOs)
    float Process() { return (Bipolar() + 1.f) * .5f; }

    // -1..1
    float Bipolar()
    {
        phase_ += inc_;
        bool wrapped = false;
        if (phase_ >= 1.f) { phase_ -= std::floor(phase_); wrapped = true; }
        if (wrapped) {
            hold_ = rnd();
            from_ = to_;
            to_ = rnd();
        }
        const float p = phase_;
        switch (wave_) {
            case SINE:        return std::sin(p * 6.2831853f);
            case TRI:         return p < .5f ? 4.f * p - 1.f : 3.f - 4.f * p;
            case SAW:         return 1.f - 2.f * p;
            case RAMP:        return 2.f * p - 1.f;
            case SQUARE:      return p < .5f ? 1.f : -1.f;
            case SAMPLE_HOLD: return hold_;
            case SMOOTH: {
                const float t = p * p * (3.f - 2.f * p);
                return from_ + (to_ - from_) * t;
            }
            default: return 0.f;
        }
    }

private:
    float rnd() { return std::uniform_real_distribution<float>(-1.f, 1.f)(rng_); }

    std::minstd_rand rng_ { 12345 };
    float rate_recip_ = 1.f / 500.f;
    float inc_ = 0.f;
    float phase_ = 0.f;
    float hold_ = 0.f, from_ = 0.f, to_ = 0.f;
    uint8_t wave_ = SINE;
};

} // namespace app
