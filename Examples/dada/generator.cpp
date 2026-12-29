// WYATT dada - random patterns: variations of common rhythms, Euclidean rhythms, random steps
#include "generator.h"
#include "sounds.h"
#include <algorithm>
#include <cmath>

namespace app {

// ---------------------------------------------------------------------------
// Random numbers (xorshift)
// ---------------------------------------------------------------------------
static uint32_t state = 0x2F6E2B1u;
void     RndSeed(uint32_t seed) { state ^= seed * 2654435761u; if (state == 0) state = 1; }
uint32_t Rnd()
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state * 0x9E3779B1u;
}
int   RndInt(int min, int max) { return max <= min ? min : min + (int)((Rnd() >> 8) % (uint32_t)(max - min + 1)); }
float RndFloat() { return (float)(Rnd() >> 8) * (1.f / 16777216.f); }
bool  RndChance(float p) { return RndFloat() < p; }

// ---------------------------------------------------------------------------
// Grooves
//
// Common drum rhythms, written for dada. One digit per sixteenth: 9 = belongs to the rhythm, 1 to 8 = the higher, the
// more often the step is played in a variation, 0 = never.
// ---------------------------------------------------------------------------
static constexpr int kGrooves = 12;
static const char* const groove[kGrooves][kRoles] = {
    // bass drum         snare               hi-hat              percussion
    { "9000900090009021", "0000800000008002", "2094209420942095", "0030040030060040" }, // house
    { "9000900090029000", "0000400000005010", "3393339333933394", "0060030600600307" }, // techno
    { "9001004090500010", "0100900102009002", "9060906090609063", "0002003000200405" }, // rock
    { "9020000408900020", "0002900101009003", "8060817080608172", "0000005000040060" }, // hip hop
    { "9002009000700020", "0000900000009041", "8484848484848486", "0050070050060070" }, // electro
    { "9080000000970010", "0000900706009007", "9080908090809080", "0003000400300050" }, // breakbeat
    { "9000002000800030", "0000000090000012", "9384938693849387", "0004000000500300" }, // half time
    { "9000800090008000", "0009006000090060", "7070907070709070", "0300400303004005" }, // dembow
    { "9000000300900040", "0000900100009020", "3092049230920493", "0005000300060020" }, // two step
    { "7000009270000092", "0002003000200400", "7565756575657565", "9009009000909000" }, // clave
    { "9003009000900300", "0030900300309003", "9040904490409044", "4070350740703507" }, // funk
    { "9000040000600400", "0000000300000060", "5000700050007003", "6007006050070060" }, // sparse
};

static int digit(int g, int role, int step) { return groove[g][role][step] - '0'; }

int StepWeight(int role, int step)
{
    int sum = 0;
    for (int g = 0; g < kGrooves; g++) sum += digit(g, role, step);
    return sum * 255 / (9 * kGrooves);
}

// ---------------------------------------------------------------------------
// Dice
// ---------------------------------------------------------------------------
struct Hits {
    uint8_t accent[kSteps]; // 0 = no hit
    bool    twice[kSteps];  // two hits
};

// Two rhythms, the second one adds a little to the first one. The same for all tracks, so that they fit together
struct GrooveMix {
    int   a, b;
    float share; // of b
};

static void from_groove(Hits& h, int role, const GrooveMix& m)
{
    // least weight of a step that is played: a low limit makes the track busy
    static const float kLow[kRoles] = { 1.5f, 1.5f, 1.5f, 1.f }, kHigh[kRoles] = { 6.f, 6.f, 6.5f, 5.f };
    const float limit = kLow[role] + (kHigh[role] - kLow[role]) * RndFloat();
    const int   turn  = role == ROLE_PERC && RndChance(0.3f) ? 2 * RndInt(1, 7) : 0; // more variety for the percussion
    for (int s = 0; s < kSteps; s++) {
        const int   at = (s + turn) % kSteps;
        const float w  = (float)digit(m.a, role, at) * (1.f - m.share) + (float)digit(m.b, role, at) * m.share;
        if (w < 0.5f || w + 4.f * (RndFloat() - 0.5f) < limit) continue;
        h.accent[s] = (uint8_t)std::min(100, 45 + (int)(w * 5.f) + RndInt(0, 10));
        h.twice[s]  = s % 2 == 1 && RndChance(0.15f); // short rolls lead to the next beat
    }
}

