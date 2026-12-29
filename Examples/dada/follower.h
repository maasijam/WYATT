// WYATT dada: envelope follower from WYATT spock. Ported from Spotykach (c) Synthux Academy, MIT License - https://github.com/Synthux-Academy/Spotykach
#pragma once

namespace spock {

class Follower {
public:
    Follower();
    ~Follower() = default;

    void set_speed(const float norm);
    void set_amp(const float norm);
    void process(const float in);
    void reset();
    float value() const;

private:
    static constexpr auto ln367 = -0.99967234081320612357829304641019f;
    static constexpr auto kof = ln367 / 32.f; //ln(36,7) / (samplerate * 0.001)
    static constexpr auto kMinFadeMs = 8.f;
    static constexpr auto kAttackRangeMs = 22.f; 
    static constexpr auto kReleaseRangeMs = 3992.f;
    static constexpr auto kGainRange = 6.2166f; // ln(501): 0 .. 54 dB

    float _attack_ms;
    float _release_ms;
    float _value;
    float _amp;
};
};
