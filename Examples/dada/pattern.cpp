// WYATT dada - pattern data
#include "pattern.h"
#include "generator.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace app {

const char* const kConditionNames[C_COUNT] = { "---", "FILL", "!FILL", "PRE", "!PRE", "1ST", "!1ST", "1:2",
                                               "2:2", "1:3", "2:3", "3:3", "1:4", "2:4", "3:4", "4:4" };
const char* const kSpeedNames[SPEED_COUNT] = { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
const uint8_t     kSpeedTicks[SPEED_COUNT] = { 96, 48, 32, 24, 16, 12 };

Pattern pattern[kPatterns];

void ClearTrack(Track& t)
{
    std::memset(&t, 0, sizeof(t));
    t.length = kSteps;
    t.speed  = SPEED_16;
    for (auto& s : t.step) s = DefaultStep();
}

void ClearPattern(Pattern& p)
{
    for (auto& t : p.track) ClearTrack(t);
}

void RotateTrack(Track& t, int steps)
{
    const int n = t.length;
    steps       = ((steps % n) + n) % n;
    std::rotate(t.step, t.step + (n - steps) % n, t.step + n);
}

void SanitizePattern(Pattern& p)
{
    for (auto& t : p.track) {
        t.length = std::clamp<int>(t.length, 1, kSteps);
        if (t.speed >= SPEED_COUNT) t.speed = SPEED_16;
        for (auto& s : t.step) {
            s.chance = std::min<int>(s.chance, 100);
            s.accent = std::clamp<int>(s.accent, 1, 100);
            s.roll   = std::clamp<int>(s.roll, 1, kMaxRoll);
            if (s.cond >= C_COUNT) s.cond = C_ALWAYS;
            s.nudge = std::clamp<int>(s.nudge, -kMaxNudge, kMaxNudge);
            s.tune  = std::clamp<int>(s.tune, -kMaxStepTune, kMaxStepTune);
        }
    }
}

// Position in the bar: 1st beat, 3rd beat, other beats, eighths, sixteenths
static int metric_weight(int step) { return step == 0 ? 40 : step % 8 == 0 ? 32 : step % 4 == 0 ? 24 : step % 2 == 0 ? 12 : 0; }

Mask ComputeMask(const Track& t, int role, float density)
{
    Mask      m{ 0, 0 };
    const int n = std::clamp<int>(t.length, 1, kSteps);
    int       steps[kSteps], score[kSteps], count = 0;
    const bool fill = density > 0.f;
    for (int i = 0; i < n; i++) {
        const Step& s  = t.step[i];
        const bool  on = s.chance > 0;
        if (on) m.on |= 1u << i;
        if (on == fill) continue;
        steps[count]   = i;
        score[count++] = fill ? StepWeight(role, i) * 2 + metric_weight(i) : s.accent + metric_weight(i) * 2 + s.chance / 4 - i / 4;
    }
    if (count == 0 || std::fabs(density) < 0.01f) return m;
    // sort by score, the most important first
    for (int i = 1; i < count; i++) {
        const int s = steps[i], v = score[i];
        int       k = i;
        for (; k > 0 && score[k - 1] < v; k--) {
            steps[k] = steps[k - 1];
            score[k] = score[k - 1];
        }
        steps[k] = s;
        score[k] = v;
    }
    const int change = std::min(count, (int)(std::fabs(density) * (float)count + 0.5f));
    if (fill)
        for (int i = 0; i < change; i++) m.ghost |= 1u << steps[i];
    else
        for (int i = count - change; i < count; i++) m.on &= ~(1u << steps[i]);
    return m;
}

} // namespace app