static void from_euclid(Hits& h, int role, int length)
{
    static const uint8_t beats[kRoles][6] = {
        { 2, 3, 4, 4, 5, 5 }, { 1, 2, 2, 2, 3, 3 }, { 4, 5, 7, 8, 9, 11 }, { 3, 3, 4, 5, 6, 7 } };
    int       k = std::min<int>(beats[role][RndInt(0, 5)], length);
    int       r = 0;
    if (role == ROLE_SD) r = length >= 8 ? 4 : length / 2;
    else if (role != ROLE_BD) r = RndInt(0, length - 1);
    for (int i = 0; i < length; i++) {
        if ((i * k) % length >= k) continue;
        const int s = (i + r) % length;
        h.accent[s] = (uint8_t)(s % 4 == 0 ? 95 : RndInt(55, 80));
    }
}

static void from_random(Hits& h, int role)
{
    // probability by position: 1st beat, other beats, eighths, sixteenths
    static const float p[kRoles][4] = {
        { 0.95f, 0.45f, 0.25f, 0.12f }, { 0.05f, 0.45f, 0.12f, 0.12f }, { 0.6f, 0.6f, 0.75f, 0.4f }, { 0.25f, 0.25f, 0.3f, 0.3f } };
    const float density = 0.6f + 0.8f * RndFloat();
    for (int s = 0; s < kSteps; s++) {
        const int c = s == 0 ? 0 : s % 4 == 0 ? 1 : s % 2 == 0 ? 2 : 3;
        if (RndChance(p[role][c] * density)) h.accent[s] = (uint8_t)(c < 2 ? RndInt(80, 100) : RndInt(45, 85));
    }
}

static void add_extras(Step& s, int role, float amount)
{
    if (RndChance(0.30f * amount)) s.chance = (uint8_t)(5 * RndInt(8, 17)); // 40 .. 85 %
    if (RndChance((role == ROLE_HH ? 0.35f : role == ROLE_BD ? 0.08f : 0.2f) * amount)) s.roll = (uint8_t)RndInt(2, RndChance(0.3f) ? 4 : 3);
    if (RndChance(0.18f * amount)) {
        static const uint8_t c[] = { C_1_2, C_2_2, C_2_2, C_1_4, C_2_4, C_3_4, C_4_4, C_4_4, C_NOT_PRE, C_PRE, C_FILL, C_NOT_FIRST };
        s.cond = c[RndInt(0, sizeof(c) - 1)];
    }
    if (role != ROLE_BD && RndChance(0.3f * amount)) s.nudge = (int8_t)RndInt(-10, 15);
    if (role == ROLE_PERC && RndChance(0.6f * amount)) {
        static const int8_t t[] = { -12, -7, -5, -3, 3, 5, 7, 12 };
        s.tune = t[RndInt(0, sizeof(t) - 1)];
    }
}

void DicePattern(Pattern& p, const DiceOptions& o)
{
    int style = o.style;
    if (style == STYLE_ANY) {
        const int r = RndInt(0, 9);
        style       = r < 5 ? STYLE_GROOVE : r < 8 ? STYLE_EUCLID : STYLE_RANDOM;
    }
    const GrooveMix mix{ RndInt(0, kGrooves - 1), RndInt(0, kGrooves - 1), 0.45f * RndFloat() };
    for (int t = 0; t < kSlots; t++) {
        const float amount = (float)o.amount[t] * 0.01f;
        if (amount <= 0.f) continue;
        Track&    tr   = p.track[t];
        const int role = t;
        if (o.lengths && RndChance(amount)) {
            static const uint8_t n[] = { 16, 16, 16, 12, 12, 14, 15, 10, 9, 8, 7, 6, 5 };
            tr.length = n[RndInt(0, sizeof(n) - 1)];
        }
        Hits h{};
        for (int attempt = 0; attempt < 8; attempt++) { // never an empty track
            h = {};
            if (style == STYLE_GROOVE) from_groove(h, role, mix);
            else if (style == STYLE_EUCLID) from_euclid(h, role, tr.length);
            else from_random(h, role);
            bool any = false;
            for (int s = 0; s < tr.length; s++) any |= h.accent[s] > 0;
            if (any) break;
            if (attempt == 7) h.accent[role == ROLE_SD ? 4 % tr.length : 0] = 90;
        }
        for (int s = 0; s < kSteps; s++) {
            if (!RndChance(amount)) continue;
            Step n = DefaultStep();
            if (h.accent[s]) {
                n.chance = 100;
                n.accent = h.accent[s];
                if (o.extras > 0) {
                    if (h.twice[s] && role != ROLE_BD) n.roll = 2;
                    add_extras(n, role, (float)o.extras * 0.01f);
                }
            }
            tr.step[s] = n;
        }
    }
}

} // namespace app
