// WYATT dada: envelope follower from WYATT spock. Ported from Spotykach (c) Synthux Academy, MIT License - https://github.com/Synthux-Academy/Spotykach
//
// Different from Spotykach: level (RMS) instead of its square and GAIN in dB, usable for quiet and loud signals.
// Same scaling in all WYATT firmwares.
#include "follower.h"
#include "daisysp.h"
#include <math.h>

using namespace spock;

Follower::Follower():
_value	{ 0.f },
_amp	{ 0.f }
{}

float Follower::value() const 
{ 
	return daisysp::fclamp(sqrtf(_value) * _amp, 0.f, 1.f); // root mean square  
}

void Follower::set_speed(const float norm)
{
	auto att_ms = kMinFadeMs + norm * kAttackRangeMs;
    _attack_ms = std::exp(kof / att_ms);

	auto rel_ms = kMinFadeMs + norm * norm * kReleaseRangeMs; // finer for short times
    _release_ms = std::exp(kof / rel_ms);
}

void Follower::set_amp(const float norm)
{
	_amp = norm > 0.f ? std::exp(norm * kGainRange) : 0.f; // 0 % = off
}

void Follower::process(const float in)
{
	//mean-square
	auto sqin = in * in;

	//Get current value 
	auto mult = sqin > _value ? _attack_ms : _release_ms;
	auto value = mult * (_value - sqin) + sqin;
	
	//Underflow check
	if ((value > 0.f && value <= 1.175494351e-19f)
        || (value < 0.f && value >= -1.175494351e-19f)) {
			value = 0;
		}
	
	_value = daisysp::fclamp(value, 0.f, 1.f);
}

void Follower::reset()
{
	_value = 0.f;
}
